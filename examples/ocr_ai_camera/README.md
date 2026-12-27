# AI Camera V4 单行 OCR INT16

在 K230D Labplus AI Camera V4 8 GB eMMC 上使用 BF3238 和横屏 LVGL。将一行印刷文字横向放进绿色框内，左右拨动调整框高，尽量让文字铺满框。按下拨轮或独立键定格识别。定格时按拨轮恢复预览，独立键重试同一帧。

应用只加载 SDK 的 ocr_rec_int16.kmodel 和配套 dict_ocr.txt。取景框由用户定位，不启用整页检测或车牌格式筛选。没有文字时也可能输出错误字符。程序不保存画面和识别文字。为节省连续内存，定格时关闭摄像头，由子进程加载模型并返回识别结果，子进程退出后再恢复预览。若提示内存不足，请先关闭其他占用 KPU 和摄像头的应用。

使用已经构建的 SDK 和相邻 face_ai_camera 的 scanout.c。在项目根目录执行以下命令，部署前停止正在使用摄像头、屏幕或 KPU 的应用。

    examples/ocr_ai_camera/build.sh emmc
    python3 host/labplus-k230/k230.py upload examples/ocr_ai_camera
    python3 host/labplus-k230/k230.py run lp_ocr_v4
    python3 host/labplus-k230/k230.py logs lp_ocr_v4

停止应用后，在板端对应版本目录运行 ./ocr_v4 --test 可校验合成文字 K230。./ocr_v4 --camera-test 可执行两轮预览与定格识别，只记录推理状态、是否输出文字和耗时。
