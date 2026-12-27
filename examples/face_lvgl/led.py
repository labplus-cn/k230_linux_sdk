"""Labplus 1956 CN6 pin 3 (P2): GPIO48, active high."""
from contextlib import contextmanager
import time


@contextmanager
def p2():
    from k230 import iomux
    from periphery import GPIO
    if iomux.get_current_function(48) != 'alt0 (GPIO48)':
        raise RuntimeError('P2 is not in GPIO mode')
    original = iomux.read_pin(48)
    enabled = original | (1 << iomux.OE_SHIFT) | (1 << iomux.IE_SHIFT)
    line = GPIO('/dev/gpiochip1', 16, 'low', label='lp_face_P2')
    try:
        if original != enabled and not iomux.write_pin(48, enabled, confirm=False):
            raise RuntimeError('cannot enable P2 output')
        print('P2 GPIO48 ready, active high')
        yield line
    finally:
        try:
            line.write(False)
        finally:
            try:
                if original != enabled:
                    iomux.write_pin(48, original, confirm=False)
            finally:
                line.close()


class Indicator:
    def __init__(self, line):
        self.line = line
        self.current = self.latched = 0
        self.absent_since = None
        self.off_at = self.ready_at = 0.

    def update(self, match, now):
        if self.off_at and now >= self.off_at:
            self.line.write(False)
            print('P2 OFF %.3f' % now)
            self.off_at = 0.
            self.ready_at = now + .15
        if match is not None:
            self.current = match
        if not self.current:
            if self.absent_since is None:
                self.absent_since = now
            if now - self.absent_since >= .4:
                self.latched = 0
            return
        self.absent_since = None
        if self.current != self.latched and not self.off_at and now >= self.ready_at:
            self.line.write(True)
            print('P2 ON %.3f' % now)
            self.off_at = now + 2.
            self.latched = self.current

    def timeout(self):
        if self.off_at:
            return min(.1, max(0., self.off_at-time.monotonic()))
        return .05
