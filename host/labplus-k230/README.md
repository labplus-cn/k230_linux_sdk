# Labplus K230 1956 与 K230D AI Camera V4 应用开发包 0.2.0

AI Camera V4 的 SD 卡和 8 GB eMMC 配置、显示、引脚和摄像头示例见 [V4 指南](knowledge/ai_camera_v4.md)。下方 eMMC 烧录说明只用于 1956。
适配本项目 Linux eMMC 固件。日常应用开发不需要完整固件 SDK。板端以 root 运行，开发期间只连接可信的电脑、运行可信程序，避免将调试口开放到网络。本工具不提供应用沙箱。

## 安装与连接

使用 64 位 Python 3.11 至 3.13，Windows x64 或 Linux x86_64。解压到长期目录，在含 k230.py 的目录执行下列命令。ADB 需要 PC 已安装 Android Platform Tools 并加入 PATH，也可用 ADB 环境变量指定可执行文件。Windows 接数据口即可，若在 WSL 内调用 Windows adb.exe，请将 ADB 设为它的 Linux 绝对路径。

    python -m venv .venv

Windows PowerShell 用 .\.venv\Scripts\Activate.ps1，Linux Bash 用 source .venv/bin/activate。Linux 若无 python 命令，创建环境时用 /usr/bin/python3 并先安装 python3-venv。继续执行

    python -m pip install --no-index --find-links wheels -r requirements.txt
    python k230.py devices
    python k230.py info
    python k230.py diagnose
    python k230.py setup
    python k230.py list

若使用 Git 源码且没有 wheels，改用 python -m pip install -r requirements.txt。只有串口和烧录需额外依赖。setup 安装 /opt/labplus/manager.py 和 /etc/init.d/S98labplus，默认没有自启动应用。固件重刷后重新 setup。串口用 python -m serial.tools.list_ports -v 查看 29F1:0108，关闭终端后在子命令前使用 --port COM91 或 --port /dev/ttyACM0，示例端口按实物调整。仅支持本固件免密码 root getty。

## 应用调试

    python k230.py upload examples/hello
    python k230.py run lp_hello
    python k230.py status lp_hello
    python k230.py logs lp_hello
    python k230.py upload examples/camera
    python k230.py run lp_camera
    python k230.py status lp_camera
    python k230.py logs lp_camera
    python k230.py screenshot lp_camera frame.jpg

run 异步执行。等待 status 中 running 为 false、exit 为 0、release 等于 current，再读结果。screenshot 下载应用主动保存的 preview.jpg，仅代表应用帧。对于长期任务可按需用 fetch 应用名 相对文件名 本地新路径。monitor 示例会持续运行，用 stop lp_monitor 结束。display 示例在 LCD 显示五秒，运行前关闭其他显示程序。API 见 knowledge/api.md。

复制 examples 到自己的目录并修改 app.json。name 以字母开头，最多 40 位，只含英文字母、数字、下划线和连字符。runtime 为 python 或 native。entry 是入口相对路径。assets 是额外文件的相对路径数组，逐项列出，最多 255 项。文件和目录名限英文、数字、点、下划线及连字符，以字母、数字或下划线开头。包展开后上限 128 MiB，串口上传上限 8 MiB。工作目录为 /data/apps/应用名/包摘要，输出随该版本保留。避免改写程序和资源。持久数据另存独立目录。停用旧版本后 upload，rollback 应用名 可切换回上一版本。日志为最近一次运行的末尾 8192 个字符。旧版本未自动清理，注意 info 的可用空间。autostart 应用名 on 或 off 控制开机运行，换版本后需重新开启。只运行前台应用，避免自行守护化。

## PC 上开发 C 和 C++

Windows 用户在 WSL2 Ubuntu 里解压工具链并运行编译命令。建议使用 Linux 文件系统，保留权限和符号链接。只需 bash、tar、gzip、make、cmake 和 Python，pkg-config 按需安装。在 PC 的包目录执行

    tar -xzf /路径/k230-pc-linux-x86_64.tar.gz
    source k230-pc/activate.sh
    python3 k230.py upload examples/hello_c
    python3 k230.py run lp_c
    python3 k230.py logs lp_c
    python3 k230.py upload examples/hello_cpp
    python3 k230.py run lp_cpp
    python3 k230.py logs lp_cpp

单源文件用 app.json 的 source 字段指定 .c、.cc 或 .cpp。多源文件可使用

    cmake -S examples/hello_cpp -B build -DCMAKE_TOOLCHAIN_FILE="$K230_SDK/toolchain.cmake"
    cmake --build build
    readelf -l build/hello

把产物放入应用目录并删除 app.json 的 source，保留 entry 指向产物。OpenCV 头文件路径为 $K230_SDK/sysroot/usr/include/opencv4，可用 -lopencv_core 链接。可在 WSL 内 pack，再从 Windows 通过资源管理器传包。

