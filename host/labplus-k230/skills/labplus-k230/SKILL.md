---
name: labplus-k230
description: 在 Labplus K230 1956 eMMC 或 K230D AI Camera V4 SD 或 eMMC 上开发、上传和调试 Python、C 或 C++ 应用，以及校验或烧录对应板型固件。开发 YOLOv8、人脸、车牌、OCR、TTS、唤醒词、语音命令、MP3 和 MQTT 应用。处理 BF3238、ST7701、ADB、CDC、MTP、K230_1956 U 盘和 k230-flash 连接问题时使用。
---

视觉、语音与音频先查 guide(models)，再用 guide(示例ID) 和 example(id, file="@list") 定位说明与源文件。排障查 guide(troubleshooting)。运行 examples 列目录，new 示例ID 新目录 复制完整项目及同级依赖。进阶应用需在 Linux 或 WSL 设置 SDK_ROOT 并运行项目 build.sh。核对板型、空闲内存、外设与应用名，V4 同一时间仅运行一个 KPU 应用。不要把打包通过当作实机验证。

AI Camera V4 先查 guide(ai_camera_v4)，使用 368×552 无触屏示例。核对 inspect 的 board 和 medium。SD 版为 MMC1，带 Wi-Fi，使用 --medium SDCARD。8 GB eMMC 版为 MMC0，无 Wi-Fi，使用 --medium EMMC。1956 使用独立的 eMMC 镜像。

先查本地 MCP 的 guide(board)、guide(api)、guide(usb)，或读取 knowledge 目录。通过 example 取示例，复制到用户项目后再修改。使用独立的 app.json name。用户只要求生成代码时保持离线。

使用下方 CLI 前缀或源码包的 python k230.py 执行 --help。先执行 devices 和 info，核实机型与设备数量。串口使用全局参数 --port，独占空闲的 root 控制台。Windows 和 Linux 的路径归属以实际运行 CLI 的 Python 为准。

1. 小型 Python 项目直接使用板上 CPython。C/C++ 在 PC 的 Linux 或 WSL Bash 激活 k230-pc/activate.sh 后编译。使用 manifest 的 assets 显式打包依赖。禁止编译板端工具链。
2. 已有应用先 list、status。首次部署按用户授权运行 setup，安装应用管理器。先 pack 检查，再 upload、run、status、logs。检查短程序 exit 和对应 release，长任务需要 stop。失败先查日志和内存，回退前先停目标应用。对自启动单独确认。
3. 需要图像证据时用 screenshot 获取应用写出的 preview.jpg 并核对新鲜度。摄像头用 video1，保留原方向。
4. 用 MTP 或 U 盘时按 guide(usb) 传包和导入。禁止同时由主机与设备挂载 p3。只运行用户信任的应用，板上进程为 root。
5. 固件写入仅用于用户明确授权的目标设备和镜像。先 inspect 比对可信 SHA256，确认备份、断开其他板和安全弹出 U 盘。切换升级模式后重新 flash-devices。报告端口、镜像、丢失数据风险，收到本次覆盖授权才可执行带 --confirm-erase 的 flash。失败时检查实际阶段，禁止盲目重试。重启后以 info 和应用测试验证。

MQTT 操作先查 guide(mqtt) 和 mqtt status。需要触屏面板时使用 examples/mqtt_panel，应用名 lp_mqtt。不要索取或输出密码，使用触屏或本地交互输入。只有用户明确需要其他设备连接时才切换到局域网，说明明文传输范围。服务自启和界面自启分别控制。
