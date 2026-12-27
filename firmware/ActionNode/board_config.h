#pragma once
#ifndef ACTION_NODE_ID
#error "Select NODE A or B explicitly, or use tools/build.py"
#endif
#if ACTION_NODE_ID != 1 && ACTION_NODE_ID != 2
#error "ACTION_NODE_ID must be 1 (CH32_A/U1) or 2 (CH32_B/U2)"
#endif
#if !defined(ACTION_HOST_TEST) && !defined(CH32V003F4)
#error "Action requires the CH32V003F4 target"
#endif
#if !defined(ACTION_HSI_CLOCK) || ACTION_HSI_CLOCK != 1
#error "Select Action 1.1 CH32V003 in Arduino, or use tools/build.py (48MHz internal HSI required)"
#endif
// Production netlist 2026-09-20: U1 and U2 have identical LOCAL pad assignments.
// NODE_ID maps local channels 0/1 to M1/M2+Servo1/2 or M3/M4+Servo3/4.
namespace board {
constexpr uint8_t NODE_ID=ACTION_NODE_ID;
constexpr uint8_t I2C_ADDRESS=NODE_ID==1?0x31:0x32;
constexpr uint16_t MOTOR1_IN1=GPIO_Pin_2; // PD2, TIM1_CH1, QFN pin16
constexpr uint16_t MOTOR1_IN2=GPIO_Pin_1; // PA1, TIM1_CH2, QFN pin2
constexpr uint16_t MOTOR2_IN1=GPIO_Pin_3; // PC3, TIM1_CH3, QFN pin10
constexpr uint16_t MOTOR2_IN2=GPIO_Pin_4; // PC4, TIM1_CH4, QFN pin11
constexpr uint16_t SERVO1=GPIO_Pin_6, SERVO2=GPIO_Pin_7; // PC6/7, QFN13/14; TIM2 DMA writes GPIO
constexpr uint16_t LED=GPIO_Pin_0; // PC0/QFN7, active LOW
constexpr uint16_t SDA=GPIO_Pin_1,SCL=GPIO_Pin_2; // PC1/2 QFN8/9, no remap
constexpr bool CURRENT_ADC_CONNECTED=false; // ISEN only connects driver and shunt.
}
