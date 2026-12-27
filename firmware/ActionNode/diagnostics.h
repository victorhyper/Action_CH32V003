#pragma once
#include <stdint.h>
namespace action {
// Main-loop only, no heap, no printf, one <=7-byte SDI packet per poll.
class Diagnostics {
 public:
  void begin(volatile uint32_t& data0);
  void observe(uint32_t now,const uint8_t status[24]);
  void poll(volatile uint32_t& data0,volatile uint32_t& data1);
  uint16_t dropped()const{return dropped_;}
 private:
  uint8_t queue_[128]={},head_=0,tail_=0,lastState_=255,lastPhase_=255;
  uint16_t lastFault_=0xFFFF,dropped_=0;
  uint32_t lastReport_=0;
};
}
