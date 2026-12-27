#pragma once
#include <stdint.h>
typedef uint32_t GPIOMode_TypeDef;
struct GPIO_TypeDef{uint32_t BCR=0,BSHR=0;};
struct TIM_TypeDef{uint16_t BDTR=0;uint32_t CH1CVR=0,CH2CVR=0,CH3CVR=0,CH4CVR=0;uint16_t INTFR=0,CNT=0,DMAINTENR=0;};
struct I2C_TypeDef{uint16_t CTLR1=0,CTLR2=0,STAR1=0,STAR2=0,DATAR=0;};
struct RCC_TypeDef{uint32_t CFGR0=0;};struct AFIO_TypeDef{uint32_t PCFR1=0;};
static GPIO_TypeDef ga,gc,gd;static TIM_TypeDef t1,t2;static I2C_TypeDef i1;static RCC_TypeDef rcc;static AFIO_TypeDef afio;
#define GPIOA (&ga)
#define GPIOC (&gc)
#define GPIOD (&gd)
#define TIM1 (&t1)
#define TIM2 (&t2)
#define I2C1 (&i1)
#define RCC (&rcc)
#define AFIO (&afio)
static uint32_t fakeNow=0,SystemCoreClock=48000000;static bool fakePor=true,fakeWdgReset=false,fakeLsiReady=true;
static bool fakeIwdgEnabled=false;static unsigned fakeIwdgFeeds=0;static uint16_t fakeIwdgReload=0;
static uint32_t fakeMicros=0,delayTotal=0;
static uint16_t delayFirst=0,delaySecond=0;static int delayCalls=0;
inline uint32_t millis(){return fakeNow;}
inline uint32_t micros(){return fakeMicros;}
inline void delayMicroseconds(uint32_t us){if(delayCalls++==0)delayFirst=us;else delaySecond=us;delayTotal+=us;fakeMicros+=us;}
inline void noInterrupts(){}inline void interrupts(){}
struct GPIO_InitTypeDef{uint16_t GPIO_Pin;uint32_t GPIO_Mode,GPIO_Speed;};
struct TIM_TimeBaseInitTypeDef{uint16_t TIM_Period,TIM_Prescaler,TIM_CounterMode,TIM_ClockDivision;};
struct TIM_OCInitTypeDef{uint16_t TIM_OCMode,TIM_OutputState,TIM_OCPolarity,TIM_Pulse;};
struct I2C_InitTypeDef{uint32_t I2C_ClockSpeed;uint16_t I2C_Mode,I2C_DutyCycle,I2C_OwnAddress1,I2C_Ack,I2C_AcknowledgedAddress;};
constexpr uint16_t GPIO_Pin_0=1,GPIO_Pin_1=2,GPIO_Pin_2=4,GPIO_Pin_3=8,GPIO_Pin_4=16,GPIO_Pin_6=64,GPIO_Pin_7=128;
constexpr uint16_t TIM_MOE=0x8000,TIM_OSSI=0x400,TIM_OSSR=0x800;
constexpr uint16_t TIM_IT_Update=1,TIM_IT_CC1=2,TIM_IT_CC2=4,TIM_IT_CC3=8;
constexpr uint16_t I2C_STAR1_ADDR=2,I2C_STAR1_STOPF=16,I2C_STAR1_RXNE=64,I2C_STAR1_TXE=128;
constexpr uint16_t I2C_STAR1_BERR=256,I2C_STAR1_ARLO=512,I2C_STAR1_AF=1024,I2C_STAR1_OVR=2048,I2C_STAR1_PECERR=4096,I2C_STAR1_TIMEOUT=16384;
constexpr uint16_t I2C_STAR2_TRA=4,I2C_CTLR2_ITBUFEN=0x400,I2C_CTLR1_PE=1,I2C_CTLR1_ACK=0x400;
constexpr int ENABLE=1,DISABLE=0,RESET=0,RCC_FLAG_PORRST=1,RCC_FLAG_IWDGRST=2,RCC_FLAG_LSIRDY=3;
constexpr int RCC_APB2Periph_GPIOA=1,RCC_APB2Periph_GPIOC=4,RCC_APB2Periph_GPIOD=8,RCC_APB2Periph_AFIO=16,RCC_APB2Periph_TIM1=32;
constexpr int RCC_APB1Periph_TIM2=1,RCC_APB1Periph_I2C1=2;
constexpr int GPIO_Mode_Out_PP=1,GPIO_Mode_AF_PP=2,GPIO_Mode_AF_OD=3,GPIO_Mode_IN_FLOATING=4,GPIO_Speed_10MHz=1;
constexpr int TIM_CounterMode_Up=0,TIM_CKD_DIV1=0,TIM_OCMode_PWM1=0,TIM_OutputState_Enable=1,TIM_OCPolarity_High=0,TIM_OCPreload_Disable=0,TIM_OCPreload_Enable=1;
constexpr int TIM2_IRQn=0,SysTicK_IRQn=1,I2C1_EV_IRQn=2,I2C1_ER_IRQn=3;
constexpr int I2C_Mode_I2C=0,I2C_DutyCycle_2=0,I2C_Ack_Enable=1,I2C_AcknowledgedAddress_7bit=0,I2C_IT_BUF=4,I2C_IT_EVT=2,I2C_IT_ERR=1;
static I2C_InitTypeDef capturedI2c={};static TIM_TimeBaseInitTypeDef capturedMotor={},capturedServo={};
inline void RCC_APB2PeriphClockCmd(int,int){}inline void RCC_APB1PeriphClockCmd(int,int){}
inline void GPIO_Init(GPIO_TypeDef*,GPIO_InitTypeDef*){}
inline void TIM_TimeBaseInit(TIM_TypeDef* t,TIM_TimeBaseInitTypeDef* p){(t==TIM1?capturedMotor:capturedServo)=*p;}
inline void TIM_OC1Init(TIM_TypeDef*,TIM_OCInitTypeDef*){}inline void TIM_OC2Init(TIM_TypeDef*,TIM_OCInitTypeDef*){}
inline void TIM_OC3Init(TIM_TypeDef*,TIM_OCInitTypeDef*){}inline void TIM_OC4Init(TIM_TypeDef*,TIM_OCInitTypeDef*){}
inline void TIM_OC1PreloadConfig(TIM_TypeDef*,int){}inline void TIM_OC2PreloadConfig(TIM_TypeDef*,int){}
inline void TIM_OC3PreloadConfig(TIM_TypeDef*,int){}inline void TIM_OC4PreloadConfig(TIM_TypeDef*,int){}
inline void TIM_CtrlPWMOutputs(TIM_TypeDef* t,int state){if(state==ENABLE)t->BDTR|=TIM_MOE;else t->BDTR&=~TIM_MOE;}
inline void TIM_Cmd(TIM_TypeDef*,int){}inline void TIM_ClearITPendingBit(TIM_TypeDef* t,int){t->INTFR=0;}
inline void TIM_ITConfig(TIM_TypeDef*,int,int){}inline void NVIC_SetPriority(int,int){}inline void NVIC_EnableIRQ(int){}
inline void I2C_Init(I2C_TypeDef*,I2C_InitTypeDef* p){capturedI2c=*p;}inline void I2C_Cmd(I2C_TypeDef*,int){}
inline void I2C_ITConfig(I2C_TypeDef*,int,int){}
inline uint16_t I2C_ReceiveData(I2C_TypeDef* t){t->STAR1&=~I2C_STAR1_RXNE;return t->DATAR;}
inline int RCC_GetFlagStatus(int f){return f==RCC_FLAG_PORRST?fakePor:f==RCC_FLAG_IWDGRST?fakeWdgReset:fakeLsiReady;}inline void RCC_ClearFlag(){fakePor=false;fakeWdgReset=false;}
inline void RCC_LSICmd(int){}
constexpr uint16_t IWDG_WriteAccess_Enable=0x5555,IWDG_Prescaler_32=3,IWDG_FLAG_PVU=1,IWDG_FLAG_RVU=2;
inline void IWDG_WriteAccessCmd(uint16_t){}inline void IWDG_SetPrescaler(uint8_t){}
inline void IWDG_SetReload(uint16_t n){fakeIwdgReload=n;}inline int IWDG_GetFlagStatus(uint16_t){return RESET;}
inline void IWDG_ReloadCounter(){++fakeIwdgFeeds;}inline void IWDG_Enable(){fakeIwdgEnabled=true;}
inline void SystemCoreClockUpdate(){}

struct DMA_Channel_TypeDef{uint32_t CFGR=0,CNTR=0;uintptr_t PADDR=0,MADDR=0;};
struct DMA_TypeDef{uint32_t INTFR=0,INTFCR=0;};
static DMA_Channel_TypeDef dma2,dma5,dma7;
static DMA_TypeDef dma;
#define DMA1 (&dma)
#define DMA1_Channel2 (&dma2)
#define DMA1_Channel5 (&dma5)
#define DMA1_Channel7 (&dma7)
constexpr uint32_t RCC_AHBPeriph_DMA1=1,DMA_CFGR1_EN=1,DMA_CFGR1_DIR=16,DMA_CFGR1_CIRC=32,
 DMA_CFGR1_MSIZE_1=2048,DMA_CFGR1_PSIZE_1=512,DMA1_FLAG_TC2=32,DMA1_FLAG_HT2=64,DMA1_FLAG_TE2=128,DMA1_FLAG_TE5=0x80000,DMA1_FLAG_TE7=0x8000000;
constexpr uint16_t TIM_DMA_Update=256,TIM_DMA_CC1=512,TIM_DMA_CC2=1024;
inline void RCC_AHBPeriphClockCmd(int,int){}
