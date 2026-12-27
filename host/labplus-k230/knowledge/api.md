# 应用 API

- Python 端有 cv2、numpy、k230_display、k230_v4l2_drm、k230.iomux 和 nncaseruntime。以机器上实际导出的成员和固件版本为准。涉及具体引脚先核对 1956 原理图，禁止猜测通用 CanMV 引脚。
- BF3238 的采集节点为 /dev/video1。用 cv2.VideoCapture(1, cv2.CAP_V4L2)，设宽高后检查每次 read 的布尔结果，finally 释放。OpenCV 帧为 BGR。640×480 已验证。V4L2 NV12 1920×1080 测得约 29 fps。/dev/video0 为编解码节点。摄像头忙时先停占用它的测试应用。
- 屏幕按 init、get_width/get_height、show、deinit 顺序，show 接收连续的 RGB uint8 数组。OpenCV 图像先用 cv2.COLOR_BGR2RGB。本固件的 show 在竖屏时自动顺时针旋转，必须传满尺寸 800×480 的画布（数组形状 480,800,3）。要保持竖屏排版，显示前把绘制好的 480×800 图像逆时针旋转 90 度。应用将同一帧另存为 preview.jpg 供 screenshot 读取，无法捕获其他应用的 DRM 平面。
- 模型文件列入 assets，相对当前工作目录加载。固件基线 nncase 2.11.0，运行前核对 kmodel 的输入布局、尺寸和量化。硬件加速推理需按具体模型单独验证。
- C/C++ 在 x86_64 Linux 或 WSL 的 bash 中 source k230-pc/activate.sh。单文件项目由 upload 调 k230-cc 或 k230-c++。多文件用 CMake 配合 toolchain.cmake，app.json 删除 source 后把编译产物放在 entry。缺库时用 readelf -d 检查 NEEDED，按板端 sysroot 重新链接。不要在板上安装编译器。
