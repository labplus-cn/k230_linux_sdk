import ctypes as c
import os
import re
import signal
import struct
import time
import numpy as np
import library
from playback import Player,lib

EVENT=struct.Struct('llHHi')
running=True


def stop(*args):
    global running
    running=False


def clock(t):
    return '%02d:%02d' % divmod(int(t),60)


def title(path):
    return re.sub(r'^\d{1,3}[ ._-]+(?=\S)', '', path.stem)


class Deck:
    def __init__(self):
        self.audio=Player()
        self.files=[]
        self.index=self.page=0
        self.usb=False
        self.notice=''
        self.unmute=self.audio.volume
        self.x=self.y=self.down=0
        self.screen=np.zeros((800,480,3),np.uint8)
        if lib.open_ui(c.c_void_p(self.screen.ctypes.data)) or lib.build():
            raise RuntimeError('LVGL init failed')
        self.scan()

    def scan(self,release=False):
        self.audio.stop()
        self.audio.cache.clear()
        self.audio.elapsed=self.audio.duration=self.audio.rate=0
        self.audio.error=''
        self.notice=''
        try:
            if release:
                library.give_back()
            self.usb=not release and library.claim()
            if not self.usb:
                self.notice='请在电脑弹出 U 盘，再点读取 U 盘'
        except Exception as exc:
            print('USB error',exc)
            self.usb=library.mounted()
            self.notice='U 盘切换失败，请检查连接'
        self.files=library.songs(self.usb)
        self.index=self.page=0
        print('Library',len(self.files),'USB',self.usb)

    def play(self,index,offset=0,paused=False):
        self.index=index%len(self.files)
        self.page=self.index//2
        self.audio.start(self.files[self.index],offset,paused)
        print('Track',self.index+1,self.audio.engine,'offset',round(offset,1))

    def handle(self,id):
        a=self.audio
        if id in (1,15):
            active=a.thread and not a.error
            paused=a.paused
            a.stop()
            if id==1:
                a.engine='minimp3' if a.engine=='FFmpeg' else 'FFmpeg'
            else:
                a.differential=not a.differential
                print('Output', 'differential' if a.differential else 'right mix')
            if active: self.play(self.index,a.elapsed,paused)
        elif id==13 or id==14: self.scan(id==14)
        elif id in (6,7):
            a.volume=max(0,min(100,a.volume+(5 if id==7 else -5)))
        elif id==8:
            if a.volume: self.unmute,a.volume=a.volume,0
            else: a.volume=self.unmute
        elif not self.files: return
        elif id==2 and a.duration:
            self.play(self.index,max(0,min(.995,(self.x-24)/432))*a.duration,a.paused)
        elif id==3: self.play(self.index-1)
        elif id==5: self.play(self.index+1)
        elif id==4:
            if not a.thread or a.error: self.play(self.index)
            else: a.paused=not a.paused
        elif id in (9,10):
            self.page=(self.page+(1 if id==10 else -1))%((len(self.files)+1)//2)
        elif id in (11,12):
            target=self.page*2+id-11
            if target<len(self.files): self.play(target)

    def poll(self,fd):
        while True:
            try: data=os.read(fd,EVENT.size*64)
            except BlockingIOError: return
            if not data: raise IOError('touch disconnected')
            for _,_,kind,code,v in EVENT.iter_unpack(data):
                if kind==3 and code==0: self.x=v
                elif kind==3 and code==1: self.y=v
                elif kind==1 and code==330: self.down=v
                elif kind==0 and code==0:
                    action=lib.touch(self.x,self.y,self.down)
                    if action: self.handle(action)

    def draw(self):
        a=self.audio
        def put(id,s): lib.caption(id,s.encode('utf-8','replace'))
        playing=a.thread and not a.paused and not a.error
        put(1,a.engine)
        put(15,'双路反相' if a.differential else '右路混音')
        put(4,'暂停' if playing else '播放')
        put(8,'静音' if a.volume else '恢复')
        put(16,clock(a.elapsed)+'   /   '+clock(a.duration))
        put(17,title(self.files[self.index]) if self.files else '等待导入音乐')
        state='正在播放' if playing else ('已暂停' if a.paused else '准备就绪')
        info=state+'   /   '+('%.1f kHz'%(a.rate/1000) if a.rate else '点击右上角切换解码器')
        hint=self.notice if not a.thread and self.notice else info
        if not self.files and not self.notice: hint='请将 MP3 复制到 U 盘 Music 目录'
        put(18,a.error or hint)
        put(19,'音量    %d %%'%a.volume)
        put(20,('U 盘' if self.usb else 'Share')+'   /   %d 首     %d / %d'%(len(self.files),self.page+1,max(1,(len(self.files)+1)//2)))
        for j in range(2):
            i=2*self.page+j
            put(11+j,('%02d    %s'%(i+1,title(self.files[i]))) if i<len(self.files) else '')
        lib.draw(min(1000,int(a.elapsed*1000/(a.duration or 1))),max(0,a.peak),self.index-2*self.page if self.files else -1)

    def run(self):
        fd=os.open('/dev/input/event0',os.O_RDONLY|os.O_NONBLOCK)
        if lib.display_open(): raise RuntimeError('DRM busy')
        try:
            while running:
                self.poll(fd)
                if self.audio.done: self.play(self.index+1)
                self.draw()
                rgb=self.screen[:,:,::-1].copy()
                if lib.present(c.c_void_p(rgb.ctypes.data)): raise RuntimeError('DRM flip')
                time.sleep(.045)
        finally:
            os.close(fd)
            lib.display_close()


if __name__=='__main__':
    signal.signal(signal.SIGTERM,stop)
    signal.signal(signal.SIGINT,stop)
    deck=Deck()
    try: deck.run()
    finally:
        deck.audio.stop()
        if deck.usb: library.give_back()
