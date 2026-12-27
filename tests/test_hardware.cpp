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
int hardwareTests(){
 actionSetup();assert(capturedI2c.I2C_OwnAddress1==0x62);assert(capturedMotor.TIM_Period==2399&&capturedServo.TIM_Period==19999&&capturedServo.TIM_Prescaler==47);
 for(uint32_t t=0;t<=3700;t++)run(t);assert(!t1.CH1CVR&&!t1.CH2CVR);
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
 fakeNow=4278;t2.INTFR=TIM_IT_CC3;t2.CH3CVR=19000;TIM2_IRQHandler();assert(t2.CH3CVR==0);assert(schedulerFault&&!(t1.BDTR&TIM_MOE));run(4278);assert(controller.state()==SLAVE_HW_FAULT);
 // Clock faults cannot be cleared by a remote CLEAR_FAULTS command.
 schedulerFault=false;SystemCoreClock=24000000;fakePor=true;fakeNow=0;actionSetup();send(packet(HELLO,1));run(1);send(packet(CLEAR_FAULTS,2));run(2);assert(controller.state()==SLAVE_HW_FAULT);assert(controller.faults()&FAULT_CLOCK);
 puts("hardware integration tests passed (register model; no electrical claims)");return 0;
}
