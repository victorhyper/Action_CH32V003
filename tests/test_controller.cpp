#include "controller.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>
using namespace action;
static Frame command(uint8_t node, Command cmd, uint8_t seq=1) {
 Frame f={}; f.bytes[0]=0xA5;f.bytes[1]=0x5A;f.bytes[2]=1;f.bytes[3]=node;
 f.bytes[4]=cmd;f.bytes[5]=seq;seal(f);return f;
}
static Frame motion(uint8_t node,int8_t a,int8_t b,uint16_t s0,uint16_t s1,uint8_t seq) {
 Frame f=command(node,SET_OUTPUTS,seq);f.bytes[6]=a;f.bytes[7]=b;
 f.bytes[8]=s0;f.bytes[9]=s0>>8;f.bytes[10]=s1;f.bytes[11]=s1>>8;seal(f);return f;
}
static void safe(const Controller& c) { assert(c.motor(0)==0&&c.motor(1)==0);assert(!c.servo(0)&&!c.servo(1)); }
static void activeLedStaysOn(uint8_t node,uint32_t boot) {
 Controller c(node);c.begin(boot);
 uint8_t seq=1;
 assert(c.receive(command(node,HELLO,seq),boot+10u));
 for(uint32_t elapsed=0;elapsed<=3000;elapsed++) {
  const uint32_t now=boot+10u+elapsed;
  if(elapsed&&elapsed%100u==0)assert(c.receive(command(node,HEARTBEAT,++seq),now));
  c.tick(now);
  assert(c.state()==SLAVE_ACTIVE);
  assert(c.led(now));
  safe(c);
 }
 c.tick(boot+3510u);assert(c.state()==SLAVE_FAILSAFE);safe(c);
 for(uint32_t elapsed=0;elapsed<2000;elapsed++) {
  const uint32_t now=boot+3510u+elapsed;
  assert(c.led(now)==(uint32_t(now-boot)%200u<100u));
 }
 c.setHardwareFault(FAULT_OVERCURRENT,boot+5510u);
 assert(c.state()==SLAVE_HW_FAULT);safe(c);
 for(uint32_t elapsed=0;elapsed<1000;elapsed++) {
  const uint32_t now=boot+5510u+elapsed;
  assert(c.led(now)==(uint32_t(now-boot)%200u<100u));
 }
}
static void bootAndAutonomousLedPatterns(uint8_t node,uint32_t boot) {
 Controller c(node);c.begin(boot);
 for(uint32_t elapsed=0;elapsed<700;elapsed++)assert(!c.led(boot+elapsed));
 c.tick(boot+700u);assert(c.state()==SELFTEST);
 for(uint32_t elapsed=700;elapsed<2700;elapsed++) {
  const uint32_t p=elapsed%1300u;
  assert(c.led(boot+elapsed)==(p<100u||(p>=200u&&p<300u)));
 }
 c.setHardwareFault(FAULT_OVERCURRENT,boot+2700u);assert(c.state()==SELFTEST_FAULT);
 for(uint32_t elapsed=2700;elapsed<4700;elapsed++)assert(c.led(boot+elapsed)==(elapsed%200u<100u));
 c.tick(boot+10000u);assert(c.state()==SELFTEST_FAULT);safe(c);
 for(uint32_t elapsed=10000;elapsed<12000;elapsed++)assert(c.led(boot+elapsed)==(elapsed%200u<100u));
 Controller waiting(node);waiting.begin(boot);waiting.tick(boot+10000u);
 assert(waiting.state()==WAIT_MASTER);safe(waiting);
 for(uint32_t elapsed=10000;elapsed<13000;elapsed++) {
  const uint32_t p=elapsed%1300u;
  assert(waiting.led(boot+elapsed)==(p<100u||(p>=200u&&p<300u)));
 }
}
int controllerTests() {
 for(uint8_t node=1;node<=2;node++) {
  activeLedStaysOn(node,0u);
  activeLedStaysOn(node,0xFFFFFF00u);
  bootAndAutonomousLedPatterns(node,0u);
  bootAndAutonomousLedPatterns(node,0xFFFFFF00u);
 }
 assert(validFrame(motion(1,0,0,1000,2000,1),1));
 assert(crc8((const uint8_t*)"123456789",9)==0xF4);
 for(uint8_t node=1;node<=2;node++) {
  Controller c(node);c.begin(0);safe(c);assert(c.state()==BOOT_SAFE);assert(!c.led(0));assert(!c.led(150));assert(!c.led(250));
  c.tick(700);assert(c.state()==SELFTEST);
  for(uint32_t t=701;t<10000;t+=25){c.tick(t);safe(c);}
  assert(validFrame(motion(node,0,0,0,0,1),node));
  c.tick(10000);assert(c.state()==WAIT_MASTER);safe(c);
  assert(!c.receive(command(3-node,HELLO),10001));assert(c.state()==WAIT_MASTER);
  Frame bad=command(node,HELLO);bad.bytes[15]^=1;assert(!c.receive(bad,10001));
  assert(!c.receive(command(node,HEARTBEAT),10001));
  assert(c.receive(command(node,GET_STATUS),10001));assert(c.state()==WAIT_MASTER);
  assert(c.receive(command(node,HELLO),10002));assert(c.state()==SLAVE_ACTIVE);safe(c);
  Frame full=motion(node,100,-100,1500,1500,2);assert(validFrame(full,node));assert(c.receive(full,10002));c.tick(10002);assert(c.motor(0)==100&&c.motor(1)==-100);
  uint8_t revStatus[STATUS_SIZE];c.status(revStatus);assert(revStatus[22]==FIRMWARE_REVISION);
  assert(c.receive(motion(node,25,-25,1300,1700,3),10003));c.tick(10003);assert(c.motor(0)==25&&c.motor(1)==-25);
  assert(c.receive(motion(node,-25,25,1500,1500,4),10004));c.tick(10004);assert(!c.motor(0)&&!c.motor(1));
  c.tick(10103);assert(!c.motor(0)&&!c.motor(1));c.tick(10104);assert(c.motor(0)==-25&&c.motor(1)==25);
  assert(!c.receive(motion(node,-101,0,1500,1500,5),10105));
  assert(!c.receive(motion(node,0,0,999,1500,5),10105));
  assert(!c.receive(motion(node,0,0,1500,2001,5),10105));
  assert(!c.receive(command(node,HEARTBEAT,3),10499)); // duplicate does not refresh
  c.tick(10504);assert(c.state()==SLAVE_FAILSAFE);safe(c);
  assert(c.receive(motion(node,25,25,1700,1700,5),10505));assert(c.state()==SLAVE_ACTIVE);safe(c); // recover, do not replay motion
  assert(c.receive(motion(node,25,25,1700,1700,6),10506));c.tick(10506);assert(c.motor(0)==0); // reversal dead time retained
  c.tick(10604);assert(c.motor(0)==25);
  c.setHardwareFault(FAULT_OVERCURRENT,10605);assert(c.state()==SLAVE_HW_FAULT);safe(c);
  c.clearHardwareInput();assert(c.receive(command(node,HEARTBEAT,7),10606));assert(c.state()==SLAVE_HW_FAULT);
  assert(c.receive(command(node,CLEAR_FAULTS,8),10607));assert(c.state()==SLAVE_ACTIVE);safe(c);
  c.tick(20000);assert(c.state()==SLAVE_FAILSAFE);safe(c);
  uint8_t status[STATUS_SIZE];c.status(status);assert(status[3]==node&&crc8(status,STATUS_SIZE-1)==status[STATUS_SIZE-1]);
 }
 for(uint32_t t: {0u,700u,1000u,3700u,4500u,6100u,9999u}) {
  Controller c(1);c.begin(0);for(uint32_t n=0;n<=t;n++)c.tick(n);
  assert(c.receive(command(1,HELLO),t));safe(c);c.tick(30000);assert(c.state()==SLAVE_FAILSAFE);safe(c);
 }
 Controller late(1);late.begin(0);late.tick(9000);late.tick(10000);assert(late.state()==WAIT_MASTER);safe(late);
 Controller rollover(2);rollover.begin(0xFFFFFF00u);rollover.tick(0xFFFFFF00u+10000u);assert(rollover.state()==WAIT_MASTER);
 assert(rollover.receive(command(2,HELLO,254),0xFFFFFFF0u));assert(rollover.receive(command(2,HEARTBEAT,255),0x20u));assert(rollover.receive(command(2,HEARTBEAT,0),0x30u));rollover.tick(0x224u);assert(rollover.state()==SLAVE_FAILSAFE);
 Controller fault(1);fault.begin(0);fault.tick(700);fault.setHardwareFault(FAULT_OVERCURRENT,800);assert(fault.state()==SELFTEST_FAULT);safe(fault);assert(fault.led(800));assert(!fault.led(900));fault.tick(10000);assert(fault.state()==SELFTEST_FAULT);
 Controller warm(1);warm.begin(0,true);assert(warm.state()==SLAVE_FAILSAFE);safe(warm);assert(warm.receive(command(1,HELLO),1));assert(warm.state()==SLAVE_ACTIVE);
 Controller more(1);more.begin(0);assert(more.receive(command(1,HELLO,1),10));
 assert(more.receive(motion(1,20,20,1300,1700,2),11));more.tick(11);assert(more.motor(0)==20);
 assert(more.receive(command(1,STOP,3),12));safe(more);
 assert(!more.receive(command(1,HEARTBEAT,200),13));
 more.setHardwareFault(FAULT_OVERCURRENT,14);assert(more.receive(command(1,CLEAR_FAULTS,4),15));assert(more.state()==SLAVE_HW_FAULT);
 uint16_t raw[2]={123,456};more.setCurrentReadings(true,raw);uint8_t telemetry[STATUS_SIZE];more.status(telemetry);assert(telemetry[5]&8);assert(telemetry[16]==123&&telemetry[18]==200&&telemetry[19]==1);
 for(int mode=0;mode<5;mode++) {Frame invalid=command(1,HELLO);if(mode==0)invalid.bytes[4]=0;if(mode==1)invalid.bytes[4]=7;if(mode==2)invalid.bytes[6]=1;if(mode==3)invalid.bytes[14]=1;if(mode==4)invalid.bytes[2]=2;seal(invalid);assert(!validFrame(invalid,1));}
 Frame reserved=motion(1,0,0,1500,1500,8);reserved.bytes[12]=1;seal(reserved);assert(!validFrame(reserved,1));
 assert(more.led(0));assert(!more.led(100));assert(!more.led(180));assert(!more.led(350));assert(more.led(450));
 Controller waiting(1);waiting.begin(0);waiting.tick(10000);assert(waiting.led(10400));assert(!waiting.led(10500));assert(waiting.led(10600));assert(!waiting.led(10700));
 Controller st(1);st.begin(0);st.tick(700);assert(st.led(1300)&&st.led(1550)&&!st.led(1600));
 // STOP always revokes motion but stale STOP does not rewind sequence/feed link.
 Controller stop(1);stop.begin(0);
 assert(stop.receive(command(1,STOP,200),1));assert(!stop.latched());safe(stop);
 assert(stop.receive(command(1,HELLO,10),2));
 assert(stop.receive(motion(1,100,-100,1700,1500,11),3));stop.tick(3);
 assert(stop.receive(command(1,STOP,10),4));safe(stop);
 uint8_t stbuf[24];stop.status(stbuf);assert(stbuf[8]==11);
 stop.tick(503);assert(stop.state()==SLAVE_FAILSAFE);
 // Heartbeat keeps link alive, not stale motor or servo outputs.
 Controller lease(1);lease.begin(0);assert(lease.receive(command(1,HELLO,1),1));
 assert(lease.receive(motion(1,100,-100,1000,2000,2),2));lease.tick(2);
 assert(lease.expire(101)==EXPIRE_NONE&&lease.servo(0)==1000);
 assert(lease.expire(102)==EXPIRE_SERVO&&!lease.servo(0)&&lease.motor(0)==100);
 for(unsigned t=103,seq=3;t<502;t+=100,seq++)assert(lease.receive(command(1,HEARTBEAT,uint8_t(seq)),t));
 assert(lease.expire(501)==EXPIRE_NONE);
 assert(lease.expire(502)==EXPIRE_MOTOR);assert(lease.state()==SLAVE_ACTIVE);safe(lease);
 assert(lease.faults()&FAULT_MOTOR_LEASE);
 assert(lease.receive(motion(1,-100,100,0,0,7),503));lease.tick(503);assert(!lease.motor(0));
 lease.tick(602);assert(lease.motor(0)==-100);
 puts("controller tests passed");return 0;
}
