# 软件验证记录（2026-09-21，固件修订2）

## 已通过

- `python3 tools/test.py`：控制器、传输解析、硬件寄存器模型、SDI非阻塞日志四组测试，通过ASan/UBSan。
- `python3 -m unittest discover -s tests -p 'test_*.py'`：Python帧编解码4项测试通过。
- `python3 tools/build.py`：A/B均成功编译；每颗Flash 10348 B（63%）、静态RAM 708 B（34%），剩余1340 B供栈/局部变量等使用。此数值不是实测最大栈深。
- Arduino `WCH:ch32v:action11:actionnode=A/B` 配置可识别；展开结果包含48MHz HSI、对应NODE_ID、ARM64 GCC12、`sdi_printf 1`上传步骤。
- OpenOCD无硬件连接的配置解析确认`sdi_printf 1`命令可识别，未执行init/连接/烧录。
- 当前网表中MCU、驱动、缓冲及LED相关网络原理图/绑定PCB一致。

## 覆盖率

Clang原生寄存器模型覆盖率，完整JSON位于`output/tests/coverage.json`：

| 文件 | 行 | 分支 |
|---|---:|---:|
| controller.cpp | 100% | 94.21% |
| controller.h | 100% | 100% |
| transport.h | 100% | 95% |
| hardware.cpp | 99.28% | 83.33% |
| diagnostics.cpp | 100% | 87.50% |
| diagnostics.h | 100% | 无分支 |

硬件模型测试检查了寄存器写入、停止、方向和定时值，以及STOP+RXNE同时出现、repeated START、读帧快照、正常NACK、超长读取、主循环进展保护和时钟错误锁存。它不模拟CH32硅片、总线模拟电气、实际中断延迟或输出波形。

SDI测试包含调试器邮箱一直忙、日志队列溢出、丢弃整行、恢复读取、每次至多7字节；忙时不改写邮箱且立即返回。

## 用户实测与未测边界

用户确认：此前固件已烧录，LED正常闪烁；连接为WCH-LinkE SWIO/电源/地。具体旧产物版本尚未核验，未读取芯片Flash。

未执行：修订2上传、真实SDI日志读取、四路舵机波形、四路电机运动、I2C握手/超时/恢复实测、真实电流/热/机械验证。详见`bench-test.md`，不得把主机测试通过当成实物已通过。

## 审查记录

完成本地逐项代码审查：无动态分配/阻塞delay/日志忙等待；CRC和保留字段严格校验；普通访问不喂通信超时；接收缓冲有界；HELLO优先停机；状态快照整帧一致；硬件故障优先且锁存；方向切换100ms全零；超时后不重放旧动作；暖复位不回自检；未连接ADC显式不可用。

独立硬件看门狗尚未实现。50ms进展检查依赖TIM2中断可运行，不能覆盖CPU停机、时钟停振或中断永久关闭。保持此限制，不将其描述为独立看门狗。

## 2026-09-21 上传配置修复

用户现场日志确认原配置在SDI_PRINTF ENABLE后以1退出，未执行program。反汇编确认该OpenOCD主动调用exit(1)。新增tools/upload.py，先正常烧录校验，成功后独立启用SDI；特殊退出码仅对明确的独立设置成功标记处理。8项Python测试通过（含4项上传回归），Arduino展开配置确实调用新脚本。固件二进制未修改，不重复编译；未自动重新上传硬件。
