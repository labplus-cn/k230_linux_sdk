# Labplus 模型和示例选型

用 guide 查询下表的示例 ID 可读操作、构建和测试细节。example 用相同 ID 读取源文件。先查 info 的 CONF，再选择板型。V4 的实测记录来自 8 GB eMMC 版。SD 版需按 sdcard 构建并核对固件库，尤其是 Open KWS。

| 板型与示例 ID | 应用 | 输入、处理和结果 |
| --- | --- | --- |
| 1956 face_lvgl | lp_face | BF3238 取 BGR 帧，转 RGB 检测，五点对齐到 112×112。face_recognition.kmodel 输出 512 维特征，连续匹配后 P2 亮两秒，移开后可再次触发 |
| 1956 mp3_lvgl | lp_music | MP3 走 FFmpeg 或 minimp3，PCM 交给 ALSA default，触屏切换，歌曲单独存放 |
| V4 face_ai_camera | lp_face_v4 | 320×240 采集，固件 face_detection_320 定位，五点对齐至 128×128，mbface.kmodel 输出 192 维。两种板的人脸库不兼容 |
| V4 plate_ai_camera | lp_plate_v4 | LPD_640 检测后裁剪，必要时透视校正，licence_reco 解码。检查 7 或 8 位格式，最近 5 帧至少 3 帧相同才稳定 |
| V4 ocr_ai_camera | lp_ocr_v4 | 框选单行后定格，释放摄像头，单独加载 ocr_rec_int16 与 dict_ocr.txt。适合清晰印刷体，未启用整页检测 |
| V4 tts_ai_camera | lp_tts_v4 | 普通话文本用 eSpeak NG 在 CPU 合成 22050 Hz 单声道 PCM 并播放一次。无需 KPU |
| V4 kws_ai_camera | lp_kws_v4 | 16 kHz 语音，40 维特征，原声、降噪、放大、变速共用 kws.kmodel，取最高分识别“小楠小楠”。multi_kws 只自检 |
| V4 open_kws_ai_camera | lp_open_v4 | 16 kHz 左声道，160 ms 分块，中文 Open KWS 最多 8 个词位。可直接执行或唤醒后 5 秒内说命令。保留 /data/apps/lp_open_v4/words |
| V4 yolo_ai_camera | lp_yolo_v4 | YOLOv8n COCO 80 类，320×240 取景，等比补边到 320×320，置信度 0.35，同类 NMS IoU 0.45，映射回横屏。PC 预生成 80 个名称语音 |

## 构建

进阶示例需要 Linux 或 WSL 上已完成相应板型构建的 SDK，设置 SDK_ROOT 为绝对路径。安装包提供源码，模型、厂商库、编译器由 SDK 提供。TTS 和 YOLO 首次构建会校验并使用 Debian eSpeak NG 源码与语音数据，需要 CMake、curl 和 dpkg-deb。Open KWS 另需 SDK 的 open_kws_demo 和中文模型。查各示例 build.sh 与 app.json 确认依赖，不能把其他精度的模型直接改名替代。

    python3 k230.py new yolo_ai_camera work
    export SDK_ROOT=/path/to/k230_linux_sdk
    bash work/yolo_ai_camera/build.sh emmc
    python3 k230.py pack work/yolo_ai_camera dist
    python3 k230.py info
    python3 k230.py list
    python3 k230.py upload work/yolo_ai_camera
    python3 k230.py run lp_yolo_v4
    python3 k230.py status lp_yolo_v4
    python3 k230.py logs lp_yolo_v4

将命令中的 k230.py 替换为插件 CLI 路径。new 创建全新工作目录并带上共享代码。1956 的 build.sh 不需要介质参数。先停冲突应用，首次使用管理器才需 setup。大包优先 ADB。离线 pack 通过仅表示文件清单与打包检查通过。用 guide(troubleshooting) 排查板端问题。
