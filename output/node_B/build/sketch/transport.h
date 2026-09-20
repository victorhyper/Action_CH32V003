#line 1 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/transport.h"
#pragma once
#include "controller.h"
namespace action {
// ISR owns the receiver. The foreground must mask interrupts around take/faults.
class Receiver {
 public:
  explicit Receiver(uint8_t node):node_(node){}
  void start(){count_=0;receiving_=true;}
  void byte(uint8_t value){if(!receiving_)return;if(count_<FRAME_SIZE)rx_.bytes[count_]=value;if(count_<=FRAME_SIZE)count_++;}
  void abort(){receiving_=false;count_=0;}
  bool finish(){
   if(!receiving_)return false;
   receiving_=false;
   if(!count_)return false; // address-only scan
   if(count_!=FRAME_SIZE||!validFrame(rx_,node_)){faults_|=FAULT_BAD_FRAME;return false;}
   const bool takeover=rx_.bytes[4]==HELLO;
   if(pending_&&!takeover){faults_|=FAULT_RX_OVERFLOW;return false;}
   slot_=rx_;pending_=true;return takeover;
  }
  bool take(Frame& out){if(!pending_)return false;out=slot_;pending_=false;return true;}
  uint16_t faults(){uint16_t f=faults_;faults_=0;return f;}
 private:
  uint8_t node_,count_=0;
  bool receiving_=false,pending_=false;
  Frame rx_={},slot_={};uint16_t faults_=0;
};
}
