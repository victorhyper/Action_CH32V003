#define ACTION_HOST_TEST 1
#define ACTION_HSI_CLOCK 1
#define ACTION_NODE_ID 1
#include "../firmware/ActionNode/hardware.cpp"
#include <assert.h>
#include <stdio.h>
static Frame packet(Command cmd,uint8_t seq){Frame f={};f.bytes[0]=0xA5;f.bytes[1]=0x5A;f.bytes[2]=1;f.bytes[3]=1;f.bytes[4]=cmd;f.bytes[5]=seq;seal(f);return f;}
static void ev(uint16_t flags){i1.STAR1=flags;I2C1_EV_IRQHandler();}
static void send(const Frame& f,bool combinedStop=false){
 i1.STAR2=0;ev(I2C_STAR1_ADDR);
 for(uint8_t i=0;i<16;i++){i1.DATAR=f.bytes[i];ev(I2C_STAR1_RXNE|((combinedStop&&i==15)?I2C_STAR1_STOPF:0));}
 if(!combinedStop)ev(I2C_STAR1_STOPF);
}
static void run(uint32_t now){fakeNow=now;actionLoop();}
static void resetModel(bool watchdogReset=false,bool lsi=true){
 ga={};gc={};gd={};t1={};t2={};i1={};rcc={};afio={};dma2={};dma5={};dma7={};dma={};
 fakeNow=0;SystemCoreClock=48000000;fakePor=!watchdogReset;fakeWdgReset=watchdogReset;
 fakeLsiReady=lsi;fakeIwdgEnabled=false;fakeIwdgFeeds=0;
 actionSetup();
}
static Frame actuator(uint8_t seq,int8_t m,uint16_t a,uint16_t b){
 Frame f=packet(SET_OUTPUTS,seq);f.bytes[6]=uint8_t(m);f.bytes[8]=a;f.bytes[9]=a>>8;f.bytes[10]=b;f.bytes[11]=b>>8;seal(f);return f;
}
static void safety(uint32_t ms,uint16_t cnt,uint16_t prior){
 fakeNow=ms;t2.CNT=cnt;t2.CH3CVR=prior;t2.INTFR=TIM_IT_CC3;TIM2_IRQHandler();
}
static void regressionTests(){
 resetModel();send(packet(HELLO,1));run(1);
 send(actuator(2,100,1700,0));send(packet(STOP,3));assert(!(t1.BDTR&TIM_MOE));run(2);
 assert(statusPublished[8]==3&&!controller.motor(0)&&!controller.servo(0));
 send(actuator(4,100,1700,0));run(3);assert(t1.CH1CVR==2400);
 send(packet(STOP,3));assert(!(t1.BDTR&TIM_MOE));run(4);assert(!controller.motor(0)&&statusPublished[8]==4);
 // New ADDR plus old STOPF must not close the new transaction.
 i1.STAR2=0;ev(I2C_STAR1_ADDR|I2C_STAR1_STOPF);
 Frame f=actuator(5,100,1700,0);for(auto byte:f.bytes){i1.DATAR=byte;ev(I2C_STAR1_RXNE);}ev(I2C_STAR1_STOPF);run(5);
 assert(statusPublished[8]==5&&t1.CH1CVR==2400);
 run(104);safety(105,5000,4500); // 100ms since accepted servo command; foreground paused
 assert(!controller.servo(0)&&!(dma2.CFGR&DMA_CFGR1_EN)&&t1.CH1CVR==2400);
 run(504);safety(505,1000,500);assert(!controller.motor(0)&&!(t1.BDTR&TIM_MOE));
 safety(506,3000,500);assert(t2.CH3CVR==3500&&t2.CH3CVR>t2.CNT);
 resetModel();send(packet(HELLO,1));run(1);send(actuator(2,100,1700,0));run(2);
 i1.STAR1=I2C_STAR1_BERR;I2C1_ER_IRQHandler();assert(!(t1.BDTR&TIM_MOE));run(3);
 assert(controller.state()==SLAVE_FAILSAFE&&!controller.motor(0));
 // Watchdog feed exclusively at completed foreground, no ISR reload.
 unsigned before=fakeIwdgFeeds;safety(4,3500,3500);assert(fakeIwdgFeeds==before);
 run(5);assert(fakeIwdgFeeds==before+1);
 resetModel(true);assert(controller.state()==SLAVE_FAILSAFE&&controller.faults()&FAULT_WATCHDOG_RESET);assert(!(t1.BDTR&TIM_MOE));
 resetModel(false,false);send(packet(HELLO,1));run(1);assert(controller.state()==SLAVE_HW_FAULT&&controller.faults()&FAULT_WATCHDOG_CONFIG);assert(!(t1.BDTR&TIM_MOE));
 // DMA descriptor consumed after one update; a stale unconsumed descriptor
 // observed past wrap must be cancelled rather than fire a frame late.
 resetModel();send(packet(HELLO,1));run(1);send(actuator(2,0,1700,0));run(2);
 safety(3,3500,3500);assert(risePending());
 safety(4,19500,19500);assert(risePending());
 safety(5,500,500);assert(schedulerFault&&!risePending()&&(controller.faults()&FAULT_SERVO_TIMING));
 puts("Rev10 regressions: urgent/stale STOP, combined I2C flags, exact ISR leases, late compare, bus fault, independent watchdog and DMA missed-rise containment passed");
}
static void waveformTests(){
 resetModel();send(packet(HELLO,1));run(0);
 uint32_t rng=0x5eeda123u,irqAt=0xffffffffu,nextCommand=1000;
 uint16_t width[2]={},latched[2]={};uint32_t start[2]={};bool high[2]={};
 unsigned count[2]={},sequence=1;uint32_t lastRise[2]={};
 auto random=[&](){rng=rng*1664525u+1013904223u;return rng;};
 for(uint32_t t=1;t<300000;t++){
  const uint16_t cnt=t%SERVO_FRAME_US;t2.CNT=cnt;fakeNow=t/1000;
  if(cnt==0&&risePending()){
   for(unsigned j=0;j<2;j++)if(edgeMask&(j?board::SERVO2:board::SERVO1)){
    assert(!high[j]);high[j]=true;start[j]=t;latched[j]=j?t2.CH2CVR:t2.CH1CVR;
    if(lastRise[j])assert(t-lastRise[j]==SERVO_FRAME_US);
    lastRise[j]=t;
   }
   dma2.CNTR=0; // simulated single transfer at the timer update
  }
  for(unsigned j=0;j<2;j++)if(high[j]&&cnt==(j?t2.CH2CVR:t2.CH1CVR)){
   width[j]=t-start[j];assert(width[j]==latched[j]&&width[j]>=1000&&width[j]<=2000);high[j]=false;++count[j];
  }
  if(t==nextCommand){
   uint16_t a=1000+random()%1001,b=1000+random()%1001;
   send(actuator(uint8_t(++sequence),0,a,b));nextCommand=t+7000+random()%13000;
  }
  if(cnt==t2.CH3CVR&&irqAt==0xffffffffu)irqAt=t+random()%1501;
  if(t==irqAt){t2.INTFR=TIM_IT_CC3;TIM2_IRQHandler();irqAt=0xffffffffu;}
  if(t%1000==0)actionLoop();
  if(high[0]){assert(t2.CH1CVR==latched[0]);}
  if(high[1]){assert(t2.CH2CVR==latched[1]);}
 }
 assert(count[0]==14&&count[1]==14&&!schedulerFault);
 puts("Rev10 DMA frame model: 28 intact pulses at 20ms spacing, randomized requests and 0..1500us IRQ latency; actual silicon waveform still untested");
}
int hardwareTests(){
 actionSetup();assert(capturedI2c.I2C_OwnAddress1==0x62);assert(capturedMotor.TIM_Period==2399&&capturedServo.TIM_Period==19999&&capturedServo.TIM_Prescaler==47);
 for(uint32_t t=0;t<=3700;t++){run(t);}assert(!t1.CH1CVR&&!t1.CH2CVR);
 assert(fakeIwdgEnabled&&fakeIwdgReload==399&&fakeIwdgFeeds>0);
 send(packet(HELLO,1),true);assert(!(t1.BDTR&TIM_MOE));assert(takeoverPending);run(3701);assert(controller.state()==SLAVE_ACTIVE);assert(t1.CH1CVR==0&&t1.CH2CVR==0);
 Frame f=packet(SET_OUTPUTS,2);f.bytes[6]=25;f.bytes[7]=uint8_t(-25);f.bytes[8]=0x14;f.bytes[9]=5;f.bytes[10]=0xA4;f.bytes[11]=6;seal(f);delayCalls=0;delayFirst=delaySecond=0;gc.BSHR=gc.BCR=0;send(f);run(3702);assert(t1.CH1CVR==600&&t1.CH2CVR==0&&t1.CH3CVR==0&&t1.CH4CVR==600);
 // A command only stages the pair. Both rising edges use one TIM2 update.
 assert(!delayCalls && !dma2.CNTR);
 auto stage=[](){t2.CNT=t2.CH3CVR=18500;t2.INTFR=TIM_IT_CC3;TIM2_IRQHandler();};
 stage();assert(dma2.CNTR==1 && (dma2.CFGR&1) && edgeMask==192);
 assert(t2.CH1CVR==1300 && t2.CH2CVR==1700);
 assert((dma5.CFGR&33)==33 && (dma7.CFGR&33)==33);
 dma2.CNTR=0;run(3725);stage();assert(dma2.CNTR==1); // independent of I2C writes
 Frame one=f;one.bytes[5]=3;one.bytes[8]=one.bytes[9]=0;seal(one);send(one);run(3726);
 stage();assert(edgeMask==128 && t2.CH2CVR==1700);
 run(3827);stage();assert(!(dma2.CFGR&1)); // shorter servo lease
 // Status read is frozen for the full transaction; overread returns FF.
 i1.STAR2=I2C_STAR2_TRA;ev(I2C_STAR1_ADDR|I2C_STAR1_TXE);assert(i1.DATAR==0x5A);
 for(int i=1;i<24;i++){ev(I2C_STAR1_TXE);assert(i1.DATAR==statusTx[i]);}ev(I2C_STAR1_TXE);assert(i1.DATAR==0xFF);
 i1.STAR1=I2C_STAR1_AF;I2C1_ER_IRQHandler();assert(!txMode&&!busFaults);
 run(4226);assert(controller.state()==SLAVE_FAILSAFE);assert(t1.CH1CVR==0&&t1.CH4CVR==0);
 // Repeated-start boundary finalizes an exact frame, without requiring STOP.
 Frame h=packet(HELLO,9);i1.STAR2=0;ev(I2C_STAR1_ADDR);for(auto b:h.bytes){i1.DATAR=b;ev(I2C_STAR1_RXNE);}i1.STAR2=I2C_STAR2_TRA;ev(I2C_STAR1_ADDR);assert(takeoverPending);run(4227);assert(controller.state()==SLAVE_ACTIVE);
 i1.STAR1=I2C_STAR1_BERR;I2C1_ER_IRQHandler();run(4228);assert(controller.faults()&FAULT_I2C);
 fakeNow=4278;t2.INTFR=TIM_IT_CC3;t2.CNT=19000;t2.CH3CVR=19000;TIM2_IRQHandler();assert(t2.CH3CVR==19500);assert(schedulerFault&&!(t1.BDTR&TIM_MOE));run(4278);assert(controller.state()==SLAVE_HW_FAULT);
 // Clock faults cannot be cleared by a remote CLEAR_FAULTS command.
 schedulerFault=false;SystemCoreClock=24000000;fakePor=true;fakeNow=0;actionSetup();send(packet(HELLO,1));run(1);send(packet(CLEAR_FAULTS,2));run(2);assert(controller.state()==SLAVE_HW_FAULT);assert(controller.faults()&FAULT_CLOCK);assert(!(t1.BDTR&TIM_MOE));
 regressionTests();waveformTests();
 puts("hardware integration tests passed (register model; no electrical claims)");return 0;
}
