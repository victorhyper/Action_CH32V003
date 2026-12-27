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
  return m0>=-MAX_MOTOR_PERCENT&&m0<=MAX_MOTOR_PERCENT&&m1>=-MAX_MOTOR_PERCENT&&m1<=MAX_MOTOR_PERCENT&&(!s0||(s0>=MIN_SERVO_US&&s0<=MAX_SERVO_US))&&(!s1||(s1>=MIN_SERVO_US&&s1<=MAX_SERVO_US))&&!p[12]&&!p[13];
 }
 for(uint8_t i=6;i<14;i++)if(p[i])return false;
 return true;
}
void Controller::begin(uint32_t now,bool warmReset){
 bootAt_=lastRx_=motorAt_=servoAt_=now;lastSeq_=0;faults_=activeHw_=latchedHw_=0;
 slave_=warmReset;timedOut_=warmReset;haveSeq_=false;adcAvailable_=false;currents_[0]=currents_[1]=0xFFFF;
 for(auto& m:motors_){m=Motor{};m.zeroSince=now;}
 neutral(now);state_=warmReset?SLAVE_FAILSAFE:BOOT_SAFE;
}
void Controller::neutralMotors(uint32_t now){
 for(auto& m:motors_){if(m.applied)m.zeroSince=now;m.target=m.applied=0;}
 motorLease_=false;
}
void Controller::neutralServos(){servos_[0]=servos_[1]=SAFE_SERVO_US;servoLease_=false;}
void Controller::neutral(uint32_t now){neutralMotors(now);neutralServos();}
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
uint8_t Controller::expire(uint32_t now){
 if(!slave_)return EXPIRE_NONE;
 if(!timedOut_&&uint32_t(now-lastRx_)>=COMM_TIMEOUT_MS){
  faults_|=FAULT_TIMEOUT;timedOut_=true;neutral(now);refreshState();return EXPIRE_BOTH;
 }
 if(timedOut_||latchedHw_)return EXPIRE_NONE;
 uint8_t expired=EXPIRE_NONE;
 if(motorLease_&&uint32_t(now-motorAt_)>=MOTOR_LEASE_MS){
  faults_|=FAULT_MOTOR_LEASE;neutralMotors(now);expired|=EXPIRE_MOTOR;
 }
 if(servoLease_&&uint32_t(now-servoAt_)>=SERVO_LEASE_MS){neutralServos();expired|=EXPIRE_SERVO;}
 return expired;
}
void Controller::tick(uint32_t now){
 if(slave_){
  expire(now);
  if(!mayDrive())neutral(now);
  refreshState();motorTick(now);return;
 }
 if(latchedHw_){neutral(now);state_=SELFTEST_FAULT;return;}
 if(uint32_t(now-bootAt_)>=SELFTEST_LIMIT_MS){neutral(now);state_=WAIT_MASTER;return;}
 // Cold startup verifies communication and lamps, NEVER exercises actuators.
 if(uint32_t(now-bootAt_)>=700)state_=SELFTEST;
}
bool Controller::receive(const Frame& f,uint32_t now){
 if(!validFrame(f,node_)){faults_|=FAULT_BAD_FRAME;return false;}
 const uint8_t cmd=f.bytes[4],seq=f.bytes[5];
 if(cmd==GET_STATUS)return true;
 tick(now);
 if(cmd==HELLO){slave_=true;timedOut_=false;haveSeq_=true;lastSeq_=seq;lastRx_=now;neutral(now);refreshState();return true;}
 const uint8_t delta=uint8_t(seq-lastSeq_);
 const bool fresh=slave_&&haveSeq_&&delta&&delta<=127;
 // A valid node/CRC STOP is always safe, even with an old sequence or before
 // HELLO. Old STOP revokes motion without rewinding sequence or feeding link.
 if(cmd==STOP){
  neutral(now);
  if(fresh){lastSeq_=seq;lastRx_=now;timedOut_=false;}
  refreshState();return true;
 }
 if(!fresh)return false;
 lastSeq_=seq;lastRx_=now;
 const bool recovering=timedOut_;timedOut_=false;
 if(cmd==CLEAR_FAULTS){if(!activeHw_){latchedHw_=faults_=0;}neutral(now);}
 else if(recovering)neutral(now);
 else if(cmd==SET_OUTPUTS&&!latchedHw_){
  motors_[0].target=static_cast<int8_t>(f.bytes[6]);motors_[1].target=static_cast<int8_t>(f.bytes[7]);
  motorAt_=servoAt_=now;motorLease_=motors_[0].target||motors_[1].target;
  servos_[0]=f.bytes[8]|uint16_t(f.bytes[9])<<8;servos_[1]=f.bytes[10]|uint16_t(f.bytes[11])<<8;
  servoLease_=servos_[0]||servos_[1];
 }
 refreshState();return true;
}
void Controller::setHardwareFault(uint16_t bits,uint32_t now){
 activeHw_|=bits;latchedHw_|=bits;faults_|=bits;neutral(now);
 if(slave_)refreshState();else state_=SELFTEST_FAULT;
}
bool Controller::led(uint32_t now)const{
 uint32_t t=now-bootAt_,p=t%1300;
 if(latchedHw_||state_==SELFTEST_FAULT||state_==SLAVE_FAILSAFE||state_==SLAVE_HW_FAULT)return t%200<100;
 if(state_==BOOT_SAFE)return false;
 if(state_==SELFTEST||state_==WAIT_MASTER)return p<100||(p>=200&&p<300);
 if(state_==SLAVE_ACTIVE)return true;
 return false;
}
void Controller::status(uint8_t out[STATUS_SIZE])const{
 for(uint8_t i=0;i<STATUS_SIZE;i++)out[i]=0;
 out[0]=0x5A;out[1]=0xA5;out[2]=1;out[3]=node_;out[4]=state_;
 out[5]=(slave_?1:0)|(timedOut_?2:0)|(latchedHw_?4:0)|(adcAvailable_?8:0);
 out[6]=faults_;out[7]=faults_>>8;out[8]=lastSeq_;out[9]=0;
 out[10]=motors_[0].applied;out[11]=motors_[1].applied;
 out[12]=servos_[0];out[13]=servos_[0]>>8;out[14]=servos_[1];out[15]=servos_[1]>>8;
 out[16]=currents_[0];out[17]=currents_[0]>>8;out[18]=currents_[1];out[19]=currents_[1]>>8;
 out[20]=latchedHw_;out[21]=latchedHw_>>8;out[22]=FIRMWARE_REVISION;
 out[23]=crc8(out,23);
}
}