硬件例程 video_c 使用 Linux V4L2 枚举摄像头格式，opencv_cpp 用 CMake 链接板端 OpenCV 并输出 80。构建目录中已经包含应用清单，可直接上传。

    python3 k230.py upload examples/video_c
    python3 k230.py run lp_video
    python3 k230.py logs lp_video
    cmake -S examples/opencv_cpp -B build-cv -DCMAKE_TOOLCHAIN_FILE="$K230_SDK/toolchain.cmake"
    cmake --build build-cv
    python3 k230.py upload build-cv
    python3 k230.py run lp_core
    python3 k230.py logs lp_core

## U 盘和 MTP

    python k230.py pack examples/hello dist

按 knowledge/usb.md 把生成的 SHA256.kapp 原名复制到 K230_1956 根目录并安全弹出，或复制到 MTP 的 Share。随后执行 python k230.py import disk 完整摘要 或 python k230.py import mtp 完整摘要。摘要为文件名去除 .kapp。控制通道可选 ADB 或串口。disk 导入需确认 LUN 已释放，挂载只读，卸载后恢复共享。若未释放则停止，避免强制挂载。文件传输本身不执行程序。

## 烧录 1956 固件

使用嘉楠 https://github.com/kendryte/k230_flash_py 的 k230-flash 1.4.0。插件仅接受本项目三分区的原始 .img，.gz 须先解压。写入覆盖启动区、分区表和根文件系统。备份 /root、/data、U 盘及其他重要文件。先校验可信发布方的 SHA256，结构检查不能鉴别来源。

    python k230.py inspect sysimage-sdcard.img

安全弹出 K230_1956。板子可正常连接时调用 python k230.py upgrade-mode 进入升级模式。无法连接时按住 BOOT 再上电进入烧录模式。只接目标板。Windows 仅对 K230 USB Boot Device 29f1:0230 安装 WinUSB，勿改正常模式复合设备的驱动。Linux 需有 libusb 和设备读写权限。WSL 优先改用 Windows 原生 Python 烧录，避免设备重枚举时丢失转发。

    python k230.py flash-devices
    python k230.py flash sysimage-sdcard.img --port-path 1-1 --sha256 可信的64位摘要 --confirm-erase

将 1-1 替换为实际 port_path。BootROM 无法确认板型，须人工确认板卡和介质。命令会再次校验镜像、唯一端口，从偏移 0 写 eMMC 并请求重启。写入期间保持供电，结束后检查 devices、info、磁盘及应用。仅列出设备和 inspect 都不会烧录。

## 智能体接入

在已激活的长期虚拟环境执行 python install.py ../labplus-k230-plugin，目标目录必须尚不存在。Windows 与 Linux 分别生成本机路径。安装器不修改个人配置。生成目录及 Python 环境须保留。按客户端选一种接入方式。

- Codex 使用本地市场。执行 codex plugin marketplace add ../labplus-k230-plugin 和 codex plugin add labplus-k230@labplus-k230。
- Claude Code 执行 claude plugin marketplace add ../labplus-k230-plugin 和 claude plugin install labplus-k230@labplus-k230。
- WorkBuddy 导入目录中的 workbuddy-skill.zip，并将 workbuddy.json 的 labplus-k230 服务合并到客户端 MCP 配置，保留其他服务。
- 若客户端版本没有本地市场入口，导入 skills/labplus-k230，并按 mcp.json 配置 stdio 服务。重启客户端，要求调用 guide 查询 board，再查询 example 的 camera。两个工具仅读本地知识库。设备操作由 Skill 引导客户端调用 CLI，需要本地命令执行能力。

测试命令为 python -m unittest discover -s tests -v。请勿在安装前移动或删除已注册的虚拟环境。第三方依赖的许可证见各 wheel 的 dist-info 目录。工具链和固件含第三方组件，向外分发前需单独审核授权和源码提供要求。

## MQTT 服务器与触屏管理

新固件内置 Mosquitto，默认关闭。用 `python k230.py mqtt status` 查看状态。面板位于 examples/mqtt_panel，安装应用管理器后执行 `python k230.py upload examples/mqtt_panel` 和 `python k230.py run lp_mqtt`。先停止其他屏幕应用。完整用法和局域网访问限制见 [MQTT 指南](knowledge/mqtt.md)。

## 0.2.0 示例库

用 `python k230.py examples` 列出项目。用 `python k230.py new open_kws_ai_camera work` 复制到新目录，保留同级依赖。参阅 [模型与构建](knowledge/models.md) 和 [实板排障](knowledge/troubleshooting.md)。进阶示例需要已构建的对应板型 Linux SDK，Windows 可通过 WSL 编译，再从 Windows 上传。MCP 的 guide 支持按进阶示例 ID 取说明。example 可传 file 为 @list 或文件名。升级后重新加载客户端，查询 tools/list 确认示例已更新。

在生成的插件目录运行 `python verify.py` 检查三份 MCP 配置及九个进阶示例。已连接单块安装过应用管理器的开发板时，`python verify.py --device` 另行上传并运行独立的 lp_plugin_check，验证摘要、退出码与日志。该测试保留一个小型测试应用，不修改自启动。
