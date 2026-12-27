# Labplus K230D AI Camera V4 SD

在 SDK 根目录构建，板名保留产品指定的连字符和下划线。

    make k230d-labplus-ai-camera_v4_sdcard_defconfig
    make
    tools/ai-camera-v4/verify.sh

输出 output/k230d-labplus-ai-camera_v4_sdcard_defconfig/images/sysimage-sdcard.img。备份卡上文件后，用读卡器将原始镜像整盘写入容量至少 15269888 个扇区（每扇区 512 字节）的 microSD 卡，建议 16 GB 或更大。不要把 img 文件复制进 FAT 分区。SDK 共用 1956 的 MBR 布局，p1 存放 Linux 和设备树，p2 为 2 GiB 根分区，p3 为 5280 MiB USB 数据盘。仅首次启动扩容 p2 并在没有识别出文件系统时初始化 p3。更大卡的尾部保留未使用空间。

## 板级差异

依据 AI_camera-k230d.pdf 第 2、4、5 页和 CanMV 的 k230d_canmv_labplus_ai_camera_v2 配置交叉核对。V4 使用独立 Linux 和 U-Boot 设备树。LCD 命令和时序来自 CanMV mipi_st7701.c 的 st7701_368x552_init 和对应 panel_desc。

| 功能 | 连接 |
| --- | --- |
| K230D | 128 MiB，内核 CMA 30%，不加载 1956 开机图 |
| microSD | 原理图 SDC0 接 SoC MMC1，IO26 至 IO31，根设备 /dev/mmcblk1p2 |
| Wi-Fi | RTL8189FTV 接 MMC0，控制器复位脚驱动 REGON，8189fs 模块 |
| BF3238 | CSI2 单 lane，I2C0 IO48/49，IO13 MCLK1，IO62 低有效复位 |
| LCD | ST7701S 368×552 双 lane，17.64 MHz，IO37 复位，IO36 背光，无触控连接 |
| USB0 | Type-C 外设模式，ADB、MTP、CDC ACM、独立 U 盘 |
| 音频 | INNO 麦克风和 NS4150B 差分功放，左右混音送右声道，初始 −6 dB |
| 串口 | 调试 UART0 IO38/39，UART1 IO3/4，UART2 IO5/6 |
| 其他 | S1 IO10、S3 IO12、S4 IO7，补光灯 IO8 高有效，S2 与启动绑带有关 |

## 首次启动检查

先使用插件 info 核对板型。板端运行以下命令检查系统。用卡时先在 PC 安全弹出 U 盘再重启。

    cat /proc/cmdline
    cat /etc/version/release_version
    grep -E 'MemTotal|CmaTotal' /proc/meminfo
    ip link show wlan0
    cat /sys/class/udc/*/state
    cat /sys/class/drm/card*-DSI-*/modes
    v4l2-ctl --list-devices
    lp-mqtt status

应用部署、取帧与 Wi-Fi 操作见 host/labplus-k230/knowledge/ai_camera_v4.md。1956 的 480×800 触控应用需要重新布局并适配按键。
