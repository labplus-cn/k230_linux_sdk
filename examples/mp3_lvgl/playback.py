import ctypes as c
import os
import subprocess
import threading
import time

lib=c.CDLL('./deck.so')
ptr=c.c_void_p
lib.probe.argtypes=[c.c_char_p,c.POINTER(c.c_int)]
lib.probe.restype=c.c_longlong
lib.reader.argtypes=[c.c_char_p]
lib.reader.restype=ptr
lib.decode.argtypes=[ptr,ptr,c.c_longlong]
lib.release_reader.argtypes=[ptr]
lib.play_audio.argtypes=[ptr,c.c_int,c.c_int]
lib.open_audio.argtypes=[c.c_int,c.c_int]


class Player:
    def __init__(self):
        self.engine='FFmpeg'
        self.volume=10
        self.differential=False
        self.thread=None
        self.cancel=threading.Event()
        self.paused=self.done=False
        self.elapsed=self.duration=self.peak=self.rate=0
        self.error=''
        self.cache={}

    def stop(self):
        self.cancel.set()
        if self.thread:
            self.thread.join()
        self.thread=None
        self.paused=self.done=False
        self.peak=0

    def start(self,path,offset=0,paused=False):
        self.stop()
        self.cancel.clear()
        self.elapsed=offset
        self.duration=self.rate=0
        self.error=''
        self.paused=paused
        self.thread=threading.Thread(target=self.run,args=(path,offset),daemon=True)
        self.thread.start()

    def run(self,path,offset):
        proc=r=None
        opened=finished=False
        try:
            name=os.fsencode(path)
            st=path.stat()
            key=(name,st.st_size,st.st_mtime_ns)
            if key not in self.cache:
                rate=c.c_int()
                frames=lib.probe(name,c.byref(rate))
                if frames<=0 or rate.value<=0:
                    raise ValueError('invalid MP3')
                self.cache[key]=(frames,rate.value)
            frames,self.rate=self.cache[key]
            self.duration=frames/self.rate
            if self.cancel.is_set():
                return
            if self.engine=='FFmpeg':
                proc=subprocess.Popen(['ffmpeg','-nostdin','-v','error','-ss',str(offset),
                    '-i',str(path),'-map','0:a:0','-f','s16le','-ac','2','-ar',str(self.rate),
                    'pipe:1'],stdout=subprocess.PIPE)
            else:
                r=lib.reader(name)
                if not r:
                    raise OSError('reader')
            buf=c.create_string_buffer(4608)
            skip=int(offset*self.rate)
            played=0
            while not self.cancel.is_set():
                if self.paused:
                    self.peak=0
                    time.sleep(.03)
                    continue
                if proc:
                    n=proc.stdout.readinto(buf)//4
                else:
                    n=lib.decode(r,buf,skip)
                    skip=0
                if n<=0:
                    if n<0 or (proc and proc.wait()!=0) or not played:
                        raise ValueError('decode')
                    finished=True
                    break
                if not opened:
                    rc=lib.open_audio(self.rate,self.differential)
                    if rc<0: raise OSError('ALSA open %d'%rc)
                    opened=True
                self.peak=lib.play_audio(buf,n,self.volume)
                if self.peak<0: raise OSError('ALSA write %d'%self.peak)
                played+=n
                self.elapsed=offset+played/self.rate
        except Exception as exc:
            self.error='播放失败，请检查文件或声卡'
            print('playback error',exc)
        finally:
            if opened: lib.close_audio(int(finished))
            if r: lib.release_reader(r)
            if proc:
                if proc.poll() is None: proc.kill()
                proc.stdout.close()
                proc.wait()
            self.peak=0
            self.done=finished and not self.cancel.is_set()
