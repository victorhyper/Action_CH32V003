// Shared production firmware. Select Tools > Board > Action 1.1 CH32V003,
// then Node A or Node B. Do not include Wire: vendor slave handlers are empty.
#include "hardware.h"
void setup(){actionSetup();}
void loop(){actionLoop();}
