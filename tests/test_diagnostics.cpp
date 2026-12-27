#include "diagnostics.h"
#include "controller.h"
#include <assert.h>
#include <string>
#include <stdio.h>
using namespace action;
int diagnosticsTests(){
 volatile uint32_t data0=0,data1=0;Diagnostics log;Controller c(1);c.begin(0);uint8_t status[24];c.status(status);
 log.begin(data0);log.observe(0,status);std::string result;
 for(int i=0;i<100;i++){
  log.poll(data0,data1);uint8_t n=data0&255;if(!n)break;assert(n<=7);
  uint8_t chars[7]={uint8_t(data0>>8),uint8_t(data0>>16),uint8_t(data0>>24),uint8_t(data1),uint8_t(data1>>8),uint8_t(data1>>16),uint8_t(data1>>24)};
  for(uint8_t j=0;j<n;j++){result+=char(chars[j]);}data0=0;
 }
 assert(result.find("node=A")!=std::string::npos&&result.find("BOOT_SAFE")!=std::string::npos);
 data0=0x123;data1=0x456;
 for(uint32_t t=1000;t<100000;t+=1000){log.observe(t,status);log.poll(data0,data1);assert(data0==0x123&&data1==0x456);}
 assert(log.dropped()>0); // unplugged debugger does not block or overwrite busy registers
 c.tick(10000);c.status(status);log.observe(100001,status);data0=0;
 for(int i=0;i<100;i++){log.poll(data0,data1);data0=0;}
 log.observe(102000,status);log.poll(data0,data1);assert((data0&255)>0);
 puts("nonblocking SDI diagnostics tests passed");return 0;
}
