"""Bounded restart after an unresponsive hardware call, never after a user stop."""
import os
import select
import signal
from led import Indicator, p2
import subprocess
import sys
import time

stopping = False


def stop(*_):
    global stopping
    stopping = True


def supervise(command):
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    for attempt in range(3):
        if stopping:
            return 0
        read_fd, write_fd = os.pipe()
        try:
            with p2() as line:
                led = Indicator(line)
                env = dict(os.environ, LP_MATCH_FD=str(write_fd))
                with subprocess.Popen(command, pass_fds=(write_fd,), env=env) as child:
                    try:
                        while child.poll() is None and not stopping:
                            ready = select.select([read_fd], [], [], led.timeout())[0]
                            match = os.read(read_fd, 1)[0] if ready else None
                            led.update(match, time.monotonic())
                    finally:
                        line.write(False)
                        if child.poll() is None:
                            child.terminate()
                            try:
                                child.wait(1)
                            except subprocess.TimeoutExpired:
                                child.kill()
                    code = child.returncode
        finally:
            os.close(read_fd)
            os.close(write_fd)
        if stopping:
            return 0
        if code != -signal.SIGALRM:
            return code
        if attempt < 2:
            print('No display progress for 12s, restarting camera and KPU',flush=True)
            time.sleep(.6)
    return 1


if __name__ == '__main__':
    sys.exit(supervise([sys.executable, '-Bu', 'main.py']))
