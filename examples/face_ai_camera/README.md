# AI Camera V4 横屏人脸识别

适配 K230D Labplus AI Camera V4 的 8 GB eMMC 和 SD 卡 Linux 固件。实测硬件为 eMMC 版。横放时原竖屏顶部在左侧。BF3238 视频为底图，LVGL 在 552×368 逻辑画布上叠加状态、进度和拨轮菜单，整帧顺时针旋转后通过 DRM 双缓冲送屏。

## 操作

| 操作 | 功能 | 实测引脚 |
| --- | --- | --- |
| 左拨 | 上一项 | IO1 |
| 右拨 | 下一项 | IO7 |
| 按下拨轮 | 确认高亮项 | IO12 |
| 独立键 | 识别页打开人脸库，其他页面取消并返回 | IO10 |

四键均低电平有效。程序只读 FPIOA 输入电平，保留 IO1 启动复用。正常上电时松开拨轮。IO48、IO49 用于摄像头 I²C0，IO32、IO33 保持闲置。

1. 默认选中「人脸录入」。取得本人同意后按下拨轮，正视摄像头，保持单人入镜。
2. 采满五次后画面冻结，默认选中「取消」。左拨到「确认保存」再按下。20 秒未确认会放弃，采集页超时为 45 秒。
3. 识别页连续三帧匹配才显示编号。右拨并按下可进「人脸库」，选择下一位或删除。删除需要再次确认。
4. 最多保存 10 份特征。特征文件位于 /data/lp_face_v4/mbface-v1，更新应用会保留。特征未加密，板端 root 可读。应用不保存照片。演示阈值为 75，未做活体检测，不能作为门禁凭据。

## 构建和部署

在 SDK 根目录用已构建的 V4 工具链执行。SD 版将第一行的 emmc 改为 sdcard。模型使用 SDK 自带的 face_detection_320 和 mbface，192 维特征无法直接复用 1956 的 512 维库。摄像头输出 320×240，取中间 318×212 区域按比例铺屏。

    examples/face_ai_camera/build.sh emmc
    python3 host/labplus-k230/k230.py setup
    python3 host/labplus-k230/k230.py upload examples/face_ai_camera
    python3 host/labplus-k230/k230.py run lp_face_v4
    python3 host/labplus-k230/k230.py logs lp_face_v4
    python3 host/labplus-k230/k230.py stop lp_face_v4

更新前先停止旧应用。默认不设开机自启。程序需独占摄像头、屏幕及 KPU。停用后可在板端应用版本目录执行 ./face_v4 --test，使用 SDK 自带图像测试检测、保存、重载、比对和删除，测试目录与正式人脸库隔离。
