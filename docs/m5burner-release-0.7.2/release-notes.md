## CardputerDict 百科词典 0.7.2

新增释义与百科正文框选查询：Ctrl+F开启/关闭选词，单像素竖线光标每500ms闪烁；方向键移动，Ctrl+方向键框选或调整范围，支持跨行和相邻页。有选区后直接Enter查询，立即显示“查询中…”。优先当前词库/百科，未命中按中英文尝试英汉/汉英；未找到保留原页和选区。反引号或退格退出框选。

方向键及Ctrl+方向键长按450ms后每125ms连发，松开停止；Fn+方向键输入标点。状态栏按键名青色、功能说明灰色，Ctrl+方向功能标为“框选”。保留Tab/Shift+Tab按SD词库切换、拼音输入、英语朗读与索引缓存。

通用固件自动识别Cardputer与Cardputer-Adv；本版在普通Cardputer实机验证，Adv沿用共用驱动，本次未重做Adv实体测试。0.6.4 SD词库/百科数据可直接复用，无需重装。

### SD卡、下载与安装
固件只内置29词演示；完整功能需要FAT32 microSD（不能exFAT）。英汉/汉英/拼音约62MB；完整百科加词库约5.21GB，至少8GB卡，建议16/32GB，预留至少5.3GB空闲。

[完整SD数据下载（GitHub Releases v0.6.4）](https://github.com/RadioDisney/CardputerDict/releases/tag/v0.6.4)
1. 下载并解压CardputerDict-0.6.4-SD-dictionaries.zip。
2. 若需要百科，再下载CardputerDict-Wikipedia-zh-20261101-part-1-of-5.zip至part-5-of-5.zip共五个独立ZIP，全部解压到同一准备目录，不要拼接、不要遗漏。
3. 将dictionaries/、licenses/、audio/与可选wikipedia/直接复制到SD根目录；旧百科先整目录改名备份，勿混装测试包。
4. 安全推出SD，设备完全关机后插卡，再开机。首次原词库索引可能约1分钟，后续加载缓存；百科索引已在电脑生成。

[SD安装说明](https://github.com/RadioDisney/CardputerDict/blob/v0.6.4/docs/SD_INSTALL.md)

### 烧录与许可
上传的是ESP32-S3 / 8MB完整合并镜像，烧录地址0x0；全量烧录重置片内WiFi和音量，SD文件保留。镜像不含个人WiFi凭据或第三方发音录音。

代码MIT，ECDICT MIT，CC-CEDICT派生词典/拼音与中文维基正文CC BY-SA4.0；来源与作者/历史链接随SD数据提供。百科是无图纯文字，按标题前缀查找；复杂模板/公式与生僻字显示存在限制。
