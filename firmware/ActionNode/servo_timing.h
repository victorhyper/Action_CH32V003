#pragma once
#include <stdint.h>
namespace action {
// TIM2 1MHz, 20ms frame. Keep all falling-edge compare writes in a wide
// quiet window; arm the one-shot rising DMA once for the next frame.
constexpr uint16_t SERVO_FRAME_US=20000, SERVO_QUIET_START=3000, SERVO_QUIET_END=19000, COMPARE_MARGIN_US=100;
inline bool servoQuiet(uint16_t cnt){return cnt>=SERVO_QUIET_START&&cnt<=SERVO_QUIET_END;}
inline uint16_t nextSafetyCompare(uint16_t cnt){
 uint16_t next=uint16_t((cnt/1000u)*1000u+500u);
 if(next<=cnt+COMPARE_MARGIN_US)next+=1000;
 return next>=SERVO_FRAME_US?next-SERVO_FRAME_US:next;
}
inline uint16_t elapsedTimer(uint16_t now,uint16_t before){
 return now>=before?now-before:uint16_t(now+SERVO_FRAME_US-before);
}
}
