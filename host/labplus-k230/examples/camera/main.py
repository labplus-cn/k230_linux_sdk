import cv2
import os

camera = cv2.VideoCapture(1, cv2.CAP_V4L2)
try:
    camera.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
    camera.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
    for i in range(8):
        ok, frame = camera.read()
        if not ok:
            raise RuntimeError('BF3238 read failed')
    if not cv2.imwrite('next.jpg', frame):
        raise RuntimeError('JPEG write failed')
    os.replace('next.jpg', 'preview.jpg')
    print('BF3238', frame.shape, 'OpenCV', cv2.__version__)
finally:
    camera.release()
