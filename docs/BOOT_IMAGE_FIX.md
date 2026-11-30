# 0.7.3 完整镜像启动故障修复

日期：2026-11-26。普通Cardputer，MAC c0:4e:30:13:12:70，串口/dev/cu.usbmodem414301。

## 现场与根因

在线烧录0.7.2后反复重启，ROM日志为TG0WDT_SYS_RST、mode:QIO、首个load后ets_loader.c 78，尚未进入Arduino setup()。读取设备前64KiB，确认引导程序与上传0.7.2镜像逐字节一致，分区表一致；原始构建引导程序头部为e903023f（DIO/80MHz/8MB），错误发布镜像为e903003f（QIO/80MHz/8MB）。

发布合并时手动强制--flash_mode qio是根因。PlatformIO对Arduino的QIO配置会将ROM启动头转换为DIO，后续引导过程再配置应用Flash；不能从板卡build.flash_mode=qio推断ROM头也应QIO。之前仅写入0x10000应用分区的测试绕过了错误引导程序，遗漏整包启动验证。

## 因果验证与修复

只写回原始15104字节引导程序至0x0（keep参数），未改应用、NVS或SD，0.7.2立即恢复正常。随后构建0.7.3，使用tools/package_firmware.py逐字节保留构建引导程序和所有分区组件，验证DIO/80MHz/8MB、ESP32-S3 ID、checksum/SHA256与分区边界，拒绝QIO启动头；合并镜像NVS/otadata区域为空白。

将0.7.3整包从0x0写入故障设备并校验，通过启动、英汉apple、汉英苹果、Ctrl+F框选及完整百科读取检查。连续3次软件重启均正常，ROM日志mode:DIO，进入全部三段load与entry，每次boot_ready_ms=2204；15秒连续状态查询无重启、键盘dropped=0。SD 7540MiB仍正常读取，无数据格式调整。本次未执行浏览器WebSerial烧录重测，完整镜像使用esptool keep参数烧录；Adv本次未连接，不能计作此次实体测试。

日志中的“No core dump partition found”是现有分区未配置core dump的提示，修复后仍可正常启动，不是本次重启根因。

新增4项打包回归测试，连同既有用例共27项Python测试通过（无跳过）；本次功能代码仅变更版本号，无需重跑全部原生UI逻辑测试。

现场在线烧录已使WiFi配置为0、音量96，修复后保持该默认状态；SD词库不受影响。现场Flash备份保留于工作目录，未加入仓库或上传发布。
