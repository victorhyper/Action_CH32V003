#include <Arduino.h>
#include "board_config.h"
#include "controller.h"
#include "transport.h"
#include "hardware.h"
#include "diagnostics.h"
#include "servo_timing.h"
#ifndef ACTION_HOST_TEST
#include <ch32v00x_iwdg.h>
#endif
using namespace action;
#ifdef ACTION_HOST_TEST
#define ACTION_ISR
#else
#define ACTION_ISR __attribute__((interrupt("WCH-Interrupt-fast")))
#endif
namespace {
Controller controller(board::NODE_ID);
Diagnostics diagnostics;
#ifdef ACTION_HOST_TEST
volatile uint32_t debugData0=0,debugData1=0;
#else
volatile uint32_t& debugData0=*reinterpret_cast<volatile uint32_t*>(0xE00000F4);
volatile uint32_t& debugData1=*reinterpret_cast<volatile uint32_t*>(0xE00000F8);
#endif
Receiver receiver(board::NODE_ID);
volatile bool takeoverPending=false, schedulerFault=false, slaveLatched=false, busAbortPending=false;
bool clockFault=false,watchdogReady=false;
volatile uint32_t lastLoopAt=0,bootAt=0,lastSafetyAt=0;
uint16_t lastTimerCnt=0;bool timerSeen=false,verifyRise=false;
volatile uint16_t servoUs[2]={};
volatile uint32_t edgeMask=0, clearFirst=board::SERVO1, clearSecond=board::SERVO2;
uint8_t statusPublished[STATUS_SIZE]={},statusTx[STATUS_SIZE]={};
uint8_t txIndex=0;
bool txMode=false;
volatile uint16_t busFaults=0;
constexpr uint16_t MOTOR_PERIOD=2400; // 48MHz / 2400 = 20kHz

// CH32V003 RM table 8-2: TIM2 update -> DMA2, CH1 -> DMA5, CH2 -> DMA7.
// All three requests target GPIO, so PC6/7 need no alternate-function remap.
// Rising edge is one-shot: a stalled foreground cannot repeat a pulse forever.
void configureEdge(DMA_Channel_TypeDef *ch,volatile uint32_t *port,volatile uint32_t *word,bool circular){
 ch->CFGR=0;
 ch->PADDR=reinterpret_cast<uintptr_t>(port);
 ch->MADDR=reinterpret_cast<uintptr_t>(word);
 ch->CNTR=circular?1:0;
 ch->CFGR=DMA_CFGR1_DIR|DMA_CFGR1_MSIZE_1|DMA_CFGR1_PSIZE_1|
          (circular?(DMA_CFGR1_CIRC|DMA_CFGR1_EN):0);
}
void disarm(){
 DMA1_Channel2->CFGR&=~DMA_CFGR1_EN;
 // Count/mask are changed only with the channel disabled.
 edgeMask=0;
}
bool risePending(){return (DMA1_Channel2->CFGR&DMA_CFGR1_EN)&&DMA1_Channel2->CNTR!=0;}
void stageServos(){
 // Snapshot commands in the broad quiet part of a frame. An armed DMA
 // descriptor is immutable: frequent I2C updates cannot jitter that pulse.
 if(risePending()||!slaveLatched||takeoverPending||busAbortPending||
    schedulerFault||clockFault||!watchdogReady||!controller.mayDrive())return;
 if(!servoQuiet(TIM2->CNT))return;
 uint16_t a=servoUs[0],b=servoUs[1];
 if(!a&&!b)return;
 disarm();
 TIM2->CH1CVR=a?a:1500;
 TIM2->CH2CVR=b?b:1500;
 edgeMask=(a?board::SERVO1:0)|(b?board::SERVO2:0);
 // Clear prior completion and update indication, never a DMA error here.
 DMA1->INTFCR=DMA1_FLAG_TC2|DMA1_FLAG_HT2;
 TIM2->INTFR=uint16_t(~TIM_IT_Update);
 DMA1_Channel2->CNTR=1;
 DMA1_Channel2->CFGR|=DMA_CFGR1_EN;
}
void motorStop(){
 TIM1->BDTR&=~TIM_MOE;
 TIM1->CH1CVR=TIM1->CH2CVR=TIM1->CH3CVR=TIM1->CH4CVR=0;
}
void servoStop(){
 disarm();
 GPIOC->BCR=board::SERVO1|board::SERVO2;
 servoUs[0]=servoUs[1]=SAFE_SERVO_US;
}
void fastStop(){servoStop();motorStop();}
void finishRx(){if(receiver.finish()){takeoverPending=true;fastStop();}}
// Independent low-speed watchdog; nominal 100ms at 128kHz LSI. Reset
// timing is subject to oscillator tolerance, so verify on unloaded hardware.
bool startWatchdog(){
 RCC_LSICmd(ENABLE);
 uint32_t budget=100000;
 while(RCC_GetFlagStatus(RCC_FLAG_LSIRDY)==RESET&&budget)--budget;
 if(!budget)return false;
 IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
 IWDG_SetPrescaler(IWDG_Prescaler_32);
 IWDG_SetReload(399);
 budget=100000;
 while((IWDG_GetFlagStatus(IWDG_FLAG_PVU)!=RESET||IWDG_GetFlagStatus(IWDG_FLAG_RVU)!=RESET)&&budget)--budget;
 if(!budget)return false;
 IWDG_ReloadCounter();
 IWDG_Enable();
 return true;
}
void gpio(GPIO_TypeDef* port,uint16_t pins,GPIOMode_TypeDef mode){
 GPIO_InitTypeDef g={};g.GPIO_Pin=pins;g.GPIO_Mode=mode;g.GPIO_Speed=GPIO_Speed_10MHz;GPIO_Init(port,&g);
}
void pwmInit(){
 // Every latch is low BEFORE changing output mode; PC0 LED is inactive high.
 RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA|RCC_APB2Periph_GPIOC|RCC_APB2Periph_GPIOD|RCC_APB2Periph_AFIO|RCC_APB2Periph_TIM1,ENABLE);
 RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2,ENABLE);
 GPIOA->BCR=board::MOTOR1_IN2;GPIOD->BCR=board::MOTOR1_IN1;
 GPIOC->BCR=board::MOTOR2_IN1|board::MOTOR2_IN2|board::SERVO1|board::SERVO2;
 GPIOC->BSHR=board::LED;
 gpio(GPIOA,board::MOTOR1_IN2,GPIO_Mode_Out_PP);gpio(GPIOD,board::MOTOR1_IN1,GPIO_Mode_Out_PP);
 gpio(GPIOC,board::MOTOR2_IN1|board::MOTOR2_IN2|board::SERVO1|board::SERVO2|board::LED,GPIO_Mode_Out_PP);
 // Explicitly free PA1/PA2 oscillator GPIO and retain SWIO PD1/NRST PD7.
 AFIO->PCFR1&=~((1u<<15)|(3u<<6)); // HSI, TIM1 default mapping
 TIM_TimeBaseInitTypeDef timer={};timer.TIM_Period=MOTOR_PERIOD-1;timer.TIM_Prescaler=0;
 timer.TIM_CounterMode=TIM_CounterMode_Up;timer.TIM_ClockDivision=TIM_CKD_DIV1;
 TIM_TimeBaseInit(TIM1,&timer);
 TIM_OCInitTypeDef oc={};oc.TIM_OCMode=TIM_OCMode_PWM1;oc.TIM_OutputState=TIM_OutputState_Enable;
 oc.TIM_OCPolarity=TIM_OCPolarity_High;oc.TIM_Pulse=0;
 TIM_OC1Init(TIM1,&oc);TIM_OC2Init(TIM1,&oc);TIM_OC3Init(TIM1,&oc);TIM_OC4Init(TIM1,&oc);
 // No CCR preload: emergency zeros take effect without waiting a PWM period.
 TIM_OC1PreloadConfig(TIM1,TIM_OCPreload_Disable);TIM_OC2PreloadConfig(TIM1,TIM_OCPreload_Disable);
 TIM_OC3PreloadConfig(TIM1,TIM_OCPreload_Disable);TIM_OC4PreloadConfig(TIM1,TIM_OCPreload_Disable);
 TIM1->BDTR|=TIM_OSSI|TIM_OSSR;
 gpio(GPIOA,board::MOTOR1_IN2,GPIO_Mode_AF_PP);gpio(GPIOD,board::MOTOR1_IN1,GPIO_Mode_AF_PP);
 gpio(GPIOC,board::MOTOR2_IN1|board::MOTOR2_IN2,GPIO_Mode_AF_PP);
 TIM_CtrlPWMOutputs(TIM1,DISABLE);TIM_Cmd(TIM1,ENABLE);
 timer.TIM_Period=19999;timer.TIM_Prescaler=47;TIM_TimeBaseInit(TIM2,&timer);
 RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1,ENABLE);
 configureEdge(DMA1_Channel2,&GPIOC->BSHR,&edgeMask,false);
 configureEdge(DMA1_Channel5,&GPIOC->BCR,&clearFirst,true);
 configureEdge(DMA1_Channel7,&GPIOC->BCR,&clearSecond,true);
 TIM2->CH1CVR=1500;TIM2->CH2CVR=1500;TIM2->CH3CVR=500;
 TIM2->DMAINTENR|=TIM_DMA_Update|TIM_DMA_CC1|TIM_DMA_CC2;
 TIM_ClearITPendingBit(TIM2,TIM_IT_Update|TIM_IT_CC1|TIM_IT_CC2|TIM_IT_CC3);
 TIM_ITConfig(TIM2,TIM_IT_CC3,ENABLE);
 NVIC_SetPriority(TIM2_IRQn,0x00);NVIC_EnableIRQ(TIM2_IRQn);
 NVIC_SetPriority(SysTicK_IRQn,0x00);
 TIM_Cmd(TIM2,ENABLE);
}
void i2cInit(){
 RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1,ENABLE);
 gpio(GPIOC,board::SDA|board::SCL,GPIO_Mode_AF_OD);
 I2C_InitTypeDef i={};i.I2C_ClockSpeed=100000;i.I2C_Mode=I2C_Mode_I2C;
 i.I2C_DutyCycle=I2C_DutyCycle_2;i.I2C_OwnAddress1=board::I2C_ADDRESS<<1;
 i.I2C_Ack=I2C_Ack_Enable;i.I2C_AcknowledgedAddress=I2C_AcknowledgedAddress_7bit;
 I2C_Init(I2C1,&i);I2C_Cmd(I2C1,ENABLE);
 NVIC_SetPriority(I2C1_EV_IRQn,0x40);NVIC_SetPriority(I2C1_ER_IRQn,0x40);
 NVIC_EnableIRQ(I2C1_EV_IRQn);NVIC_EnableIRQ(I2C1_ER_IRQn);
 I2C_ITConfig(I2C1,I2C_IT_BUF|I2C_IT_EVT|I2C_IT_ERR,ENABLE);
}
void applyOutputs(uint32_t now){
 (void)now;
 if(takeoverPending||busAbortPending||schedulerFault||clockFault||
    !watchdogReady||!controller.mayDrive()){fastStop();return;}
 const int8_t m0=controller.motor(0),m1=controller.motor(1);
 if(!m0&&!m1)motorStop();
 else {
  // Never write both directions high. Hardware timer owns the waveform.
  if(m0>=0)TIM1->CH2CVR=0;else TIM1->CH1CVR=0;
  if(m1>=0)TIM1->CH4CVR=0;else TIM1->CH3CVR=0;
  TIM1->CH1CVR=m0>0?uint16_t(m0)*24:0;TIM1->CH2CVR=m0<0?uint16_t(-m0)*24:0;
  TIM1->CH3CVR=m1>0?uint16_t(m1)*24:0;TIM1->CH4CVR=m1<0?uint16_t(-m1)*24:0;
  TIM1->BDTR|=TIM_MOE;
 }
 const uint16_t a=controller.servo(0),b=controller.servo(1);
 const uint32_t released=(servoUs[0]&&!a?board::SERVO1:0)|(servoUs[1]&&!b?board::SERVO2:0);
 servoUs[0]=a;servoUs[1]=b;
 if(!a&&!b){servoStop();return;}
 if(released){
  // A release may cancel a pending rise, but must never edit a live DMA word.
  if(risePending()&&(edgeMask&released))disarm();
  GPIOC->BCR=released;
 }
 // Only the timer ISR arms normal pulses, in the quiet interval.
}
}
uint16_t __attribute__((weak)) actionHardwareFaults(){return 0;}
bool __attribute__((weak)) actionReadCurrent(uint16_t raw[2]){(void)raw;return false;}
void actionSetup(){
 const uint32_t now=millis();bootAt=lastLoopAt=lastSafetyAt=now;lastTimerCnt=0;timerSeen=verifyRise=false;
 takeoverPending=schedulerFault=busAbortPending=false;watchdogReady=false;receiver.discard();txMode=false;txIndex=0;busFaults=0;
 const bool watchdogReset=RCC_GetFlagStatus(RCC_FLAG_IWDGRST)!=RESET;
 const bool warm=watchdogReset||RCC_GetFlagStatus(RCC_FLAG_PORRST)==RESET;
 RCC_ClearFlag();controller.begin(now,warm);slaveLatched=controller.latched();
 if(watchdogReset)controller.recordFault(FAULT_WATCHDOG_RESET);
 pwmInit();
 SystemCoreClockUpdate();
 clockFault=SystemCoreClock!=48000000||(RCC->CFGR0&(3u<<16))!=0;
 watchdogReady=startWatchdog();
 if(clockFault||!watchdogReady){
  controller.setHardwareFault((clockFault?FAULT_CLOCK:0)|(!watchdogReady?FAULT_WATCHDOG_CONFIG:0),now);
  fastStop();
 }
 controller.status(statusPublished);i2cInit();
 diagnostics.begin(debugData0);diagnostics.observe(now,statusPublished);
}
void actionLoop(){
 uint16_t currentRaw[2]={0xFFFF,0xFFFF};
 const bool currentAvailable=actionReadCurrent(currentRaw);
 const uint16_t activeFault=actionHardwareFaults();
 // Controller is shared with the safety ISR. Read time inside the lock,
 // bounded foreground only; no blocking operations in this critical region.
 noInterrupts();
 const uint32_t now=millis();
 controller.setCurrentReadings(currentAvailable,currentRaw);
 controller.recordFault(busFaults|receiver.faults());busFaults=0;
 controller.clearHardwareInput();
 if(activeFault||schedulerFault||clockFault||!watchdogReady)controller.setHardwareFault(activeFault|(schedulerFault?FAULT_SCHEDULER:0)|(clockFault?FAULT_CLOCK:0)|(!watchdogReady?FAULT_WATCHDOG_CONFIG:0),now);
 if(busAbortPending){controller.linkLost(now);busAbortPending=false;takeoverPending=false;}
 Frame f;
 if(receiver.take(f)){controller.receive(f,now);takeoverPending=false;}
 controller.tick(now);slaveLatched=controller.latched();
 applyOutputs(now);
 if(controller.led(now))GPIOC->BCR=board::LED;else GPIOC->BSHR=board::LED;
 controller.status(statusPublished);
 lastLoopAt=now; // progress only after output and coherent status committed
 interrupts();
 diagnostics.observe(now,statusPublished);diagnostics.poll(debugData0,debugData1);
 if(watchdogReady)IWDG_ReloadCounter(); // never feed from ISR
}
extern "C" void TIM2_IRQHandler(void) ACTION_ISR;
extern "C" void TIM2_IRQHandler(void){
 const uint16_t flags=TIM2->INTFR;
 TIM2->INTFR=uint16_t(~flags);
 if(flags&TIM_IT_CC3){
  const uint16_t cnt=TIM2->CNT,prior=TIM2->CH3CVR;
  if(timerSeen&&cnt<lastTimerCnt)verifyRise=risePending();
  if(verifyRise&&!risePending())verifyRise=false;
  if(verifyRise&&cnt>=COMPARE_MARGIN_US){
   // A normal rising transfer is consumed at wrap. If still pending,
   // don't let a stale descriptor fire in a later frame.
   verifyRise=false;controller.recordFault(FAULT_SERVO_TIMING);schedulerFault=true;fastStop();
  }
  lastTimerCnt=cnt;timerSeen=true;
  // Never program a past compare; delayed ISR rejoins the next future slot.
  TIM2->CH3CVR=nextSafetyCompare(cnt);
  const uint32_t now=millis();
  if(elapsedTimer(cnt,prior)>=1000||uint32_t(now-lastSafetyAt)>2)controller.recordFault(FAULT_TICK_LATE);
  lastSafetyAt=now;
  if(uint32_t(now-lastLoopAt)>=50||(DMA1->INTFR&(DMA1_FLAG_TE2|DMA1_FLAG_TE5|DMA1_FLAG_TE7))){schedulerFault=true;fastStop();}
  // Independently revoke expired motor/servo leases even if foreground stalls.
  const uint8_t expired=controller.expire(now);
  if(expired&EXPIRE_MOTOR)motorStop();
  if(expired&EXPIRE_SERVO)servoStop();
  if(!controller.mayDrive()||schedulerFault||clockFault||!watchdogReady||takeoverPending||busAbortPending)fastStop();
  else stageServos();
 }
}
extern "C" void I2C1_EV_IRQHandler(void) ACTION_ISR;
extern "C" void I2C1_EV_IRQHandler(void){
 uint16_t flags=I2C1->STAR1;
 // Drain RXNE before STOPF/ADDR: final data and STOP can be pending together.
 for(uint8_t n=0;n<2&&!txMode&&(flags&I2C_STAR1_RXNE);n++){
  receiver.byte(uint8_t(I2C_ReceiveData(I2C1)));flags=I2C1->STAR1;
 }
 // A pending STOP belongs to the OLD transaction. Finalize it before
 // opening a new address match; a repeated START also closes an old RX.
 if(flags&I2C_STAR1_STOPF){
  (void)I2C1->STAR1;I2C1->CTLR1|=I2C_CTLR1_PE;
  finishRx();txMode=false;
 }
 if(flags&I2C_STAR1_ADDR){
  finishRx();
  (void)I2C1->STAR1;
  const uint16_t direction=I2C1->STAR2;
  txMode=(direction&I2C_STAR2_TRA)!=0;txIndex=0;
  if(txMode){for(uint8_t i=0;i<STATUS_SIZE;i++)statusTx[i]=statusPublished[i];}
  else receiver.start();
  I2C1->CTLR2|=I2C_CTLR2_ITBUFEN;
 }
 if(txMode&&(I2C1->STAR1&I2C_STAR1_TXE)){
  I2C1->DATAR=txIndex<STATUS_SIZE?statusTx[txIndex++]:0xFF;
 }
}
extern "C" void I2C1_ER_IRQHandler(void) ACTION_ISR;
extern "C" void I2C1_ER_IRQHandler(void){
 const uint16_t errors=I2C1->STAR1;
 if(errors&I2C_STAR1_AF){ // master NACK ending a read is normal
  I2C1->STAR1=uint16_t(~I2C_STAR1_AF);txMode=false;I2C1->CTLR2&=~I2C_CTLR2_ITBUFEN;
 }
 const uint16_t bad=errors&(I2C_STAR1_BERR|I2C_STAR1_ARLO|I2C_STAR1_OVR|I2C_STAR1_TIMEOUT|I2C_STAR1_PECERR);
 if(bad){I2C1->STAR1=uint16_t(~bad);receiver.discard();txMode=false;I2C1->CTLR2&=~I2C_CTLR2_ITBUFEN;busFaults|=FAULT_I2C;busAbortPending=true;fastStop();I2C1->CTLR1|=I2C_CTLR1_ACK;}
}
