import os
import signal
import time
import cv2
import numpy as np
import ctypes as ct
from vision import Vision
from panel import Panel
from controller import Controller, BLUE

running = True


def stop(*_):
    global running
    running = False


def display(panel):
    rgb = cv2.cvtColor(panel.screen, cv2.COLOR_BGR2RGB)
    result = panel.lib.present(ct.c_void_p(rgb.ctypes.data))
    if result:
        raise RuntimeError('DRM flip error %d' % result)


def evaluate(faces):
    if not faces:
        return '等待人脸'
    if len(faces) > 1:
        return '请一人入镜'
    face = faces[0]
    x,y,w,h = face['box']
    if w < 76 or h < 86:
        return '请靠近摄像头'
    if x < 4 or y < 4 or x+w > 636 or y+h > 476:
        return '请移到画面中间'
    p = np.asarray(face['landmarks']).reshape(5,2)
    eyes = p[1,0]-p[0,0]
    if eyes < 22 or abs(p[1,1]-p[0,1]) > eyes*.35 or abs(p[2,0]-p[:2,0].mean()) > eyes*.32:
        return '请正视摄像头'
    return ''


def run():
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    signal.signal(signal.SIGALRM, signal.SIG_DFL)
    signal.alarm(12)
    event_fd = int(os.environ.get('LP_MATCH_FD', '-1'))
    previous_match = 0
    panel = Panel()
    control = Controller('/data/lp_face/templates-v1')
    if panel.lib.display_open():
        raise RuntimeError('Cannot open 480x800 DSI')
    cap = None
    try:
        print('LCD 480x800 LVGL + CHSC',len(control.bank),'templates')
        panel.draw('K230  /  NPU','正在启动','加载人脸模型',len(control.bank),20,BLUE,'请稍候')
        display(panel)
        vision = Vision()
        cap = cv2.VideoCapture(1,cv2.CAP_V4L2)
        cap.set(cv2.CAP_PROP_FRAME_WIDTH,640)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT,480)
        if not cap.isOpened():
            raise RuntimeError('BF3238 unavailable')
        # v1 templates were enrolled from the native RGB bytes. Keep those
        # bytes on both the original BGR3 build and corrected RGB3 firmware.
        fmt = int(cap.get(cv2.CAP_PROP_FOURCC)).to_bytes(4, 'little')
        if fmt not in (b'RGB3', b'BGR3') or not cap.set(cv2.CAP_PROP_CONVERT_RGB, 0):
            raise RuntimeError('BF3238 packed RGB unavailable: %r' % fmt)
        print('BF3238 native', fmt.decode())
        panel.poll()
        last, ticks, count = None, time.monotonic(), 0
        while running:
            ok, image = cap.read()
            if not ok or image.shape != (480,640,3):
                raise RuntimeError('expected BF3238 640x480')
            now = time.monotonic()
            control.handle(panel.poll(), now)
            if control.mode != 'confirm':
                faces = vision.detect(image)
                quality = evaluate(faces)
                feature = None
                if not quality and (control.mode == 'collect' and now >= control.next_sample
                                    or control.mode == 'live' and control.bank):
                    feature = vision.feature(image, faces[0])
                view = control.update(now,len(faces),quality,feature)
                panel.preview(image)
                for face in faces:
                    x,y,w,h = face['box']
                    cv2.rectangle(panel.frame, (x*7//10, y*7//10),
                                  ((x+w)*7//10, (y+h)*7//10), (194,231,87), 2)
            else:
                view = control.update(now,0,'',None)
            if event_fd >= 0 and control.matched_id != previous_match:
                previous_match = control.matched_id
                os.write(event_fd, bytes([previous_match]))
            if view != last:
                panel.draw(*view)
                if last is None or view[1] != last[1]:
                    print('UI',control.mode,view[1])
                last = view
            else:
                panel.lib.refresh()
            display(panel)
            signal.alarm(12)
            count += 1
            if now-ticks >= 10:
                print('LIVE %.1f fps, %d templates' % (count/(now-ticks),len(control.bank)))
                ticks,count = now,0
    finally:
        signal.alarm(0)
        if cap is not None:
            cap.release()
        panel.frame.fill(0)
        panel.draw('OFFLINE','已停止','摄像头已关闭',len(control.bank),0,BLUE,'退出')
        try:
            display(panel)
        finally:
            panel.lib.display_close()


if __name__ == '__main__':
    run()
