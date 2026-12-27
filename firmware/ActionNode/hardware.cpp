#include <Arduino.h>
#include "board_config.h"
#include "controller.h"
#include "transport.h"
#include "hardware.h"
#include "diagnostics.h"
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
volatile bool takeoverPending=false, schedulerFault=false, slaveLatched=false;
bool clockFault=false;
volatile uint32_t lastLoopAt=0,bootAt=0;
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
 edgeMask=0;
}
void stageServos(){
 // Only update both compares in the quiet part of the current frame.
 disarm();
 if(!slaveLatched||takeoverPending||schedulerFault||clockFault)return;
 if(TIM2->CNT<3000 || TIM2->CNT>19500)return;
 uint16_t a=servoUs[0],b=servoUs[1];
 if(!a&&!b)return;
 TIM2->CH1CVR=a?a:1500;
 TIM2->CH2CVR=b?b:1500;
 edgeMask=(a?board::SERVO1:0)|(b?board::SERVO2:0);
 DMA1_Channel2->CNTR=1;
 DMA1_Channel2->CFGR|=DMA_CFGR1_EN;
}
void fastStop(){
 disarm();
 GPIOC->BCR=board::SERVO1|board::SERVO2;
 TIM1->BDTR&=~TIM_MOE;
 TIM1->CH1CVR=TIM1->CH2CVR=TIM1->CH3CVR=TIM1->CH4CVR=0;
 servoUs[0]=servoUs[1]=SAFE_SERVO_US;
}
void finishRx(){if(receiver.finish()){takeoverPending=true;fastStop();}}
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
 TIM_CtrlPWMOutputs(TIM1,ENABLE);TIM_Cmd(TIM1,ENABLE);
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
 if(takeoverPending||schedulerFault||(!slaveLatched&&uint32_t(now-bootAt)>=SELFTEST_LIMIT_MS)){fastStop();return;}
 const int8_t m0=controller.motor(0),m1=controller.motor(1);
 // Clear opposite inputs first, even if a future caller breaks the high-level guard.
 if(m0>=0)TIM1->CH2CVR=0;else TIM1->CH1CVR=0;
 if(m1>=0)TIM1->CH4CVR=0;else TIM1->CH3CVR=0;
 TIM1->CH1CVR=m0>0?uint16_t(m0)*24:0;TIM1->CH2CVR=m0<0?uint16_t(-m0)*24:0;
 TIM1->CH3CVR=m1>0?uint16_t(m1)*24:0;TIM1->CH4CVR=m1<0?uint16_t(-m1)*24:0;
 TIM1->BDTR|=TIM_MOE;
 servoUs[0]=controller.servo(0);servoUs[1]=controller.servo(1);
 // Suppress a previously armed rise even when STOP arrives just before wrap.
 if(!servoUs[0]&&!servoUs[1])disarm();
 else if(!servoUs[0])edgeMask&=~uint32_t(board::SERVO1);
 else if(!servoUs[1])edgeMask&=~uint32_t(board::SERVO2);
}
}
uint16_t __attribute__((weak)) actionHardwareFaults(){return 0;}
bool __attribute__((weak)) actionReadCurrent(uint16_t raw[2]){(void)raw;return false;}
void actionSetup(){
 const uint32_t now=millis();bootAt=lastLoopAt=now;
 const bool warm=RCC_GetFlagStatus(RCC_FLAG_PORRST)==RESET;
 RCC_ClearFlag();controller.begin(now,warm);slaveLatched=controller.latched();
 pwmInit();
 // F_CPU is insufficient proof: verify the actual runtime clock and PLL source.
 SystemCoreClockUpdate();
 clockFault=SystemCoreClock!=48000000||(RCC->CFGR0&(3u<<16))!=0;
 if(clockFault){controller.setHardwareFault(FAULT_CLOCK,now);fastStop();}
 controller.status(statusPublished);i2cInit();
 diagnostics.begin(debugData0);diagnostics.observe(now,statusPublished);
}
void actionLoop(){
 const uint32_t now=millis();
 uint16_t currentRaw[2]={0xFFFF,0xFFFF};
 const bool currentAvailable=actionReadCurrent(currentRaw);
 const uint16_t activeFault=actionHardwareFaults(); // optional, must be bounded/nonblocking
 noInterrupts();
 lastLoopAt=now;
 controller.setCurrentReadings(currentAvailable,currentRaw);
 controller.recordFault(busFaults|receiver.faults());busFaults=0;
 controller.clearHardwareInput();
 if(activeFault||schedulerFault||clockFault)controller.setHardwareFault(activeFault|(schedulerFault?FAULT_SCHEDULER:0)|(clockFault?FAULT_CLOCK:0),now);
 Frame f;
 if(receiver.take(f)){
  controller.receive(f,now);takeoverPending=false;

 }
 controller.tick(now);slaveLatched=controller.latched();
 applyOutputs(now);
 if(controller.led(now))GPIOC->BCR=board::LED;else GPIOC->BSHR=board::LED;
 controller.status(statusPublished);
 interrupts();

 diagnostics.observe(now,statusPublished);diagnostics.poll(debugData0,debugData1);
}
extern "C" void TIM2_IRQHandler(void) ACTION_ISR;
extern "C" void TIM2_IRQHandler(void){
 const uint16_t flags=TIM2->INTFR;
 TIM2->INTFR=uint16_t(~flags);
 if(flags&TIM_IT_CC3){
  uint16_t next=TIM2->CH3CVR+1000;if(next>=20000)next-=20000;TIM2->CH3CVR=next;
  const uint32_t now=millis();
  if(uint32_t(now-lastLoopAt)>=50 || (DMA1->INTFR&(DMA1_FLAG_TE2|DMA1_FLAG_TE5|DMA1_FLAG_TE7))){schedulerFault=true;fastStop();}
  if(!slaveLatched&&uint32_t(now-bootAt)>=SELFTEST_LIMIT_MS)fastStop();
  if(next==19500)stageServos();
 }
}
extern "C" void I2C1_EV_IRQHandler(void) ACTION_ISR;
extern "C" void I2C1_EV_IRQHandler(void){
 uint16_t flags=I2C1->STAR1;
 // Drain RXNE before STOPF/ADDR: final data and STOP can be pending together.
 for(uint8_t n=0;n<2&&!txMode&&(flags&I2C_STAR1_RXNE);n++){
  receiver.byte(uint8_t(I2C_ReceiveData(I2C1)));flags=I2C1->STAR1;
 }
 if(flags&I2C_STAR1_ADDR){
  finishRx();
  const uint16_t direction=I2C1->STAR2; // STAR1 read above + STAR2 clears ADDR.
  txMode=(direction&I2C_STAR2_TRA)!=0;txIndex=0;
  if(txMode){for(uint8_t i=0;i<STATUS_SIZE;i++)statusTx[i]=statusPublished[i];}
  else receiver.start();
  I2C1->CTLR2|=I2C_CTLR2_ITBUFEN;
 }
 if(flags&I2C_STAR1_STOPF){
  (void)I2C1->STAR1;I2C1->CTLR1|=I2C_CTLR1_PE; // documented STOPF clear sequence
  finishRx();txMode=false;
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
 if(bad){I2C1->STAR1=uint16_t(~bad);receiver.abort();txMode=false;busFaults|=FAULT_I2C;I2C1->CTLR1|=I2C_CTLR1_ACK;}
}
