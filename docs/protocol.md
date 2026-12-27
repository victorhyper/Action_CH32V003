# I2C 协议 v1

A：7-bit 地址 **0x31**，NODE_ID=1；B：**0x32**，NODE_ID=2。初版总线建议 **100 kHz**，SDA/SCL 上拉到 3.3 V。不同节点各自维护序号。

## 写帧（严格 16 字节）

| 字节 | 含义 |
|---:|---|
| 0–1 | magic：A5 5A |
| 2 | 协议版本 01 |
| 3 | NODE_ID：01 或 02，必须匹配目标 |
| 4 | command |
| 5 | sequence：0–255 |
| 6–13 | payload，8 字节 |
| 14 | 保留，必须 00 |
| 15 | CRC-8：对字节 0–14 计算 |

CRC：poly=0x07，init=0x00，refin=false，refout=false，xorout=0x00；`123456789` 校验值 F4。不是密码学认证；用于明确识别有效协议帧。

| command | 名称 | payload | 效果 |
|---:|---|---|---|
| 01 | HELLO | 全零 | 唯一允许首次进入 SLAVE 的命令；立即停机、舵机中位、建立序号基准 |
| 02 | HEARTBEAT | 全零 | 已握手时刷新存活时间 |
| 03 | SET_OUTPUTS | 见下表 | 同时设置节点内两电机/两舵机 |
| 04 | STOP | 全零 | 两电机关闭、两舵机中位；不退出 SLAVE |
| 05 | GET_STATUS | 全零 | 可选查询请求；不握手、不刷新超时、不改变序号 |
| 06 | CLEAR_FAULTS | 全零 | 停机，活动硬件故障解除后才清除历史/硬件锁存；不解除 SLAVE 锁存 |

SET_OUTPUTS 的 payload：

| 帧字节 | 类型 | 含义 |
|---:|---|---|
| 6 | int8 | 本地电机0：−25…+25，单位% |
| 7 | int8 | 本地电机1：−25…+25，单位% |
| 8–9 | uint16 小端 | 本地舵机0：1000…2000 µs（修订3+） |
| 10–11 | uint16 小端 | 本地舵机1：1000…2000 µs（修订3+） |
| 12–13 | 00 00 | 保留 |

任一字段越界、版本/目标错误、CRC 错误、长度不为16或未知命令，整帧丢弃。不能靠扫描、地址 ACK、状态读取、普通寄存器写或 CRC 错误帧退出自检/刷新超时。

HELLO 可从任意序号重新同步，并**总是关闭动作**。其余控制命令只接受相对上一已接收序号的模256前进距离1…127（255→0有效）；重复/过期序号不刷新超时。主控复位后发 HELLO 重建会话。

首次 HELLO 之前，HEARTBEAT/SET_OUTPUTS/STOP/CLEAR_FAULTS 不建立控制。通信超时恢复的第一条合法控制帧仅恢复安全连接，即使是 SET_OUTPUTS，也不会立即执行其中目标；随后新序号 SET_OUTPUTS 才能动作。硬件故障锁存不能靠心跳消除。

## 事务边界与速率

一条写事务仅放一帧；通过 STOP 或 repeated START 结束。必须到事务结束才能判断精确长度，收到16字节但未结束时不会提前接受（防止长帧有效前缀绕过校验）。

ISR 使用一个固定命令槽；HELLO 可抢占槽中普通命令并立即停机，槽满的其他帧丢弃并记录 RX_OVERFLOW。建议同一节点写命令间隔 **至少2 ms**；正常心跳 **100 ms**。主循环处理后状态才更新；需要确认结果时，写结束后等待2 ms再读。ACK 只表示字节在总线上被接收，不能当作应用命令已执行的确认；应检查状态/last_seq。

读事务直接返回24字节状态，不需要写寄存器地址。每次 read 地址匹配时快照固定，避免半旧半新；超过24字节返回FF。GET_STATUS+立即 repeated START 读可能读到上一快照，仍保持事务一致性。主控读到最后一字节后 NACK+STOP 是正常流程。

## 状态帧（24字节）

| 字节 | 含义 |
|---:|---|
| 0–1 | 5A A5 |
| 2–3 | 协议01、NODE_ID |
| 4 | 状态枚举：0 BOOT_SAFE；1 SELFTEST；2 SELFTEST_FAULT；3 WAIT_MASTER；4 SLAVE_ACTIVE；5 SLAVE_FAILSAFE；6 SLAVE_HW_FAULT |
| 5 | bit0 SLAVE锁存；bit1 当前超时；bit2 硬件故障锁存；bit3 ADC有效 |
| 6–7 | uint16 LE：历史 faultFlags |
| 8 | 最近已接受控制命令 sequence（GET_STATUS不计） |
| 9 | 自检步骤0…18，18为动作完成 |
| 10–11 | int8：实际请求到 PWM 驱动的两路电机占空比（方向死区期间为0） |
| 12–15 | 两个 uint16 LE：舵机目标µs |
| 16–19 | 两个 uint16 LE：电流 ADC 原始值，现板均 FFFF |
| 20–21 | uint16 LE：锁存的硬件故障位 |
| 22 | 固件修订号07（电机 -100…100%；舵机命令1000–2000µs；I2C协议仍为01；rev7 沿用 TEST5 主循环舵机脉冲，PC6/PC7，无需改线） |
| 23 | 字节0–22的 CRC-8 |

faultFlags：bit0 BAD_FRAME；bit1 TIMEOUT；bit2 OVERCURRENT；bit3 I2C错误；bit4 RX_OVERFLOW；bit5 SCHEDULER（50ms主循环未进展）；bit6 CLOCK。历史故障位不等于当前故障状态。没有反馈时不会伪报“自检通过”。

## 可直接使用的握手

A，seq=1：`A5 5A 01 01 01 01 00 00 00 00 00 00 00 00 00 77`

B，seq=1：`A5 5A 01 02 01 01 00 00 00 00 00 00 00 00 00 90`

离线生成/解析工具（不会访问或驱动硬件）：

```sh
python3 tools/protocol.py hello --node 1 --seq 1
python3 tools/protocol.py heartbeat --node 1 --seq 2
python3 tools/protocol.py set --node 1 --seq 3 --motors 20 -20 --servos 1300 1700
python3 tools/protocol.py stop --node 1 --seq 4
python3 tools/protocol.py decode --hex '这里填24字节状态十六进制'
```

主控流程：分别向31/32发HELLO→等2ms读取并验证CRC/节点/状态/seq→每100ms新序号HEARTBEAT→需要动作时发送SET_OUTPUTS。失联后重新HELLO是最清晰的恢复方法；不要自动重发旧运动帧。

修订2的舵机命令范围为1300–1700µs。ESP32-C3 MG90S循环主控要求两颗均为修订3及以上，旧版只握手并停止，不下发越界运动帧。
