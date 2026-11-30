# M5Burner 0.7.2 公开提交记录

2026-11-24，两款设备的原条目均已上传0.7.2，版本列表确认“待审核 / 公开”。审核通过前不视为已公开上架。

- Cardputer：https://burner.m5stack.com/developer/firmware/2120468585455984642/versions
- Cardputer ADV：https://burner.m5stack.com/developer/firmware/2122146817619476482/versions

两条目的公共资料已提交新版操作、SD需求和下载安装方式；ADV名称再次提交为CardputerDict 百科词典，两条目均显示“资料审核中”。ADV旧名称在审核完成前仍显示。

固件来自当前编译的完整合并镜像，ESP32-S3、8MB、0x0，3629248字节，SHA-256见manifest.json；NVS 0x9000..0xdfff全部为空白，不含个人WiFi。包含Ctrl+F闪烁竖线光标、Ctrl+方向框选、Enter立即显示查询中后查询、方向键450/125ms连发和提示分色。本次新交互实机测试为普通Cardputer，Adv使用共用构建/驱动，本次未连接。

两款设备0.7.2均明确上传相同31帧、960×540顺序操作GIF，未执行图片编辑器，保留动画；普通版自动继承早期照片的问题已在版本编辑中修正并确认新版预览为UI画面。数据继续下载GitHub Releases v0.6.4；至少8GB FAT32（建议16/32GB），完整数据约5.21GB，五份维基ZIP全部解压，目录复制到SD根目录。

此任务只提交M5Burner，未进行新的GitHub发布。截图为提交后的后台凭证，both-submitted-proof.jpg从两个原截图截取新版本和已有版本卡片并排，保留网页标题、版本、待审核、公开及设备标签。
