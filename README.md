# Action 1.1 双 CH32V003 统一固件

适用于用户于 2026-09-20 确认已锁定投板的 Action 1.1（两颗 CH32V003F4U6）。已从当前嘉立创EDA工程读取原理图及绑定 PCB 网表，相关 MCU、AT8236、舵机缓冲、状态灯连接一致。**已完成软件测试及 A/B 编译；尚未烧录、未做实物波形与运动验证。**

## 打开和编译

Arduino 打开 `firmware/ActionNode/ActionNode.ino`。当前 Mac 已安装专用板型；保存草稿后重启 IDE：

1. 工具 → 开发板 → CH32 MCU EVT Boards → **Action 1.1 CH32V003 (internal 48MHz)**。
2. 工具 → Action Node → **CH32_A / M1-M2 / Servo1-2 / 0x31** 或 **CH32_B / M3-M4 / Servo3-4 / 0x32**。
3. Upload method 选择 WCH-SWD，通过各自的 SWIO/NRST/3V3/GND 下载焊盘连接 WCH-LinkE。烧录一个节点时应确认连接的是对应那颗 MCU。
4. Arduino 内的 `CH32V003F4 EVT` 是所用核心的资源配置；本工程实际 GPIO 来自 **F4U6 QFN20** 网表，未使用评估板 LED 引脚。

A/B 共用全部源文件。仅编译宏 `ACTION_NODE_ID=1/2` 区分身份、地址及通道名称；实际锁定 PCB 上两颗芯片的**本地 GPIO 映射相同**，不人为制造引脚差异。

命令行（在本目录运行）：

```sh
python3 tools/test.py
python3 -m unittest discover -s tests -p 'test_*.py'
python3 tools/build.py
```

`tools/build.py` 使用 WCH 1.0.4 和已安装的 ARM64 GCC 12，分别生成 `output/node_A/`、`output/node_B/` 的 ELF/BIN/HEX。无需先安装专用板型，它会显式传入节点与内部时钟编译参数。没有执行上传。

若重装/升级 WCH 开发板包，专用板型与上一任务安装的工具链本地配置可能需重新接入。本工程板型注册脚本为 `python3 tools/install_arduino_board.py`（绑定 WCH 1.0.4）；它只维护 `boards.local.txt` 中的 Action 区段，备份原有文件，不修改厂商 `boards.txt` 或其他板型。

## 默认行为

- `BOOT_SAFE`：电机 IN1/IN2 全低，舵机目标 1500 µs；A 单闪、B 双闪，启动识别窗口 700 ms，期间 I2C 已监听。
- `SELFTEST`：两路舵机依次 1500→1300→1500→1700→1500 µs，每步 300 ms；两路电机依次 +25% 500 ms→0 300 ms→−25% 500 ms→0 300 ms。
- 从启动时刻起 **10 秒**硬截止；动作顺利时约 6.9 秒结束，剩余时间保持安全中位/电机关闭，10 秒进入 `WAIT_MASTER`。
- 合法 `HELLO` 帧在 STOP 或 repeated START 边界完成校验，I2C ISR 立即禁止电机 PWM 并取消自检目标；主循环锁存 SLAVE。舵机在后续 PWM 周期切回 1500 µs（不是瞬间机械归位）。
- SLAVE 下 **500 ms**没有新的合法控制帧则电机停止、舵机中位，进入 `SLAVE_FAILSAFE`。建议主控每 100 ms 分别给两节点发一次心跳。
- 通信恢复后的第一帧只恢复连接、安全输出；必须再发一条新的 `SET_OUTPUTS` 才恢复运动。`HELLO` 在任何时刻都先停机并重建序号基准。
- SLAVE 锁存后不再进入自检。即使发生软件/复位引脚复位，非上电复位也直接进入 `SLAVE_FAILSAFE`，必须握手；实际断电上电才重新自检。
- 所有电机命令限幅为 **±25%**（越界整帧拒绝），所有舵机命令仅允许 **1300–1700 µs**。不同方向之间至少 **100 ms**零输出，STOP、超时、握手均保留方向死区历史。

“自检”当前是有时间和占空比限制的动作序列，**不是闭环通过判定**。该板没有电机编码器、舵机反馈，也没有接入 CH32 的电流 ADC，因此不能由软件证明电机已转动、转向正确、舵机已到位或电流正常。

## 状态与扩展

I2C 协议见 [docs/protocol.md](docs/protocol.md)，状态灯和逐步台架验收见 [docs/bench-test.md](docs/bench-test.md)。引脚及来源见 [docs/hardware.md](docs/hardware.md)。

`faultFlags` 是本次上电期间的历史位图，可查询、可显式清除。硬件故障另行锁存，输入仍异常时不能远程清除；优先级高于通信恢复。硬件故障入口 `actionHardwareFaults()` 与非阻塞 ADC 入口 `actionReadCurrent()` 是 weak 扩展点，默认无电流测量/无软件过流判定。没有捏造 ADC 引脚或未经校准的电流阈值。

定时器：TIM1 20 kHz 四通道驱动两颗 AT8236；TIM2 1 MHz 计数、50 Hz 帧、比较中断生成 PC6/PC7 舵机 PWM。TIM2 每 1 ms 还检查主循环进展；连续 50 ms 无进展会关闭电机并锁存 `FAULT_SCHEDULER`。该保护依赖 CPU 中断仍可运行，不替代独立硬件断电或看门狗。定时中断内没有阻塞等待。

生产 MCU 时钟使用 HSI×2=48 MHz；专用板型在编译核心时启用 `SYSCLK_FREQ_48MHZ_HSI`，运行时再核对频率与源。PA1 作为电机输入输出 GPIO 使用，不能切换为外部晶振板型。

## 验证记录

见 [docs/verification.md](docs/verification.md)。主机测试覆盖状态机、帧解析、寄存器模型下的中断与输出行为；ASan/UBSan 检查通过。寄存器模型不仿真模拟电气、实际中断延迟或 WCH 硅片全部状态，必须完成台架测试后才能声明整机功能通过。
