#include "transport.h"
#include <assert.h>
#include <stdio.h>
using namespace action;
static Frame packet(uint8_t node,Command cmd){Frame f={};f.bytes[0]=0xA5;f.bytes[1]=0x5A;f.bytes[2]=1;f.bytes[3]=node;f.bytes[4]=cmd;seal(f);return f;}
int transportTests(){
 Receiver r(1);Frame out;Frame h=packet(1,HELLO);
 for(unsigned size=0;size<40;size++){
  r.start();for(unsigned i=0;i<size;i++)r.byte(h.bytes[i%16]);
  assert(r.finish()==(size==16));assert(r.take(out)==(size==16));
 }
 r.start();Frame other=packet(2,HELLO);for(auto b:other.bytes)r.byte(b);assert(!r.finish());assert(!r.take(out));
 for(uint8_t i=0;i<16;i++){Frame bad=h;bad.bytes[i]^=1;r.start();for(auto b:bad.bytes)r.byte(b);assert(!r.finish());}
 Frame q=packet(1,GET_STATUS);r.start();for(auto b:q.bytes)r.byte(b);assert(!r.finish());assert(!r.take(out));
 Frame hb=packet(1,HEARTBEAT),stop=packet(1,STOP);
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();
 r.start();for(auto b:h.bytes)r.byte(b);assert(r.finish());assert(r.take(out));assert(out.bytes[4]==HELLO);
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();assert(r.faults()&FAULT_RX_OVERFLOW);assert(r.take(out));assert(!r.take(out));
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();
 r.start();for(auto b:stop.bytes)r.byte(b);assert(r.finish()); // STOP preempts queued motion
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();assert(r.take(out)&&out.bytes[4]==STOP);
 r.start();for(auto b:hb.bytes)r.byte(b);r.finish();r.discard();assert(!r.take(out));
 r.start();r.byte(0xA5);r.abort();assert(!r.finish());
 puts("transport tests passed");return 0;
}
