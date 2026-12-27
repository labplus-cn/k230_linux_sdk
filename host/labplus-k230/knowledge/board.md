# 1956 Linux 板卡档案

仅适用 k230_canmv_labplus_1956，Buildroot、Linux 6.6.36、CPython 3.13.3、riscv64 LP64D，参考 DTB 的 SHA256 为 6f5399eca0829a51c97e86232e899c1f7aa587a0de4678bf1353615f24b5684d。先执行 info。版本不符时重新核实节点和 API。不要套用 CanMV MicroPython 的 sensor、image、machine 接口。

- BF3238 排线接 CSI2 单 lane，I2C4 的 IO7、IO8，地址 0x6e，IO13 输出 MCLK1，IO14 为低有效复位。驱动占用期间避免改动这些引脚。
- LCD 为 ST7701 480×800 竖屏，使用 DRM /dev/dri/card0。屏幕倒置时检查实物方向，默认不旋转。
- eMMC 的 p1 是启动区，p2 是 2048 MiB 根分区，p3 是 5280 MiB FAT32 数据盘。应用放在 p2 的 /data/apps。不能把 p3 当作普通 Linux 目录。
- USB0 是烧录和复合设备口，USB1 为 Host。正常 VID:PID 29f1:0108，BootROM 29f1:0230。多块板可能具有相同序列号，开发时只接一块。

1956 PORT2 的 P2 信号是 GPIO48（gpiochip1 第 16 线），高电平点亮，不能与 I²C0 或 UART4 共用。V4 的 IO48 用于摄像头总线，禁止照搬此接法。触屏人脸、音乐和 MQTT 面板分别查 guide(face_lvgl)、guide(mp3_lvgl) 和 guide(mqtt)。音频与颜色排查查 guide(troubleshooting)。
