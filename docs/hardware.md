# 锁定硬件映射

来源：2026-09-20 嘉立创EDA当前 `action board 1.1` 工程，只读导出。用户明确确认该工程已锁定投板，后续不修改。

- 工程 UUID：`ab54334efcb74923b472cbbdfbf4984a`
- Board：`Board1_4`
- 原理图：`ACTION BOARD 1.1` / `6f65a828ea24ddda`
- MCU 页：`8962f0146b71bad5`
- 绑定生产 PCB：`PCB1_2` / `d11f0d71da93e66d`
- 原始证据：[schematic-20260920.json](hardware/schematic-20260920.json)、[pcb-20260920.json](hardware/pcb-20260920.json)。JSON 保留来源文档和完整网表文本。

| MCU GPIO | QFN 脚 | CH32_A / U1 | CH32_B / U2 | 固件实现 |
|---|---:|---|---|---|
| PD2 | 16 | M1_IN1 | M3_IN1 | TIM1_CH1，正向 PWM |
| PA1 | 2 | M1_IN2 | M3_IN2 | TIM1_CH2，反向 PWM |
| PC3 | 10 | M2_IN1 | M4_IN1 | TIM1_CH3，正向 PWM |
| PC4 | 11 | M2_IN2 | M4_IN2 | TIM1_CH4，反向 PWM |
| PC6 | 13 | SERVO_PWM1 | SERVO_PWM3 | TIM2 DMA GPIO 边沿 |
| PC7 | 14 | SERVO_PWM2 | SERVO_PWM4 | TIM2 DMA GPIO 边沿 |
| PC0 | 7 | CH32A_STATUS_LED | CH32B_STATUS_LED | **低有效** |
| PC1 | 8 | I2C_SDA | I2C_SDA | I2C1，开漏 |
| PC2 | 9 | I2C_SCL | I2C_SCL | I2C1，开漏 |
| PD1 | 15 | SWIO_A | SWIO_B | 保留下载 |
| PD7 | 1 | NRST_A | NRST_B | 保留复位 |

U1/U2、U3–U6 AT8236、U7 SN74AHCT125、两个状态 LED 的逐 Pin 网络在原理图和绑定 PCB 中一致。LED 为 3V3→1kΩ→LED 阳极，阴极连接 PC0。

AT8236：IN1=PWM/IN2=0 和 IN1=0/IN2=PWM 分别定义为逻辑正转/反转；IN1=IN2=0 为停止滑行。不使用双高制动。实际机械方向由电机引线决定，台架核对后可在主控层反号。

U7 的四路 OE_N（1、4、10、13脚）全部接 GND，缓冲始终使能；固件没有可控的 OE 或舵机电源开关引脚，不会虚构这些控制。Rev10 安全/WAIT/FAILSAFE 均输出0µs，不再持续中位脉冲。停止发脉冲不代表电源切断，不能保证舵机立刻卸力。PC6/PC7 原网表不变，无需飞线；R5–R8 100kΩ下拉。

M1–M4_ISEN 只连接对应 AT8236 的 7 脚和 RS1–RS4 的 1 脚，**不连接任何 MCU GPIO**。ADC 状态默认 `available=false`，原始值 `0xFFFF`。47mΩ 采样电阻存在不等于固件能读取电流；保留外部测量/新板扩展接口，没有软件电流闭环，禁止把 ISEN 或固定 VREF 误报为实时 ADC。

接口按现板工作，不改 PCB、不改原理图、不沿用 Action 1.0 的旧引脚结论。

器件参考：[WCH CH32V003 官方资料](https://github.com/openwch/ch32v003)、[WCH Arduino 核](https://github.com/openwch/arduino_core_ch32)。本机 1.0.4 的 Wire/twi.c I2C 从机 EV/ER ISR 为空，因此本项目独立实现 I2C ISR，禁止混用 Wire。
