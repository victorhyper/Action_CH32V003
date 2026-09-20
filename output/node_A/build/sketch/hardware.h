#line 1 "/Users/sky/Desktop/开发板/Action_CH32V003/firmware/ActionNode/hardware.h"
#pragma once
#include <stdint.h>
void actionSetup();
void actionLoop();
// Extension point only; production Action 1.1 has no MCU current ADC wiring.
// Must not block. Return active fault bits (e.g. FAULT_OVERCURRENT), 0 otherwise.
uint16_t actionHardwareFaults();
