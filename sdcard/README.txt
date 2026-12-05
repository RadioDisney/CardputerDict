CardputerDict 0.6.4 — 中文维基百科与英汉/汉英离线词典

Tab：根据SD已安装词库循环；当前保留英汉、汉英、百科。拼音是输入辅助，不参与切换。
Shift+Tab：反向切换词库。
Ctrl+Space：切换拼音 / 直接输入，不改变当前词库。
Enter：打开词条或文章。Space / ↓ / →：下一页。↑ / ←：上一页。
方向键直接选择/翻页，无需Fn。Fn+方向键输入 ; . , /，再加Shift输入 : > < ?。
拼音候选用左右方向键或[ / ]翻页。
Backspace / `：返回查询。Fn+Backspace：清空。Fn+H：帮助。Fn+R：重载SD。

此完整卡含2026-11-01中文维基快照：1,563,854篇正文，4,863,298个标题/别名。
wikipedia/ 是完整百科（约5.15GB）；dictionaries/、licenses/ 是原词库及许可。
个人发音推荐放入audio/en/<首字母>/，如audio/en/y/yield.mp3；对应字母目录不存在时兼容旧平铺路径。也可在设备设置WiFi后按需缓存英文发音。
迁移旧音频时应重命名旧en、新建en、再移动字母目录，避免FAT32残留目录项拖慢查找；也可用tools/migrate_audio_pack.py在电脑上预览后加--apply迁移。详见audio/README.txt。

旧的Fn+E、Fn+D不再用于词库切换。
第一次启动可能需要建立原英汉词库缓存，维基本身使用电脑预生成索引。
更多说明见同目录《中文维基百科安装说明.md》。

项目中的 dictionaries/demo.* 仅作为主机测试样本保留，不要复制到生产SD卡；tools/copy_sd.py 会自动跳过这些文件。
