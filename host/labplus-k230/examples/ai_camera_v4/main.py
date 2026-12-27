"""Preview BF3238 on the V4 portrait panel without a touchscreen."""
import os
import signal

import cv2
import k230_display as lcd

running = True


def stop(*_):
    global running
    running = False


signal.signal(signal.SIGTERM, stop)
signal.signal(signal.SIGINT, stop)
cv2.setNumThreads(1)
camera = cv2.VideoCapture(1, cv2.CAP_V4L2)
try:
    if not camera.isOpened():
        raise RuntimeError('BF3238 /dev/video1 unavailable')
    camera.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
    camera.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
    if not lcd.init():
        raise RuntimeError('DRM unavailable')
    width, height = lcd.get_width(), lcd.get_height()
    if (width, height) != (368, 552):
        raise RuntimeError('Expected the AI Camera V4 368x552 LCD')
    print('BF3238 preview', width, height, flush=True)
    count = 0
    while running:
        ok, frame = camera.read()
        if not ok:
            raise RuntimeError('BF3238 read failed')
        count += 1
        if count == 8:
            if not cv2.imwrite('next.jpg', frame):
                raise RuntimeError('JPEG save failed')
            os.replace('next.jpg', 'preview.jpg')
        # Center-crop to the panel's aspect ratio. The SDK rotates clockwise.
        h, w = frame.shape[:2]
        cw, ch = min(w, h * height // width), min(h, w * width // height)
        x, y = (w - cw) // 2, (h - ch) // 2
        view = cv2.resize(frame[y:y+ch, x:x+cw], (height, width))
        lcd.show(cv2.cvtColor(view, cv2.COLOR_BGR2RGB))
finally:
    camera.release()
    lcd.deinit()
