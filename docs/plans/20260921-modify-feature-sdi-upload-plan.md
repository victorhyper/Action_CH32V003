# 修复 SDI 开关导致 Arduino 上传退出

用户提供现场日志：WCH-LinkE RV 2.16，wlink_init ok，SDI_PRINTF ENABLE，exit status 1；没有烧录/校验日志。

本机 MRS 2.4.0 OpenOCD ARM64 反汇编证据：wlink_init 的 SDI 配置分支在 0x100049acc 调用 wlink_sdi，随后调用 wlink_quit，在0x100049ad8调用exit；参数在0x100049ac0设置为1。因此不能把sdi_printf与program放在同一进程。

方案：项目上传脚本先调用正常program+verify+resume；成功后才单独调用SDI设置。只有独立设置进程明确打印SDI_PRINTF ENABLE且退出码为0/1时才认为设置成功。烧录错误原样失败，设置失败单独警告，不把已完成烧录谎报为失败。测试覆盖命令分离、失败短路、特殊退出码识别和配置更新。更新安装配置、说明和发布包；不自动烧录实物。

结果：4项新增上传回归测试及既有4项协议测试通过；本机boards.local.txt已更新，CLI展开确认使用项目upload.py。固件源码及二进制未改变。发布包已同步；实物重试待用户执行。
