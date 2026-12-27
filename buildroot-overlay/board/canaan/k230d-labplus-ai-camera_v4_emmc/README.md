# Labplus K230D AI Camera V4 eMMC

实板为 **8 GB eMMC，无 Wi-Fi**。MMC0 使用固定 1.8 V 信号和 8 位总线，MMC1 禁用。BF3238、ST7701S 368×552 非触控屏、按键和音频接线见 [SD 版的板级差异](../k230d-labplus-ai-camera_v4_sdcard/README.md#板级差异)。本版不需要 SD 卡，不加载 8189fs。

在 SDK 根目录执行

    make k230d-labplus-ai-camera_v4_emmc_defconfig
    make
    tools/ai-camera-v4/verify.sh emmc

输出为 output/k230d-labplus-ai-camera_v4_emmc_defconfig/images/sysimage-emmc.img。使用压缩包时先解压。烧录前备份现有数据，核对插件 inspect 输出的 board 和 medium，选择 EMMC 并从偏移 0 写入。禁止写到 4 GB 器件。目标用户区至少需要 15269888 个 512 字节扇区。

| 设备 | 起点 | 大小 | 用途 |
| --- | --- | --- | --- |
| /dev/mmcblk0p1 | 4 MiB | 80 MiB | Linux 和设备树 |
| /dev/mmcblk0p2 | 128 MiB | 2048 MiB | ext4 根分区 |
| /dev/mmcblk0p3 | 2176 MiB | 5280 MiB | USB 盘 AI_V4_EMMC |

首次启动扩展 p2 文件系统，检查 p3 后仅在未识别到文件系统时初始化 FAT32。重刷不能保证保留旧数据。使用 USB0 的 ADB 或 CDC 调试，MTP 对应 /root/share。PC 使用数据盘时不要在板端挂载 p3。

首次启动用 cat /proc/cmdline 检查 root=/dev/mmcblk0p2，用 cat /sys/class/block/mmcblk0/size 检查实际扇区数。应用预览和板型识别见 [插件指南](../../../../host/labplus-k230/knowledge/ai_camera_v4.md)。
