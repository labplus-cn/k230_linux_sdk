# YOLOv8 万物识别相机

应用 lp_yolo_v4 使用 K230D Labplus AI Camera V4 的 BF3238、552×368 横屏、拨轮、独立键和 IO8 补光灯。识别范围为 SDK YOLOv8n 的 COCO 80 类，见 [中文类别表](labels.txt)。推理和播报均离线完成。相机不进行人脸身份识别，也不能识别所有品牌或细分物种。

## 操作

- 让物体完整进入取景区。金色框为当前选择，底部显示中英文名称、置信度和同类数量，左上显示本帧检测总数。默认优先选择面积较大且得分较高的物体。
- 左右拨动循环选物，按画面从左到右排列。目标移动时以类别和框的重叠程度保持选择，不做跨画面身份跟踪。
- 短按拨轮后松开，朗读选中物体的中文名称。长按约 0.8 秒切换补光灯，退出时关灯。
- 按独立键拍照。原始取景区 JPEG 不带 UI，每次生成新文件，保存在 /root/share/Photos。默认不保存预览或识别记录。使用 adb pull /root/share/Photos 可取回照片。

模型采用 320×320 输入。相机采集 320×240，取中间 318×212 等比例铺屏，并为模型补边。筛选置信度高于 35% 的候选框，在同类别内按分数从高到低去重（IoU 0.45）。所有检测结果均参与计数和拨轮选择，屏幕同时显示最多 12 个中文小标签。

## 构建与部署

在已编译 eMMC SDK 的 Linux 项目根目录执行。依赖项目的交叉编译器、Python 3、CMake、相邻 face_ai_camera/scanout.c 和 tts_ai_camera 的 eSpeak NG 源码与语音数据缓存。第一次构建若没有缓存会调用相邻语音示例的构建脚本下载并校验依赖。构建机提前合成 80 个名称，设备不会同时加载语音模型。SDK 样图与模型、离线音频均随应用打包。

    examples/yolo_ai_camera/build.sh emmc
    python3 host/labplus-k230/k230.py pack examples/yolo_ai_camera output/ai-camera-v4
    python3 host/labplus-k230/k230.py stop lp_open_v4
    python3 host/labplus-k230/k230.py upload examples/yolo_ai_camera
    python3 host/labplus-k230/k230.py run lp_yolo_v4
    python3 host/labplus-k230/k230.py logs lp_yolo_v4

请先停止其他占用 KPU、摄像头或屏幕的应用。停止本应用后，在板端版本目录执行 ./yolo_v4 --test 可验证标签音频齐备、拨轮选择逻辑、样图 JPEG 读写、重叠框去重、公交车和行人识别及空白画面。

切回语音命令应用

    python3 host/labplus-k230/k230.py stop lp_yolo_v4
    python3 host/labplus-k230/k230.py run lp_open_v4
