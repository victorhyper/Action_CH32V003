#include <Arduino.h>
#line 1 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/ActionNode.ino"
// Shared production firmware. Select Tools > Board > Action 1.1 CH32V003,
// then Node A or Node B. Do not include Wire: vendor slave handlers are empty.
#include "hardware.h"
#line 4 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/ActionNode.ino"
void setup();
#line 5 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/ActionNode.ino"
void loop();
#line 4 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/ActionNode.ino"
void setup(){actionSetup();}
void loop(){actionLoop();}

