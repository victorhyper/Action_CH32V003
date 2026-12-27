#include "diagnostics.h"
namespace action {
namespace {
struct Line {
 char text[112];uint8_t n=0;
 void add(char c){if(n<sizeof(text))text[n++]=c;}
 void str(const char* s){while(*s)add(*s++);}
 void number(uint32_t v){char digits[10];uint8_t count=0;do{digits[count++]=char('0'+v%10);v/=10;}while(v);while(count)add(digits[--count]);}
 void sign(int8_t v){if(v<0){add('-');number(uint8_t(-int16_t(v)));}else number(uint8_t(v));}
 void hex(uint16_t v){const char* digits="0123456789ABCDEF";for(int i=12;i>=0;i-=4)add(digits[(v>>i)&15]);}
};
const char* const states[]={"BOOT_SAFE","SELFTEST","SELFTEST_FAULT","WAIT_MASTER","SLAVE_ACTIVE","SLAVE_FAILSAFE","SLAVE_HW_FAULT"};
}
void Diagnostics::begin(volatile uint32_t& data0){data0=0;head_=tail_=0;lastState_=lastPhase_=255;lastFault_=0xFFFF;lastReport_=0;dropped_=0;}
void Diagnostics::observe(uint32_t now,const uint8_t s[24]){
 const uint16_t faults=s[6]|uint16_t(s[7])<<8;
 if(s[4]==lastState_&&s[9]==lastPhase_&&faults==lastFault_&&uint32_t(now-lastReport_)<1000)return;
 lastReport_=now;lastState_=s[4];lastPhase_=s[9];lastFault_=faults;
 Line line;line.str("node=");line.add(s[3]==1?'A':'B');line.str(" fw=");line.number(s[22]);line.str(" ms=");line.number(now);
 line.str(" state=");line.str(s[4]<7?states[s[4]]:"UNKNOWN");line.str(" step=");line.number(s[9]);line.str(" fault=");line.hex(faults);
 line.str(" motor=");line.sign(static_cast<int8_t>(s[10]));line.add(',');line.sign(static_cast<int8_t>(s[11]));
 line.str(" servo=");line.number(s[12]|uint16_t(s[13])<<8);line.add(',');line.number(s[14]|uint16_t(s[15])<<8);
 line.str(" drop=");line.number(dropped_);line.add('\n');
 const uint8_t free=uint8_t((tail_-head_-1)&127);
 if(line.n>free){if(dropped_!=0xFFFF)dropped_++;return;} // whole-record drop; never wait for a reader
 for(uint8_t i=0;i<line.n;i++){queue_[head_]=uint8_t(line.text[i]);head_=(head_+1)&127;}
}
void Diagnostics::poll(volatile uint32_t& data0,volatile uint32_t& data1){
 if(data0!=0||head_==tail_)return;
 uint32_t low=0,high=0;uint8_t n=0;
 while(n<7&&tail_!=head_){uint8_t c=queue_[tail_];tail_=(tail_+1)&127;
  if(n<3)low|=uint32_t(c)<<(8*(n+1));else high|=uint32_t(c)<<(8*(n-3));n++;
 }
 // WCH SDI mailbox protocol: DATA1 first, DATA0 length publishes the packet.
 data1=high;data0=low|n;
}
}
