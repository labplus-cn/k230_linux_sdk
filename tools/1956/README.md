# Labplus 1956 固件开发与换机

本流程面向自定义 K230 1956 eMMC、BF3238 排线摄像头、ST7701 竖屏、USB0 复合口。应用开发直接看 host/labplus-k230/README.md。

## 从交付目录恢复

使用 x86_64 Ubuntu 24.04 或 WSL2 Ubuntu 24.04，在 Linux 主目录操作。避免空格、Windows 挂载盘和 root 编译。建议预留 40 GiB。以下命令从含 SHA256SUMS 的交付目录开始，目标目录必须不存在。校验文件的来源后再解压。

    sha256sum -c SHA256SUMS
    release=$PWD
    mkdir -p ~/k230-transfer
    tar -xzf firmware-source.tar.gz -C ~/k230-transfer
    ~/k230-transfer/restore.sh ~/k230_linux_sdk
    cd ~/k230_linux_sdk
    tools/1956/bootstrap.sh "$release"
    tools/1956/fw build > build-1956.log 2>&1
    tools/1956/fw verify

restore 创建 dev_1956 本地分支，恢复 HEAD 可达历史和工作区差异。未推送的提交在 bundle 中，未提交内容以普通工作区文件恢复，不保留暂存状态、其他分支、个人凭据、远端配置、板卡备份或 output。bootstrap 通过 apt 联网安装宿主依赖，解压随附的 Buildroot 下载缓存和完整的玄铁 V3.0.2 工具链，不覆盖已存在的同名工具链。下载缓存包括 LVGL 的独立虚拟环境需要的 pcpp 1.30，fw 从 dl/pcpp 本地安装该依赖。缓存只对应这次配置，换包或切换目标可能需要网络。若无迁移包，可在原 SDK 运行 sudo make toolchain_and_depend，再执行 doctor、configure、build。手工安装依赖时也要安装 python3-venv、e2fsprogs、libusb-1.0-0 和 adb。

固件 Skill 位于 tools/1956/skills/k230-firmware-development，可按客户端方式安装或在项目内直接引用。应用插件在 host/labplus-k230，跨平台离线依赖另在发布的应用 ZIP 里。

## 日常开发

先 git status -su 并检查差异。tools/1956/fw doctor 检查依赖、脚本和根 DTS 与 0006 补丁。configure 只在首次创建配置或有意重置 .config 时使用。build 同步 overlay 到 Buildroot 2025.02.1、创建 images/deb 并增量编译，避开可选文档下载。每个输出目录只运行一次 make，禁止同时构建。内存紧张时用 Buildroot menuconfig 减小 BR2_JLEVEL。

- 配置为 buildroot-overlay/configs/k230_canmv_labplus_1956_defconfig，输出目录为 output/k230_canmv_labplus_1956_defconfig。源目录不直接在 output 下维护。
- 板级文件位于 buildroot-overlay/board/canaan/k230-canmv-labplus-1956。修改 rootfs_overlay 或 post-build.sh 后执行 tools/1956/fw build。Logo 为 480×800 的 1956-logo.yuv，修改 U-Boot overlay 后执行 tools/1956/fw uboot。
- 根 k230-canmv-labplus-1956-lcd.dts 与 buildroot-overlay/linux/0006-k230-dts-add-labplus-1956-lcd.patch 必须同步。已有内核树用 tools/1956/fw dts 更新生成树并重编。普通 linux-rebuild 不会重放补丁。改其他内核补丁时先备份生成树内需要保留的临时修改，再 make -C output/k230_canmv_labplus_1956_defconfig linux-dirclean 并重新 build。
- verify 校验 images/sysimage-sdcard.img 的 MBR、双份 8 KiB U-Boot 环境 CRC、DTB、Logo、BF3238、启动脚本、getty 和 MTP 路径，逐字节比对 boot.ext4 和 rootfs.ext4。发布时使用当次镜像的完整 SHA256。
- 本机已有脚本时，重新生成迁移物用 tools/1956/snapshot.sh、tools/1956/cache.sh、tools/1956/pack-c-sdk.sh。默认输出 output/1956-development。snapshot 收录所有已跟踪文件的差异和约定的额外文件，发布前检查 git diff、git ls-files --others 和 extra.tar，避免遗漏新文件或包含私密信息。应用工具有独立的发行包，先用 tools/1956/get-wheels.sh 准备离线轮子，再用 python3 tools/1956/release.py 重新打包。

