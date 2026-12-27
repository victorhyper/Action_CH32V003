> 历史记录：此文针对 2026-11-02 旧版对比，不作为 Rev10 接线或运行依据。Rev10 使用 PC6/PC7 定时器/DMA，舵机默认 0µs（不发送脉冲），无自动运动，无需飞线。以当前 hardware.md、protocol.md 为准。

# ActionNode A/B：LED修订、运动实现对比与待烧录产物

日期：2026-11-02。对比当前ActionNode修订3与ActionStandalone TEST5实际源码。仅本机代码／寄存器模型／编译验证；未连接或烧录CH32，未运行电机或舵机实物测试。

## 本轮改动

实际固件仅修改`Controller::led()`，不改硬件初始化、定时中断、运动状态机、报文、地址、限幅或超时。修改前控制器快照在`output/led-steady-20261102/controller-before.cpp`；移除LED函数后，前后controller.cpp逐字相同，其余ActionNode固件与全部Standalone源码的SHA256均未改变。

| 状态 | 最终灯型（PC0低电平亮） |
|---|---|
| BOOT_SAFE | 灭灯；700ms安全窗口不变，无A/B身份闪灯 |
| SELFTEST、无故障WAIT_MASTER | 亮100ms → 灭100ms → 亮100ms → 灭1000ms，周期1300ms |
| SLAVE_ACTIVE | 持续常亮 |
| SELFTEST_FAULT、SLAVE_FAILSAFE、SLAVE_HW_FAULT | 亮100ms → 灭100ms，5Hz快速单闪 |
| 已锁存硬件故障 | 同上快闪，优先于其他灯型；自检10秒截止后仍提示，不被等待双闪掩盖 |

闪烁相位相对本次启动时间，状态切换不重置周期。双闪后的完整熄灭段为1000ms，不是整个周期1000ms。状态码和日志仍分别保留故障原因，不能只靠合并后的灯型区分。普通扫描或状态读取不等于通信已建立：只有合法HELLO后，保持有效控制通信且未超时/无锁存硬件故障时才常亮。

## 运动实现对比：不能声称全部一致

| 项目 | Standalone TEST5 | ActionNode待烧录版 | 结论 |
|---|---|---|---|
| MCU GPIO及通道 | PD2/PA1/PC3/PC4电机，PC6/PC7舵机，PC0 LED | 同一引脚映射；A/B只区分节点身份与通道命名 | 一致 |
| 电机基础PWM | 48MHz，TIM1 ARR=2399、预分频0，20kHz，四通道PWM1 | 相同 | 相关初始化代码去注释／空白后完全一致 |
| 电机百分比换算 | duty×24，运行+100%=2400计数 | duty×24；本对比记录的是 rev3 合法范围±25%，rev4 已放宽到±100%，正反向按通道分配 | 换算尺度相同；rev4 能力已对齐，输出策略仍不同 |
| 电机运行 | 上电1秒后两路持续逻辑正转100% | 冷启动依次±25%有限自检，上电10秒硬截止；HELLO后由主控控制 | 不一致，不能自动互换 |
| 停机寄存器 | 清TIM1 MOE、四路CCR归零、servoUs回1500 | 同样操作；SAFE_SERVO_US=1500 | 等效一致；由寄存器模型验证，不代表所有停机动作完全相同 |
| 舵机帧基础 | TIM2计时器仍配置20ms／1µs | 同样基础配置 | 基础时基相同 |
| 舵机实际生成方式 | 主循环PC6/PC7同步拉高，delayMicroseconds后拉低，中断保持开启 | TIM2 Update拉高，CC1/CC2中断分别拉低 | **底层实现不同**，不能说只差动作参数 |
| 舵机动作 | 1500–2500µs，每帧10µs递变，两路同步，持续往返 | 自检1300/1500/1700µs逐路定点；主控允许1000–2000µs，无TEST5持续渐变轨迹 | 不一致；脉宽不直接保证实际角度 |
| TIM2中断 | 仅CC3调度保护，忽略Update/CC1/CC2标志 | CC3保护+Update/CC1/CC2舵机输出 | ISR不一致，属于设计差异 |
| 时钟／调度异常 | 48MHz检查、50ms主循环进展保护 | 同样基本检查，另有HELLO抢占／10秒自检截止等 | 不是逐字完全相同；都不是独立硬件看门狗 |
| 通信 | 不启用I²C，SDA/SCL高阻 | A=0x31，B=0x32；自有从机ISR，不能用空的厂商Wire ISR替代 | 不一致，正是扫描有无应答的原因 |
| 主控安全逻辑 | 无主控协议 | 500ms有效通信超时停机；恢复第一帧不重放旧运动；反向100ms死区 | 仅ActionNode具备，本轮保留 |

