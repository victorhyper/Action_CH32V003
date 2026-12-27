# Action 1.1 双 CH32V003F4U6 固件 · Rev10

适用于锁定的 Action 1.1 PCB（U1/A、U2/B）。保持现有引脚、I²C V1 16字节写/24字节读、地址 0x31/0x32 和 Main 兼容；**无飞线、无自动运动、无固件上传操作**。Rev10 修复安全停止、独立看门狗、独立运动租约、I²C 并发边界和舵机 DMA 锁存。历史 Rev2/Rev6/Rev7/Rev9 设计及测试记录不代表当前行为。

## 构建
固定 Arduino WCH ch32v 1.0.4，板号 CH32V003F4 EVT、内部48MHz，A/B 明确选择不同 NODE_ID。
```sh
python3 tools/test.py
python3 -m unittest discover -s tests -p 'test_*.py'
python3 tools/build.py
```
若需 LLVM 行/分支覆盖率，安装 clang++、llvm-profdata、llvm-cov 后运行 `python3 tools/test.py --coverage`；Linux 或 Windows 也可用 g++，可选 SANITIZERS=undefined，明示实际使用的工具。构建工具验证 WCH 版本与目标，输出 output/node_A、output/node_B 的独立 HEX/BIN/ELF 和 profile.json（地址、SHA256）。不要将 A/B 烧录混淆。

Arduino IDE 可执行 `python3 tools/install_arduino_board.py` 添加本机 Action 1.1 专用板型（设置 ARDUINO_DATA_DIR 可覆盖平台默认路径；不改厂商 boards.txt）。选择 CH32_A/M1-M2/Servo1-2 或 CH32_B/M3-M4/Servo3-4。固件构建默认不烧录。详见 [板型](docs/arduino-board-profile.txt)。

## 安全和运动
- 冷启动前700ms灭灯，其后 SELFTEST 仅验证启动/通信/LED，**没有电机或舵机自检动作**，10秒后等待 Main；暖复位/独立看门狗复位进入故障安全状态，必须新 HELLO。任何未就绪、STOP、失联、硬件故障时保持电机零输出、舵机0µs。
- 合法节点和 CRC 的 STOP 与 HELLO 抢占命令槽并立即关 PWM/取消待发送舵机脉冲。陈旧 STOP 仍能停止，但不更新序号、不续通信租约、不建立控制；主控验证状态后重新 HELLO。GET_STATUS 不占运动槽。
- 通信租约500ms、独立电机 SET_OUTPUTS 租约500ms、独立舵机100ms。HEARTBEAT 维持通信但不能续旧运动。正常前台和独立定时器安全 ISR 都撤销过期动作；定时比较迟到不补发历史动作。额外 IWDG 用 LSI、32分频、reload399，标称100ms（数据手册100–150kHz约85–128ms，实际待测）。只在前台完成输出和状态提交后喂狗，不在 ISR 喂狗。
- 电机命令 -100~100%（100%等于满占空比，默认静止为0，不会自动运行）；反向前至少100ms零输出。Main 的正常遥控默认100%，实际驱动仍取决于用户明确方向和保护。当前 Main 的 M1/M3 遥控映射不改变。
- 舵机 PC6/PC7 经 TIM2 1MHz、20ms帧、硬件 DMA 边沿，1000–2000µs，0µs为停止发脉冲。每帧在3–19ms安静窗中预先锁存下一帧脉宽和上升掩码；单次 DMA 装载后不可修改，下降边沿由独立 DMA 清零。错过安全窗口不补发畸形脉冲，未消费上升请求进入安全故障。明确释放可取消当前脉冲/下一次上升。禁止改成 delayMicroseconds 或软件轮询 PWM。
- 实际物理脉宽、周期、抖动和 IWDG 时间必须上板测量。0µs 不等于舵机电源断电或无扭矩。AT8236 ISEN 未连 MCU ADC，硬件 VREF 限流及驱动器保护不等于软件可读取电流。Main 未配置相应电流保护时，保持舵机运动禁用。

## 协议、硬件、验收
- [I²C V1 Rev10](docs/protocol.md)
- [锁定 PCB 映射及电流限制](docs/hardware.md)
- [空载台架验收](docs/bench-test.md)
- [Rev10 软件验证](docs/verification.md)
- [SDI 日志](docs/sdi-log.md)

两节点输出和制动行为必须在无负载台架上验证后才能连接真实执行机构。既有硬件不支持闭环电机编码、舵机位置/堵转检测或单独硬件舵机电源切断。
