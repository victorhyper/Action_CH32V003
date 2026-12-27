> Rev10 提示：下文历史示例可能显示旧 fw 值和旧舵机中位；当前 fw=10，安全输出为0µs，历史 faultFlags 新增位详见协议。不改变 SDI 数据邮箱格式。

# WCH-LinkE / SWIO 日志（固件修订2）

用户当前只接了 WCH-LinkE 的 SWIO、电源、地，并已观察到 LED 正常闪烁。原始修订1未包含打印，所以没有串口日志是正常现象。修订2增加SDI日志，无需焊接PD5/PD6串口线。

## 操作

1. 保存草稿并重启 Arduino IDE，使更新后的 Action 专用板型配置生效。
2. 打开 `firmware/ActionNode/ActionNode.ino`，选择 **Action 1.1 CH32V003 (internal 48MHz)** 和正确的 **Action Node A/B**。
3. 通过对应芯片的 SWIO 下载新版。Action 专用上传脚本先正常烧录、校验、恢复运行，再启动第二个OpenOCD进程执行 `sdi_printf 1`。该版本OpenOCD设置SDI后会主动exit(1)，脚本仅在明确看到独立设置进程的`Info : SDI_PRINTF ENABLE`时将它识别为设置成功；普通烧录错误不会被忽略。只用通用 CH32V00x 板型或其他下载工具时，不能假定这个开关已启用。
4. Arduino 工具→端口，选择 **WCH-LinkE 对应的 COM/USB串口**；打开串口监视器，可先设115200。SDI本身不是PD5上的115200bps UART，日志经调试器转换输出。
5. 固件每秒发送一次状态快照，并在状态/自检步骤/故障变化时尝试发送。即使错过开机时刻，之后也会看到当前节点和状态。
6. 一个 WCH-LinkE 只读当前所接的那个 CH32。查看B时改接B的SWIO，不要把两颗SWIO并在一起。

WCH官方说明：此功能使用SDI接口，并需启用SDI Printf和打开WCH-LinkE COM口；WCH-LinkUtility功能版本要求1.80及以上。[官方手册 §5.2.11](https://www.wch.cn/uploads/file/20250124/1737704462135866.pdf)。用户实测和本机反汇编已确认：此开关会在初始化分支调用wlink_sdi、wlink_quit、exit(1)，因此绝不能放在同一次program之前。已修正为两个独立进程；**尚未在实际连接的WCH-LinkE上验证日志链路或读取到日志**。

如果没有新增WCH-LinkE串口，先检查USB连接及macOS设备识别。`/dev/cu.debug-console`并不是由名称就能认定的WCH-LinkE端口。本次检查时系统未枚举出可辨认的WCH-LinkE串口，不能通过随便选择一个端口解决。可比较插拔前后的`ls /dev/cu.*`，以实际新增设备为准。

若使用MounRiver Studio或WCH-LinkUtility下载，请使用其 **Enable SDI Printf** 开关。若日志仍无输出，应记录下载器型号、固件版本、实际串口名称、上传日志，以及是否确实烧录修订2。

## 日志示例（格式示例，非实测）

```text
node=A fw=2 ms=700 state=SELFTEST step=0 fault=0000 motor=0,0 servo=1500,1500 drop=0
node=A fw=2 ms=3700 state=SELFTEST step=10 fault=0000 motor=25,0 servo=1500,1500 drop=0
node=A fw=2 ms=10000 state=WAIT_MASTER step=18 fault=0000 motor=0,0 servo=1500,1500 drop=0
```

`motor`为两路有符号百分比，`servo`为两路目标µs；`fault`为十六进制历史故障位。`drop`为日志队列满后丢弃的记录数，不代表电机/通信故障。刚下载或NRST后如果输出SLAVE_FAILSAFE，通常是暖复位保护路径；真正断电上电才允许自动自检。

## 非阻塞实现

协议按[WCH官方SDI示例的debug.c](https://github.com/openwch/ch32v003/blob/main/EVT/EXAM/SRC/Debug/debug.c)中DATA0/DATA1邮箱格式实现。每次主循环至多推送7字节；邮箱忙则立即返回。128字节固定队列满时整行丢弃；没有printf、动态分配、等待主机清空邮箱的while循环。安全状态更新、I2C处理、输出更新均在日志处理之前。

日志表达软件状态，不构成电流、机械转向、真实PWM精度或执行器到位的测量结果。
