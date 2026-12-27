# PLAY / 1956 触屏 MP3 播放器

适用于 Labplus 1956 Linux eMMC 版，480×800 LVGL 触屏、板载 ALSA 声卡。安装名为 lp_music。应用和歌曲分开存放。

## 添加歌曲

1. 若播放器正在使用 U 盘，先点「交还电脑」。Windows 中打开卷标 K230_1956 的盘符，建议将 MP3 复制到 Music 文件夹。播放器也会扫描其他普通目录。
2. 等复制完成后，在 Windows 资源管理器右键该盘，选择「弹出」。保持板子供电，点「读取 U 盘」。板上只读挂载 /dev/mmcblk0p3。请勿同时在电脑和板上写入同一分区。
3. 也可把歌曲放在 MTP Share 的 Music 子目录，然后点「读取 U 盘」重新扫描。文件以文件名排序。屏幕一次显示两首，点击左右箭头翻页，点曲目即播。
4. 点播放或暂停，用上一首、下一首切歌。轻点进度条定位。默认音量 10%，按加减键调整，静音键可恢复原音量。右上角在 FFmpeg 与 minimp3 之间切换。播完顺序循环。
5. 播放器停止后会尝试卸载并将 U 盘交还电脑。如果电脑未重新出现盘符，请在保持板端供电的条件下重新连接数据线。

## 板载扬声器

本版需要带 /etc/asound.conf 和 S39audio1956 的 1956 固件。旧版应用已经自行混音，升级固件时请同步更新播放器，避免重复混音或反相抵消。

1956 的 U28 功放将 HP_OUTR 和 HP_OUTL 接到差分输入。默认「右路混音」由 ALSA default 处理，播放器按原始双声道顺序提交 PCM。系统把单声道直接送到右路，立体声取左右平均值送到右路，左路置零。

点击唱片右侧的「右路混音」切换到「双路反相」，播放器会重开 plughw:K230I2SINNO,0 并自行生成等幅反向的两路信号，保持相同的差分电平。切换时会短暂停顿，重启应用恢复右路混音。外接立体声设备需要单独配置输出。

## 音量

1956 启动脚本 S39audio1956 将 PCM Playback Volume 设为 33（−6 dB）。播放器不写系统混音器，暂停或退出时保留当前系统值。应用默认 10%，0% 为软件静音，100% 为数字混音原幅输出。音量应从低到高逐步调整。

## 构建与运行

在已编译 1956 固件的 SDK 中进入 examples/mp3_lvgl，执行 ./build.sh。界面使用 LVGL 和 FreeType，scanout.c 使用 DRM 同步翻页。代码需要 SDK 中的 minimp3.h。预编译包自带 deck.so，板上需要 Python、NumPy、FFmpeg、ALSA、LVGL 及系统字体。

以下命令使用 labplus-k230 插件的 k230.py。先停止占用显示屏的应用。已安装后用 run 和 stop 切换，两个应用不能同时使用屏幕。

    python3 /路径/k230.py stop lp_face
    python3 /路径/k230.py upload .
    python3 /路径/k230.py run lp_music
    python3 /路径/k230.py logs lp_music
    python3 /路径/k230.py stop lp_music
    python3 /路径/k230.py run lp_face

## 解码

FFmpeg 通过管道输出双声道 S16_LE。minimp3 由 C 代码分帧解码并补齐单声道。两条路径共享 minimp3 帧头扫描估算时长、ALSA 输出和软件音量。切换及定位按帧近似，编码器延迟或填充可能造成少量差异。界面柱条表示解码后峰值历史。只支持普通 MP3 文件。

测试曲为 Kimiko Ishizaka 演奏的巴赫《哥德堡变奏曲》开头三曲，CC0。来源 https://archive.org/details/OpenGoldbergVariations 。音乐未打入应用包。

## 检查系统音频

可把 check_routing.py 单独上传到板端运行。执行 `python3 check_routing.py` 可在无声文件设备上核对 8、44.1 和 48 kHz 的单声道与立体声路由。用 `amixer get PCM` 查看系统音量。默认应用应选择 ALSA 的 `default`，例如 `aplay -D default test.wav` 或 `ffmpeg -i test.mp3 -f alsa default`。直接使用 `hw:K230I2SINNO,0` 或 `plughw:K230I2SINNO,0` 会绕过混音。录音由原来的 sysdefault 处理。
