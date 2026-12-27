"""Board self-test using the SDK's test photos. No live enrollment or camera access."""
import cv2
import tempfile
import numpy as np
from panel import Panel
from controller import Controller
from vision import Vision, score


def read_test(path):
    im = cv2.imread(path)
    h,w = im.shape[:2]
    r = min(640/w,480/h)
    a,b = int(w*r), int(h*r)
    x,y = (640-a)//2,(480-b)//2
    frame = np.full((480,640,3),32,np.uint8)
    frame[y:y+b,x:x+a] = cv2.resize(im,(a,b))
    return frame


p = Panel()
v = Vision()


def tap(x):
    p.lib.touch(x,710,1)
    return p.lib.touch(x,710,0)


def draw(name, view):
    p.draw(*view)
    if name:
        cv2.imwrite(name+'.jpg',p.screen)


def vector(path):
    frame = read_test(path)
    faces = v.detect(frame)
    face = max(faces,key=lambda f:f['score'])
    feat = v.feature(frame,face)
    x,y,w,h = face['box']
    cv2.rectangle(frame,(x,y),(x+w,y+h),(194,231,87),2)
    cv2.resize(frame,(448,336),dst=p.frame)
    return feat


with tempfile.TemporaryDirectory() as root:
    c = Controller(root)
    guest = vector('/root/app/face_detect/test.jpg')
    other = vector('identification_card.png')
    person = vector('person.png')
    print('scores',score(person,other),score(person,guest))
    draw('start',c.update(0,1,'',None))
    c.handle(tap(120),0)
    assert c.mode == 'collect'
    c.update(2,2,'请一人入镜',None)
    assert not c.samples
    for i in range(5):
        view = c.update(3+i,1,'',person)
    draw('confirm',view)
    assert c.mode == 'confirm' and not Controller(root).bank
    c.handle(tap(320),8)
    assert c.mode == 'live' and not Controller(root).bank
    c.handle(1,10)
    for i in range(5):
        view = c.update(13+i,1,'',person)
    draw('',view)
    c.handle(tap(120),18)
    c = Controller(root)
    assert len(c.bank)==1
    for i in range(3):
        view = c.update(20+i,1,'',other)
    assert '已匹配' in view[1],view
    draw('matched',view)
    for i in range(3):
        view = c.update(23+i,1,'',guest)
    assert view[1]=='未匹配'
    draw('',view)
    c.handle(tap(330),26)
    draw('browse',c.update(27,0,'',None))
    c.handle(tap(230),28)
    draw('delete',c.update(29,0,'',None))
    assert c.mode=='delete'
    c.handle(tap(120),30)
    assert not Controller(root).bank
    print('Touch, cancel, save, reload, match, reject and delete OK')
