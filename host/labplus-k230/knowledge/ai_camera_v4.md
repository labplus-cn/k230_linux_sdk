# Labplus K230D AI Camera V4

先用 info 核对板型。两种配置的 p2 均为 2 GiB 根分区，p3 为 5280 MiB FAT32 数据盘。

| CONF | 存储 | 数据盘 | Wi-Fi |
| --- | --- | --- | --- |
| k230d-labplus-ai-camera_v4_sdcard | microSD | AI_CAM_V4 /dev/mmcblk1p3 | RTL8189FTV |
| k230d-labplus-ai-camera_v4_emmc | 8 GB eMMC | AI_V4_EMMC /dev/mmcblk0p3 | 无 |

运行 Linux，128 MiB RAM，优先小分辨率和单路采集。USB0 支持 ADB、CDC、MTP Share 和独立数据盘。PC 使用期间不要在板端挂载。应用管理器升级时重新执行 setup。

BF3238 使用 CSI2、I2C0（IO48、IO49）、MCLK1 IO13、复位 IO62。ST7701S 为 368×552 竖屏，IO36 背光，IO37 复位。使用 example(ai_camera_v4) 预览并保存首帧。不要部署依赖 480×800 和触控输入的 1956 应用。补光灯 IO8，开关 S1、S3、S4 分别使用 IO10、IO12、IO7。

    python k230.py info
    python k230.py setup
    python k230.py upload examples/ai_camera_v4
    python k230.py run lp_ai_camera
    python k230.py logs lp_ai_camera
    python k230.py screenshot lp_ai_camera preview.jpg
    python k230.py stop lp_ai_camera

仅 SD 版的 RTL8189FTV 走 SDIO0，运行 ip link show wlan0 核实驱动。板端使用 SDK 的 wlanssid 和 wlanpass 环境变量，配置后执行 ifup wlan0 并检查 ip -4 addr show wlan0。不要在聊天、源码或日志中填写凭据。MQTT 使用 guide(mqtt) 中的 CLI，连接地址为本板获取的 IPv4，默认端口 1883。未连网仍可使用 127.0.0.1。

解压后用 inspect 检查 board 与上表完全一致。eMMC 版使用 sysimage-emmc.img 和 --medium EMMC。SD 版使用 sysimage-sdcard.img，核对 medium 为 SDCARD。推荐用读卡器整盘写入。SD 版通过 BootROM 写卡时明确指定 --medium SDCARD。两版均需在用户授权覆盖目标介质且确认备份后写入。不要用 1956 eMMC 镜像。升级模式下设备无法靠 USB VID/PID 区分具体板型，必须核实目标和介质。

## 横屏拨轮和人脸示例

V4 eMMC 实测按键低电平有效。左拨 IO1，右拨 IO7，按下拨轮 IO12，独立键 IO10。IO1 与启动配置共用，正常上电时松开拨轮。应用只读输入电平。IO32、IO33 需要闲置，否则可能与 IO48、IO49 争用 I²C0。出现视频节点却没有画面时，先查 /sys/bus/platform/devices/cameras:camera-port@0/sensor_name，应为 bf3238，芯片 ID 为 0x3238。

SDK 示例 examples/face_ai_camera 使用原生 C++、LVGL 和 KPU。原竖屏顶部朝左，横屏逻辑尺寸 552×368，底图和控件合成后一起顺时针旋转 90° 送屏。请勿单独旋转摄像头帧。先在 SDK 根目录运行 examples/face_ai_camera/build.sh emmc 或 examples/face_ai_camera/build.sh sdcard。用插件上传该目录，应用名 lp_face_v4。录入须本人同意，确认保存后只在板端保存 192 维特征。左右选项、按下确认、独立键在识别页打开人脸库，在其他页面取消并返回。更新或停止不要删除 /data/lp_face_v4。此示例没有活体检测。
