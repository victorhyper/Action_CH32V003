#pragma once
#include <stdint.h>
#include <stddef.h>
namespace action {
constexpr uint8_t FRAME_SIZE=16, STATUS_SIZE=24;
constexpr uint16_t SAFE_SERVO_US=1500, MIN_SERVO_US=1300, MAX_SERVO_US=1700;
constexpr uint32_t SELFTEST_LIMIT_MS=10000, COMM_TIMEOUT_MS=500, REVERSE_DEAD_MS=100;
constexpr int8_t MAX_MOTOR_PERCENT=25;
enum State:uint8_t { BOOT_SAFE,SELFTEST,SELFTEST_FAULT,WAIT_MASTER,SLAVE_ACTIVE,SLAVE_FAILSAFE,SLAVE_HW_FAULT };
enum Command:uint8_t { HELLO=1,HEARTBEAT=2,SET_OUTPUTS=3,STOP=4,GET_STATUS=5,CLEAR_FAULTS=6 };
enum Fault:uint16_t { FAULT_BAD_FRAME=1,FAULT_TIMEOUT=2,FAULT_OVERCURRENT=4,FAULT_I2C=8,FAULT_RX_OVERFLOW=16,FAULT_SCHEDULER=32,FAULT_CLOCK=64 };
struct Frame {uint8_t bytes[FRAME_SIZE];};
uint8_t crc8(const uint8_t* data,size_t n);
void seal(Frame& f);
bool validFrame(const Frame& f,uint8_t node);
class Controller {
 public:
  explicit Controller(uint8_t id):node_(id){}
  void begin(uint32_t now,bool warmReset=false);
  void tick(uint32_t now);
  bool receive(const Frame& f,uint32_t now);
  void setHardwareFault(uint16_t bits,uint32_t now);
  void clearHardwareInput(){activeHw_=0;}
  void recordFault(uint16_t bits){faults_|=bits;}
  void setCurrentReadings(bool available,const uint16_t raw[2]){adcAvailable_=available;currents_[0]=available?raw[0]:0xFFFF;currents_[1]=available?raw[1]:0xFFFF;}
  State state()const{return state_;}
  int8_t motor(uint8_t n)const{return motors_[n].applied;}
  uint16_t servo(uint8_t n)const{return servos_[n];}
  uint16_t faults()const{return faults_;}
  bool latched()const{return slave_;}
  bool led(uint32_t now)const;
  void status(uint8_t out[STATUS_SIZE])const;
 private:
  struct Motor {int8_t applied=0,target=0,lastDirection=0;uint32_t zeroSince=0;} motors_[2];
  uint8_t node_,phase_=0,lastSeq_=0;
  uint16_t currents_[2]={0xFFFF,0xFFFF};
  bool adcAvailable_=false;
  uint16_t servos_[2]={1500,1500},faults_=0,activeHw_=0,latchedHw_=0;
  uint32_t bootAt_=0,phaseAt_=0,lastRx_=0;
  State state_=BOOT_SAFE;
  bool slave_=false,timedOut_=false,haveSeq_=false;
  void neutral(uint32_t now);
  void motorTick(uint32_t now);
  void selftestStep();
  void refreshState();
};
}
