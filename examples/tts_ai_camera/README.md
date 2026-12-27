# AI Camera V4 离线普通话播报

在 K230D AI Camera V4 eMMC 上使用 eSpeak NG 1.52.0 的普通话语音。板端 CPU 合成 22050 Hz、16 位单声道 WAV，使用 aplay 和固件默认扬声器路由播放。语音有机械感，适合短提示。脚本的 -a 38 控制合成振幅，不修改硬件增益。临时 WAV 在播放后删除。

已经部署时可直接执行

    adb shell '/data/local/tmp/lp_tts_test/say/speak.sh "你好，欢迎使用智能摄像头"'

首次构建需要已编译的 V4 SDK、CMake、curl 和 dpkg-deb。首次下载 Debian 源码和语音数据后，板端运行无需网络。构建和部署命令在 SDK 根目录执行。

    examples/tts_ai_camera/build.sh emmc
    adb shell mkdir -p /data/local/tmp/lp_tts_test
    adb push examples/tts_ai_camera/.build/speech.tar /data/local/tmp/lp_tts_test/
    adb shell 'cd /data/local/tmp/lp_tts_test && tar xf speech.tar'

安装包含 eSpeak NG 的授权说明。重新分发时请遵循随附许可证并提供对应源码和构建修改。此示例未加入开机服务。SDK 的 FastSpeech 和 HiFi-GAN 方案在这块板的 40 MiB CMA 配置下未通过解码测试。

## 插件方式

也可以用 k230.py new tts_ai_camera work，编辑 work/tts_ai_camera/speak.py 中的 text。在 Linux 或 WSL 设置 SDK_ROOT 后运行 bash work/tts_ai_camera/build.sh emmc。使用 k230.py upload work/tts_ai_camera 和 k230.py run lp_tts_v4。应用播报一次后退出，用 status lp_tts_v4 检查退出码。此方式随包携带普通话、英语和授权文件，不需要另行传输 speech.tar。
