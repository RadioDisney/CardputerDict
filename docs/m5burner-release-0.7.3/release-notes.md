## CardputerDict 百科词典 0.7.3 — 修复整包烧录后循环重启

修复0.7.2完整镜像打包时错误强制QIO启动头，导致普通Cardputer在ROM阶段反复TG0WDT_SYS_RST / ets_loader.c 78的问题。0.7.3保留构建生成的DIO启动头及原始引导程序字节，不再重写Flash模式。已在曾通过M5Burner烧录后循环重启的普通Cardputer上，执行0x0整包烧录并验证英汉、汉英、框选和完整百科可用；Adv采用共用镜像/驱动，本次未连接实测。

保留0.7.2功能：Ctrl+F开启/关闭闪烁竖线光标；方向键移动，Ctrl+方向框选；有选区时Enter查询，立即显示查询中；方向键按住450ms后125ms连发；状态栏按键青色、功能灰色。Tab/Shift+Tab按SD词库循环切换。

### SD数据保持兼容
0.6.4 SD数据可直接复用，无需重新安装。固件仅内置29词演示；完整数据须使用FAT32卡（不能exFAT），词典/拼音约62MB，全量百科加词库约5.21GB；至少8GB，建议16/32GB，预留至少5.3GB空闲。

[SD词库及百科下载：GitHub Releases v0.6.4](https://github.com/RadioDisney/CardputerDict/releases/tag/v0.6.4)

1. 下载并解压CardputerDict-0.6.4-SD-dictionaries.zip。
2. 全量百科需再下载CardputerDict-Wikipedia-zh-20261101-part-1-of-5.zip至part-5-of-5.zip，共5个独立ZIP，全部解压到同一个准备目录，不要拼接或遗漏。
3. 将dictionaries/、licenses/、audio/以及可选wikipedia/直接复制到SD根目录；旧百科先整体改名备份，勿混装测试包。
4. 安全推出SD，设备完全关机后插卡开机；首次词典建立缓存可能约1分钟，之后直接加载；百科索引已在电脑生成。

[安装说明](https://github.com/RadioDisney/CardputerDict/blob/v0.6.4/docs/SD_INSTALL.md)

### 烧录
ESP32-S3 / 8MB，完整镜像写入0x0，ROM启动模式DIO/80MHz，保留镜像默认参数。全量烧录重置片内WiFi/音量，SD数据保留。此镜像不含设备凭据或第三方发音录音。已成功运行的用户也可使用应用镜像0x10000更新保留设置。

代码MIT、ECDICT MIT，CC-CEDICT与中文维基CC BY-SA4.0，许可证与来源随数据包提供。百科为无图纯文字、标题前缀查找，复杂模板/公式及生僻字显示存在限制。