TEST5的controller.h还保留旧1500/2000µs日志目标，但实际舵机脉冲由hardware.cpp的servoTestPoll覆盖并在日志中重写为1500–2500µs；本对比以实际输出路径为准。

结论：**本轮没有改变ActionNode已有运动代码，但它原本就不等同于TEST5。** 若后续需要让ActionNode复用TEST5持续独立轨迹，属于额外行为变更，需明确其上电运动、主控接管、角度范围和保护策略；本轮未擅自合并。

## 软件验证

- TDD：常亮回归先在旧实现失败；灯型合并回归先失败；最后“双闪后灭满1秒”回归先失败。对应red日志均保留。
- 最终ActionNode控制器、传输、寄存器模型及非阻塞SDI测试通过，启用ASan/UBSan、Wall/Wextra/Werror。
- A/B全部灯型逐毫秒覆盖，包含millis回绕、正常心跳、500ms失联、硬件故障及10秒截止后的锁存优先。
- 最终controller.cpp覆盖率：行99.03%、分支92.78%；hardware.cpp行99.28%、分支83.33%；其他受检固件文件均满足80%门槛。
- Python协议及上传封装8项回归通过。输出中的“verified / upload completed”是mock测试文本，**不是本轮真实烧录**。
- Standalone TEST5的A/B原有Sanitizer／覆盖率测试通过，源码未修改。
- ESP32 Action master与真实ActionNode控制器源码的主机集成测试通过，启用ASan/UBSan；测试名称中的real指使用真实源码，**不是实板总线测试**。
- 本地最小差异复核完成：LED故障优先、运动与协议不变；不存在新寄存器写入口或新运动命令。

## A/B编译及准备烧录

WCH Arduino核心1.0.4，FQBN `WCH:ch32v:CH32V00x_EVT`，MounRiver 2.4.0内的Apple Silicon GCC 12.2.0，显式内部48MHz HSI及ACTION_NODE_ID=1/2。没有修改本机板型、核心或工具链。

| 产物 | 身份 | CLI程序空间 | 静态RAM |
|---|---|---:|---:|
| output/led-steady-20261102/node_A/ActionNode.ino.hex | U1/节点1/0x31 | 10244B／16384B | 708B／2048B |
| output/led-steady-20261102/node_B/ActionNode.ino.hex | U2/节点2/0x32 | 10244B／16384B | 708B／2048B |

BIN实际文件各10412B，含布局／填充，不能与CLI的程序空间统计混为一谈。剩余1340B是静态RAM以外空间，不是实测栈余量。当时协议状态报文仍修订3；本轮之后修订4放宽电机命令范围到±100%，主控按 fw>=4 才启用。用产物哈希区分版本，不要误烧旧发布包。

| 文件 | SHA256 |
|---|---|
| A BIN | 0614ef691fc40d5af58f3b222faf46d6191fa93a1662332cfb86cda140ae7702 |
| B BIN | f658d6f366596b928a6aabee155d379be239d64f31049ae9e398eef6a7a4d811 |
| A HEX | f327136d8418a8d9433a64ffe451dcc980eb9a4ee36fbb8f729a5116829939f3 |
| B HEX | a4acb81dde133e93fade9ceae563fe8626c3cbb0b29638a1af2bc970e08afc77 |

未来烧录应通过WCH-LinkE确认目标U1/U2及对应SWIO/NRST/GND和受控供电；不能通过ESP32串口直接烧CH32。HEX带地址；若使用BIN，原工程加载地址0x08000000。不要并接下载器与板上的电源输出。先处理电机／舵机可能上电自检的机械风险；下载后暖复位进入FAILSAFE快闪不代表坏板，不建议为观察灯型而反复断电自检。

**本轮未执行：真实A/B烧录、扫描应答、实际LED/PWM波形、电机／舵机动作、时钟精度和温升验证。**

日志与快照：`output/led-steady-20261102/`，包括final-regression.log、python-tests-final.log、standalone-regression.log、master-integration.log、motion-source-audit.json、controller-led-only.diff及A/B编译日志。
