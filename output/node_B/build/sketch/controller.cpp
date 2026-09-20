#line 1 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/controller.cpp"
#include "controller.h"
namespace action {
uint8_t crc8(const uint8_t* data,size_t n) {
 uint8_t crc=0;
 for(size_t i=0;i<n;i++){crc^=data[i];for(uint8_t b=0;b<8;b++)crc=(crc&0x80)?uint8_t((crc<<1)^7):uint8_t(crc<<1);}
 return crc;
}
void seal(Frame& f){f.bytes[15]=crc8(f.bytes,15);}
bool validFrame(const Frame& f,uint8_t node){
 const uint8_t* p=f.bytes;
 if(p[0]!=0xA5||p[1]!=0x5A||p[2]!=1||p[3]!=node||p[14]||crc8(p,15)!=p[15])return false;
 if(p[4]<HELLO||p[4]>CLEAR_FAULTS)return false;
 if(p[4]==SET_OUTPUTS){
  const int8_t m0=static_cast<int8_t>(p[6]),m1=static_cast<int8_t>(p[7]);
  const uint16_t s0=p[8]|uint16_t(p[9])<<8,s1=p[10]|uint16_t(p[11])<<8;
  return m0>=-MAX_MOTOR_PERCENT&&m0<=MAX_MOTOR_PERCENT&&m1>=-MAX_MOTOR_PERCENT&&m1<=MAX_MOTOR_PERCENT&&s0>=MIN_SERVO_US&&s0<=MAX_SERVO_US&&s1>=MIN_SERVO_US&&s1<=MAX_SERVO_US&&!p[12]&&!p[13];
 }
 for(uint8_t i=6;i<14;i++)if(p[i])return false;
 return true;
}
void Controller::begin(uint32_t now,bool warmReset){
 bootAt_=phaseAt_=lastRx_=now;phase_=lastSeq_=0;faults_=activeHw_=latchedHw_=0;
 slave_=warmReset;timedOut_=warmReset;haveSeq_=false;
 for(auto& m:motors_){m=Motor{};m.zeroSince=now;}
 neutral(now);state_=warmReset?SLAVE_FAILSAFE:BOOT_SAFE;
}
void Controller::neutral(uint32_t now){
 for(auto& m:motors_){if(m.applied)m.zeroSince=now;m.target=m.applied=0;}
 servos_[0]=servos_[1]=SAFE_SERVO_US;
}
void Controller::refreshState(){
 if(slave_)state_=latchedHw_?SLAVE_HW_FAULT:(timedOut_?SLAVE_FAILSAFE:SLAVE_ACTIVE);
}
void Controller::motorTick(uint32_t now){
 for(auto& m:motors_){
  const int8_t dir=m.target>0?1:(m.target<0?-1:0);
  if(!dir){if(m.applied)m.zeroSince=now;m.applied=0;continue;}
  if(m.applied&&dir!=m.lastDirection){m.applied=0;m.zeroSince=now;continue;}
  if(m.lastDirection&&dir!=m.lastDirection&&uint32_t(now-m.zeroSince)<REVERSE_DEAD_MS){m.applied=0;continue;}
  m.applied=m.target;m.lastDirection=dir;
 }
}
void Controller::selftestStep(){
 servos_[0]=servos_[1]=SAFE_SERVO_US;motors_[0].target=motors_[1].target=0;
 static const uint16_t positions[]={1500,1300,1500,1700,1500};
 if(phase_<10)servos_[phase_/5]=positions[phase_%5];
 else if(phase_<18){uint8_t p=phase_-10;motors_[p/4].target=(p%4==0)?25:((p%4==2)?-25:0);}
}
void Controller::tick(uint32_t now){
 if(slave_){
  if(uint32_t(now-lastRx_)>=COMM_TIMEOUT_MS){if(!timedOut_)faults_|=FAULT_TIMEOUT;timedOut_=true;neutral(now);}
  if(latchedHw_)neutral(now);
  refreshState();motorTick(now);return;
 }
 if(uint32_t(now-bootAt_)>=SELFTEST_LIMIT_MS){neutral(now);state_=WAIT_MASTER;return;}
 if(latchedHw_){neutral(now);state_=SELFTEST_FAULT;return;}
 if(state_==BOOT_SAFE){if(uint32_t(now-bootAt_)<700)return;state_=SELFTEST;phaseAt_=now;selftestStep();}
 else if(state_==SELFTEST){
  const uint32_t duration=(phase_<10)?300:((phase_<18&&((phase_-10)%2==0))?500:300);
  if(phase_<18&&uint32_t(now-phaseAt_)>=duration){phase_++;phaseAt_=now;selftestStep();}
 }
 motorTick(now);
}
bool Controller::receive(const Frame& f,uint32_t now){
 if(!validFrame(f,node_)){faults_|=FAULT_BAD_FRAME;return false;}
 const uint8_t cmd=f.bytes[4],seq=f.bytes[5];
 if(cmd==GET_STATUS)return true; // Queries/scans never establish control or keep motors alive.
 tick(now); // A packet at/after the deadline cannot conceal a timeout.
 if(cmd==HELLO){slave_=true;timedOut_=false;haveSeq_=true;lastSeq_=seq;lastRx_=now;neutral(now);refreshState();return true;}
 if(!slave_)return false;
 const uint8_t delta=uint8_t(seq-lastSeq_);
 if(!haveSeq_||!delta||delta>127)return false;
 haveSeq_=true;lastSeq_=seq;lastRx_=now;
 const bool recovering=timedOut_;timedOut_=false;
 if(cmd==CLEAR_FAULTS){if(!activeHw_){latchedHw_=faults_=0;}neutral(now);}
 else if(cmd==STOP||recovering)neutral(now);
 else if(cmd==SET_OUTPUTS&&!latchedHw_){
  motors_[0].target=static_cast<int8_t>(f.bytes[6]);motors_[1].target=static_cast<int8_t>(f.bytes[7]);
  servos_[0]=f.bytes[8]|uint16_t(f.bytes[9])<<8;servos_[1]=f.bytes[10]|uint16_t(f.bytes[11])<<8;
 }
 refreshState();return true;
}
void Controller::setHardwareFault(uint16_t bits,uint32_t now){
 activeHw_|=bits;latchedHw_|=bits;faults_|=bits;neutral(now);
 if(slave_)refreshState();else if(state_!=WAIT_MASTER)state_=SELFTEST_FAULT;
}
bool Controller::led(uint32_t now)const{
 uint32_t t=now-bootAt_,p=t%1000;
 if(state_==BOOT_SAFE)return (t<120)||(node_==2&&t>=240&&t<360);
 if(state_==SELFTEST)return p<70||(p>=170&&p<240);
 if(state_==SELFTEST_FAULT)return t%200<100;
 if(state_==WAIT_MASTER)return t%2000<70;
 uint8_t count=state_==SLAVE_HW_FAULT?3:(state_==SLAVE_FAILSAFE?2:1);
 for(uint8_t i=0;i<count;i++)if(p>=uint32_t(i)*170&&p<uint32_t(i)*170+70)return false;
 return true;
}
void Controller::status(uint8_t out[STATUS_SIZE])const{
 for(uint8_t i=0;i<STATUS_SIZE;i++)out[i]=0;
 out[0]=0x5A;out[1]=0xA5;out[2]=1;out[3]=node_;out[4]=state_;
 out[5]=(slave_?1:0)|(timedOut_?2:0)|(latchedHw_?4:0); // bit3 ADC available is deliberately zero.
 out[6]=faults_;out[7]=faults_>>8;out[8]=lastSeq_;out[9]=phase_;
 out[10]=motors_[0].applied;out[11]=motors_[1].applied;
 out[12]=servos_[0];out[13]=servos_[0]>>8;out[14]=servos_[1];out[15]=servos_[1]>>8;
 out[16]=out[17]=out[18]=out[19]=0xFF; // no ADC wired on production board
 out[20]=latchedHw_;out[21]=latchedHw_>>8;out[22]=1; // firmware revision
 out[23]=crc8(out,23);
}
}
