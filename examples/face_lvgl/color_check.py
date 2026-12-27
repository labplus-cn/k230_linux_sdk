"""Run beside ui.so and panel.py with lp_face stopped. No frames saved."""
import ctypes as ct
import signal
import time
import cv2
from panel import Panel

p = Panel()
if p.lib.display_open():
    raise RuntimeError('DRM busy')
cap = cv2.VideoCapture(1,cv2.CAP_V4L2)
cap.set(cv2.CAP_PROP_FRAME_WIDTH,640)
cap.set(cv2.CAP_PROP_FRAME_HEIGHT,480)
fmt = int(cap.get(cv2.CAP_PROP_FOURCC)).to_bytes(4, 'little')
print('OpenCV default', fmt)
deadline = time.monotonic()+240
report = 0

def finish(*_):
    global deadline
    deadline = 0

signal.signal(signal.SIGTERM, finish)
signal.signal(signal.SIGINT, finish)
try:
    while time.monotonic()<deadline:
        ok, frame = cap.read()
        if not ok:
            break
        if fmt == b'BGR3':  # Original 1956 firmware only
            p.preview(frame)
        elif fmt == b'RGB3':
            cv2.resize(frame,(448,336),dst=p.frame)
        else:
            raise RuntimeError('unexpected camera format: %r' % fmt)
        b,g,r = (int(x) for x in p.frame[132:204,188:260].mean(axis=(0,1)))
        cv2.rectangle(p.frame,(187,131),(261,205),(255,255,255),2)
        for i,color in enumerate(((0,0,255),(0,255,0),(255,0,0))):
            x=10+i*144
            p.frame[8:84,x:x+138]=color
            cv2.putText(p.frame,'RGB'[i],(x+55,62),cv2.FONT_HERSHEY_SIMPLEX,1.3,(255,255,255),3)
        p.draw('COLOR TEST    /    1956','左红     中绿     右蓝',
               '请将红色物体对准中间白框',0,0,0x57e7c2,'结束测试')
        rgb = cv2.cvtColor(p.screen,cv2.COLOR_BGR2RGB)
        if p.lib.present(ct.c_void_p(rgb.ctypes.data)):
            raise RuntimeError('display failed')
        if time.monotonic() >= report:
            report=time.monotonic()+.5
            print('center BGR', b,g,r, 'LCD left/right',rgb[105,40].tolist(),rgb[105,330].tolist())
        if p.poll():
            break
finally:
    cap.release()
    p.lib.display_close()
