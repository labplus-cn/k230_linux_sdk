# 1956 触屏人脸识别示例

适用于本项目的 Linux eMMC 固件、CHSC 触摸屏、480×800 DSI 和 BF3238。PC 端用配套交叉工具链编译 LVGL 界面，板上运行 Python、OpenCV 和两个 KPU 模型。默认不自动启动。

## 直接在屏幕操作

1. 在画面中保持一人正脸，点击「人脸录入」。请取得本人同意。尽量光线均匀，摘下遮挡物。
2. 约两秒后采集。正视镜头，进度到 5 / 5 后画面会冻结。若提示「请靠近摄像头」「请正视摄像头」或「请一人入镜」，调整位置后再试。
3. 看清编号和画面，点击「确认保存」。点击「取消」或等 20 秒放弃。采集页 45 秒超时，重复录入会提示已有编号。
4. 返回实时画面，连续三次判定后显示匹配编号或未匹配。点击「人脸库」用「下一位」浏览编号，选择「删除」后再次确认。最多 10 人，空缺编号会复用。
5. 仅在确认时把 512 维特征存到板端 /data/lp_face/templates-v1/idXX.f32。此目录独立于应用版本，重启或更新应用会保留。程序不保存摄像头照片。特征属于敏感数据，本示例以本机文件存储，未加密，能访问开发板 root 的人也能读取。请在测试结束后删除不需要的编号。

采用 5 点相似变换、112×112 三通道特征提取和归一化余弦相似度。显示值为 (1 + cos) × 50，阈值 75 仅供演示。无活体检测，照片也可能通过，不能用于门禁、支付或其他安全认证。

## BF3238 预览颜色

1956 新固件将 /dev/video1 的原生打包格式标为 RGB3，旧固件曾将同样的 RGB 字节误标为 BGR3。新固件上，Python 和 C++ 直接用 OpenCV 的 VideoCapture 默认转换即可得到 BGR。直接调用 V4L2 时，请用 V4L2_PIX_FMT_RGB24，按 RGB 读取并遵循 bytesperline。旧程序若硬编码 BGR3，需要切换格式。NV12 和 BG3P 不受影响。

本例为兼容旧版人脸特征，设置 CAP_PROP_CONVERT_RGB=0 取得原生 RGB，保留 v1 的模型输入。Panel.preview 仅将原生 RGB 缩放并转换为 LVGL 画布的 BGR 字节序，不要将这个函数再用在 OpenCV 默认转换后的 BGR 图像上。

测试时先停用 lp_face，在板端同一目录放入 color_check.py、panel.py 和 ui.so，执行 `python3 -B color_check.py`。新版应打印 OpenCV default b'RGB3'，测色页直接使用 OpenCV 默认帧。确认上方色块依次为红、绿、蓝，再检查白框中的红蓝实物。点「结束测试」或等 240 秒退出，然后重新启动应用。

## P2 识别指示灯

将高电平点亮的 LED 模块接到 PORT2 的 P2 信号（CN6 第 3 脚，GPIO48，/dev/gpiochip1 第 16 线）。请勿与 I²C0 或 UART4 同时使用。应用仅在引脚已复用为 GPIO 且空闲时请求输出，退出时写低并恢复原配置。

连续 3 帧匹配同一编号后亮 2 秒。持续匹配不续时。未匹配或离开至少 0.4 秒后再次识别，或者识别到另一编号，重新触发。两次亮灯之间至少熄灭 0.15 秒。计时由独立进程完成。录入、浏览和删除不触发。check_led.py 可在板端停止应用后用模拟特征验证两次脉冲，测试不访问正式人脸库。

## 部署和调试

在本目录运行。已提供 ui.so 与 face_recognition.kmodel 时可直接上传。首次使用应用管理器先执行 k230.py setup。将下列 CLI 路径替换为安装位置。运行前先停用其他摄像头或 LCD 应用。

    python3 /路径/k230.py upload .
    python3 /路径/k230.py run lp_face
    python3 /路径/k230.py status lp_face
    python3 /路径/k230.py logs lp_face
    python3 /路径/k230.py stop lp_face

更新前先 stop。只重启示例用 run 即可。运行时默认不写 preview.jpg。摄像头使用 /dev/video1，触摸使用 /dev/input/event0，LVGL 使用 480×800 竖屏原生画布，通过 DRM 双缓冲等待翻页完成，按行距写屏。

## 源码构建

在 x86_64 Linux 或 WSL 使用本 SDK 已编译的输出目录，运行 SDK_ROOT=/路径/k230_linux_sdk ./build.sh。也可激活配套 k230-pc 交叉工具链并准备好模型后执行 ./build.sh。板端依赖固件内置 /root/py_demo/ai/face_detect.py 与 /root/app/face_detect/face_detection_320.kmodel。识别模型来自配套 SDK 的 build/common/kmodel/ai_poc/kmodel/face_recognition.kmodel，打包对外分发前应核对 SDK 授权。

check_ui.py 是板端独立测试，需在测试目录另备 SDK 的 person.png 和 identification_card.png。它使用临时人脸库、模拟按键事件，保存测试界面截图，不操作正式库。请在正式程序停止后运行。示例和测试互斥使用 KPU，避免同时初始化两个推理会话。运行期间若连续 12 秒未完成画面刷新，runner.py 最多自动重试两次，不会写入尚未确认的特征。
