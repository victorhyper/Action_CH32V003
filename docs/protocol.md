# I²C V1（Action Rev10）

A：7-bit 0x31，NODE_ID=1；B：0x32，NODE_ID=2。100kHz，3.3V上拉；V1 帧格式不变。状态修订号10。A/B独立序号。

## 写帧（16字节）
|字节|含义|
|---:|---|
|0–1|A5 5A|
|2–3|版本01、NODE_ID|
|4|command|
|5|sequence 0..255|
|6–13|8字节payload|
|14|保留00|
|15|CRC-8 对0–14，poly=0x07，init=0，123456789→F4|

|命令|payload|行为|
|---|---|---|
|01 HELLO|全零|立即停止、抢占槽位并建立新会话序号|
|02 HEARTBEAT|全零|新序号维持通信；不续电机/舵机动作租约|
|03 SET_OUTPUTS|见下表|设置动作，非零电机/舵机分别续500/100ms|
|04 STOP|全零|立即硬件禁止输出、抢占槽位并撤销运动；即使陈旧序号也停止，陈旧帧不续期、不回退序号、不建立会话|
|05 GET_STATUS|全零|可选，直接读取状态无需写；有效查询不占运动槽、不喂超时|
|06 CLEAR_FAULTS|全零|有效新序号停止，仅输入故障解除后清历史/锁存；永久调度/时钟等故障需复位|

SET_OUTPUTS：byte6/7 int8 本地两路电机 -100..100%；byte8–9、10–11 uint16 LE 舵机0/1，允许0或1000–2000µs；12–14必须0。0µs为停止发脉冲。未提供运动命令时默认全部为0；默认遥控速度100%仅在实际收到明确方向/非零值后使用。禁止默认给舵机1500µs。
CRC/长度/版本/节点/保留和范围不合法整帧拒绝。HELLO 重新建立序号；普通控制帧仅接受模256前进1..127。STOP 是安全例外；陈旧 STOP 已停，但状态 last_seq 不承认旧序号。恢复通信的第一帧只恢复安全连接，随后新 SET_OUTPUTS 才允许运动。故障后不得回放旧动作。

## 调度
单次事务16字节，在STOP/repeated START边界检查长度。合法 HELLO/STOP 抢占待执行普通动作；只读查询不占用槽。正常建议 Main 每20–100ms发送新序号 SET_OUTPUTS，单节点写间隔至少2ms。写后等至少2ms再读24字节快照。电气ACK不代表执行成功，验证CRC、节点、状态、last_seq及输出。读多于24字节返回FF。读结束NACK正常；总线异常立刻禁止输出并报告故障。I²C STOPF 与新 ADDR 同时挂起时先结算旧事务，再打开新事务。

通信500ms、电机SET租约500ms、舵机SET租约100ms独立计时；前台和定时器ISR共同撤销过期动作，检查误差取决于实际中断延迟。心跳只续通信。IWDG独立于CPU中断，约100ms标称，实际待测。电机反转100ms零输出。舵机每20ms硬件DMA帧，脉宽在静默间隔预锁存，不修改已装载DMA边沿；明确释放可以取消脉冲。

## 状态（24字节）
|字节|含义|
|---:|---|
|0–3|5A A5 01 NODE_ID|
|4|0 BOOT_SAFE；1 SELFTEST（无运动）；2 SELFTEST_FAULT；3 WAIT_MASTER；4 SLAVE_ACTIVE；5 SLAVE_FAILSAFE；6 SLAVE_HW_FAULT|
|5|bit0 SLAVE锁存、bit1通信超时、bit2硬件故障锁存、bit3 ADC有效|
|6–7|历史 faultFlags uint16 LE|
|8|最近已接受新控制序号；旧STOP/查询不修改|
|9|保留启动步号0（无动作自检）|
|10–11|两路电机已应用目标（反转死区0），不是物理转速|
|12–15|两路舵机请求脉宽（0表示释放；不是实测波形/位置）|
|16–19|两路ADC原始值；现板未接MCU ADC，FFFF且无效|
|20–21|锁存硬件故障位|
|22|固件修订10|
|23|CRC-8 对0–22|

历史故障位：0 BAD_FRAME，1 TIMEOUT，2 OVERCURRENT，3 I2C，4 RX_OVERFLOW，5 SCHEDULER，6 CLOCK，7 MOTOR_LEASE，8 TICK_LATE，9 SERVO_TIMING，10 WATCHDOG_RESET，11 WATCHDOG_CONFIG。历史位非当前故障。永久调度/时钟/IWDG配置错误保持硬件关闭；只有可恢复的故障经合法清除和后续新命令恢复，不自动运动。

HELLO示例 A seq1: A5 5A 01 01 01 01 00 00 00 00 00 00 00 00 00 77；B seq1: A5 5A 01 02 01 01 00 00 00 00 00 00 00 00 00 90。离线编码 `python3 tools/protocol.py set --node 1 --seq 2 --motors 100 0 --servos 0 0`；不访问硬件。初次台架测试应先用低速空载验证，非默认100%直接带载。
