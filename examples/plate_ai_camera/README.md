# AI Camera V4 横屏车牌识别

适用于 K230D Labplus AI Camera V4，实测为 8 GB eMMC 版，BF3238 和 552×368 横屏。应用名为 `lp_plate_v4`。使用 SDK 的 LPD_640 检测车牌，校正候选区域并转灰度，交给 licence_reco 识别。LVGL 叠加显示结果。默认按常见内地单行车牌格式筛选，包括七位普通号牌和八位新能源号牌。特殊号牌、双层牌及境外车牌未适配。

## 操作

| 操作 | 效果 |
| --- | --- |
| 独立键 IO10 | 切换内置样图和实时摄像头 |
| 按下拨轮 IO12 | 暂停或继续实时画面 |
| 左拨 IO1、右拨 IO7 | 检测到多块车牌时，按画面从左到右的顺序循环选择 |

启动时松开拨轮。把车牌完整放在画面中部，尽量正对镜头并避开反光。自动模式先读最大框，格式不符时尝试四角透视校正，并在必要时检查最多三个其他框。左右拨动可手动锁定目标，跟踪丢失后恢复自动选择。黄色文字显示尚未确认的候选，底栏显示字符数。比如只读到六位时会提示非标准位数，不自动补齐。超过八位仅提示字符过多。同一目标最近五帧中至少三帧读到完全相同且格式合规的号码才变绿。绿色表示多帧一致，仍可能误读。内置样图预期为 **粤BD01940**。独立键可随时回到实时画面。暂停只冻结显示，摄像头仍在工作。程序不保存实时画面或车牌号码，运行日志仅记录模式、帧率、数量和是否稳定。

## 构建和运行

在 SDK 根目录执行。依赖已构建的 V4 交叉工具链、SDK 的 ai_demo 源码与模型，以及相邻 face_ai_camera 目录中的 scanout.c。构建脚本会复制模型和样图。SD 卡版把 emmc 换成 sdcard。首次使用应用管理器时执行 setup。运行前先停止其他占用摄像头、KPU 或屏幕的程序。

    examples/plate_ai_camera/build.sh emmc
    python3 host/labplus-k230/k230.py setup
    python3 host/labplus-k230/k230.py upload examples/plate_ai_camera
    python3 host/labplus-k230/k230.py run lp_plate_v4
    python3 host/labplus-k230/k230.py logs lp_plate_v4

更新前先停止本应用。要切回已安装的人脸应用，执行

    python3 host/labplus-k230/k230.py stop lp_plate_v4
    python3 host/labplus-k230/k230.py run lp_face_v4

停用应用后，在板端对应版本目录执行 `./plate_v4 --test` 可运行离线测试。它会先用模拟字符串检查七位投票和六位候选，再用 KPU 连续识别 SDK 样图三次，检查结果，并检验空白帧是否清除号码。实车准确率受距离、角度、光线与运动模糊影响。
