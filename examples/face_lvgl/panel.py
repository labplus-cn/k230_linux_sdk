import ctypes as ct
import os
import struct
import cv2
import numpy as np

EVENT = struct.Struct('llHHi')


class Panel:
    def __init__(self):
        self.screen = np.zeros((800,480,3), np.uint8)
        self.frame = np.zeros((336,448,3), np.uint8)
        self.lib = ct.CDLL('./ui.so')
        self.lib.open_ui.argtypes = [ct.c_void_p, ct.c_void_p]
        self.lib.render.argtypes = [ct.c_char_p]*3 + [ct.c_int]*3 + [ct.c_char_p]*3
        self.lib.render.restype = None
        if self.lib.open_ui(self.screen.ctypes.data, self.frame.ctypes.data):
            raise RuntimeError('LVGL font initialization failed')
        self.x = self.y = self.down = 0
        self.fd = os.open('/dev/input/event0', os.O_RDONLY | os.O_NONBLOCK)

    def preview(self, camera_rgb):
        # Native BF3238 frames contain RGB bytes. LVGL RGB888 needs BGR in memory.
        # Keep the original frame untouched for the v1 recognition pipeline.
        cv2.resize(camera_rgb, (448, 336), dst=self.frame)
        cv2.cvtColor(self.frame, cv2.COLOR_RGB2BGR, dst=self.frame)

    def draw(self, state, title, hint, count, percent, color, a, b='', c=''):
        self.lib.render(state.encode(), title.encode(), hint.encode(), count, percent,
                        color, a.encode(), b.encode(), c.encode())

    def poll(self):
        action = 0
        while True:
            try:
                data = os.read(self.fd, EVENT.size*64)
            except BlockingIOError:
                return action
            if not data:
                raise RuntimeError('touch controller disconnected')
            for _, _, kind, code, value in EVENT.iter_unpack(data):
                if kind == 3 and code == 0:
                    self.x = value
                elif kind == 3 and code == 1:
                    self.y = value
                elif kind == 1 and code == 330:
                    self.down = value
                elif kind == 0 and code == 0:
                    tap = self.lib.touch(self.x, self.y, self.down)
                    action = action or tap
