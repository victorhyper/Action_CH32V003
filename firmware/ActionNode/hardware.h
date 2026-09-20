#pragma once
#include <stdint.h>
void actionSetup();
void actionLoop();
// Extension point only; production Action 1.1 has no MCU current ADC wiring.
// Must not block. Return active fault bits (e.g. FAULT_OVERCURRENT), 0 otherwise.
uint16_t actionHardwareFaults();

// Return true only when BOTH raw readings are valid; never wait for conversion.
bool actionReadCurrent(uint16_t raw[2]);