## 烧录与验收

尽管文件名为 sysimage-sdcard.img，目标为 eMMC。P1 从 4 MiB 开始，80 MiB；P2 从 128 MiB 开始，2 GiB；P3 从 2176 MiB 开始，5280 MiB。528 MiB 是当前原始镜像长度。S00resizemmc 首启扩展根文件系统并检查 p3，未识别卷可能被格式化。覆盖前备份整个 U 盘、/data、/root 和其他用户数据。不要把含私人数据的备份放入发布目录。

照应用包 README 的烧录章节操作。Windows 推荐原生 Python 运行 k230.py，系统正常模式无需 USBIPD。原生 Linux 可为 29f1:0230 设置限定 plugdev 组的 udev 规则，重新加载后重插。若必须经 WSL 烧录，在 Windows 运行 usbipd list，只对已核对的 BootROM 设备执行 usbipd bind --busid 实际BUSID 和 usbipd attach --wsl --busid 实际BUSID。bind 可能需要管理员权限。使用 WSL 的 flash-devices 获取真实 port_path。加载器启动后设备会重枚举，若转发丢失，及时对同一物理口重新 attach，保持原烧录进程运行，切勿并发启动第二个写入。USBIPD 的 2-9 和烧录工具的 1-1 属于不同命名空间。

上电验收按下述顺序进行。

1. 观察 1956 Logo 和启动后的 LCD。用 k230.py devices、info 读取版本和 DTB 摘要。Logo 只能说明启动链到达显示阶段。
2. USB0 正常 PID 0108。0107 表示未导出独立磁盘，0106 表示仅 CDC。排查 /run/usb-gadget.log、/sys/class/udc/91500000.usb/state、/sys/kernel/config/usb_gadget/g1/UDC 和 configs/c.1。保留四路 IN 的 FIFO 配置。CDC 为 ttyGS0 115200。Windows 描述符失败时先检查物理连接、供电和端口。
3. 仅在 Windows 挂载 K230_1956。MTP 的 Share 映射 /root/share。更新固件或导入 p3 前安全弹出。禁止主机与板端同时挂载该卷。
4. 应用工具 setup 后依次测试 hello、hello_c、hello_cpp、camera、display。核对日志、退出码、图像尺寸和实际显示。摄像头驱动依赖 /cameras、I2C4、IO13 时钟及 IO14 复位。/dev/video1 采集，/dev/video0 为编解码器。检查 BF3238 图像时保持设备原方向。

## MQTT 服务与管理界面

1956 固件包含 Mosquitto 2.0.23 和命令 lp-mqtt。默认关闭、无账号，启动后默认监听局域网端口 1883。板级 S50mosquitto 仅在显式开启自启后运行。完整操作见 host/labplus-k230/knowledge/mqtt.md。面板应用在插件 examples/mqtt_panel 中单独部署。系统和应用升级前请备份 /etc/mosquitto 与 /opt/mosquitto/data，这些目录可能包含敏感信息，不要随开发包分发。

从旧 .config 增量升级时先备份自定义项并用 tools/1956/fw configure 载入新版 defconfig，确认 BR2_PACKAGE_MOSQUITTO 和 BR2_PACKAGE_MOSQUITTO_BROKER 都为 y。再执行 tools/1956/fw build 和 tools/1956/fw verify。镜像不包含运行中产生的账号和消息。
