import base64
import hashlib
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess as sp
import time
from board.manager import check, digest


def execute(args, timeout=45):
    p = sp.run(args, capture_output=True, timeout=timeout)
    text = (p.stdout + p.stderr).decode(errors='replace').replace('\r', '')
    check(p.returncode == 0, text)
    return p.stdout.decode(errors='replace').replace('\r', '')


def adb():
    return os.getenv('ADB') or shutil.which('adb') or shutil.which('adb.exe') or 'adb'


def devices():
    return [x.split()[:2] for x in execute([adb(), 'devices']).splitlines()
            if '\t' in x]


def identify(link):
    lines = link.shell('cat /etc/version/release_version').splitlines()
    models = {x for x in lines if x.startswith('CONF:')}
    check(models in ({'CONF:k230_canmv_labplus_1956'},
                     {'CONF:k230d-labplus-ai-camera_v4_emmc'},
                     {'CONF:k230d-labplus-ai-camera_v4_sdcard'}), 'wrong board')
    link.board = next(iter(models))[5:]


class ADB:
    def __init__(self, serial):
        candidates = [s for s, state in devices() if state == 'device' and (not serial or s == serial)]
        check(len(candidates) == 1, 'connect exactly one matching board')
        self.cmd = [adb(), '-s', candidates[0]]
        identify(self)

    def shell(self, cmd):
        token = secrets.token_hex(12)
        out = execute(self.cmd + ['shell', f'( {cmd} ) 2>&1; r=$?; echo; echo {token}$r'])
        data, _, rc = out.rpartition(token)
        check(rc.strip() == '0', data or out)
        return data.rstrip('\n')

    def path(self, p):
        if os.name != 'nt' and self.cmd[0].lower().endswith('.exe'):
            return execute(['wslpath', '-w', str(p.resolve())]).strip()
        return str(p.resolve())

    def push(self, src, dst):
        execute(self.cmd + ['push', self.path(src), dst], 300)
        check(self.shell('sha256sum ' + dst).split()[0] == digest(src), 'push SHA mismatch')

    def pull(self, src, dst):
        execute(self.cmd + ['pull', src, self.path(dst)], 300)
        check(self.shell('sha256sum ' + src).split()[0] == digest(dst), 'pull SHA mismatch')

    def close(self):
        pass


class CDC:
    def __init__(self, port):
        import serial
        from serial.tools.list_ports import comports
        check(any(p.device == port and p.vid == 0x29f1 and p.pid in (0x106, 0x107, 0x108) for p in comports()),
              'expected Labplus K230 CDC port')
        self.io = serial.Serial(port, 115200, timeout=.08, write_timeout=10)
        self.login = False
        self.echo_changed = False
        try:
            # BusyBox init may still be respawning getty after the last CLI call.
            prompt = bytearray()
            for _ in range(4):
                self.io.write(b'\r')
                deadline = time.monotonic() + 1.25
                while time.monotonic() < deadline:
                    prompt.extend(self.io.read(self.io.in_waiting or 1))
                    if prompt.rstrip().endswith((b'login:', b'#', b'Password:')):
                        break
                if prompt.rstrip():
                    break
            if prompt.rstrip().endswith(b'login:'):
                self.login = True
                self.io.write(b'root\r')
                prompt.clear()
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline:
                    prompt.extend(self.io.read(self.io.in_waiting or 1))
                    if prompt.rstrip().endswith((b'#', b'Password:', b'login:')):
                        break
            check(prompt.rstrip().endswith(b'#'), 'expected idle root shell')
            self.echo_changed = True
            self.shell('stty -echo')
            identify(self)
        except Exception:
            self.close()
            raise

    def shell(self, cmd):
        token = secrets.token_hex(12)
        self.io.reset_input_buffer()
        self.io.write(("echo " + token + "B; ( " + cmd + " ) 2>&1; r=$?; echo; echo " +
                       token + "E$r\r").encode())
        end = time.monotonic() + 45
        buf = bytearray()
        while time.monotonic() < end:
            buf.extend(self.io.read(self.io.in_waiting or 1))
            if re.search(token.encode() + rb'E\d+\r*\n', buf[-50:]):
                data = buf.decode(errors='replace').replace('\r', '').rsplit(token + 'B\n', 1)[1]
                data, _, rc = data.rpartition(token + 'E')
                check(rc.splitlines()[0] == '0', data)
                return data.rstrip('\n')
        raise TimeoutError('CDC command timed out')

    def push(self, src, dst):
        # Short independent lines respect the Linux tty canonical line limit.
        check(src.stat().st_size <= 8*1024**2, 'use ADB or USB disk for >8 MiB')
        self.shell(': > ' + dst)
        with src.open('rb') as f:
            while chunk := f.read(1536):
                self.shell('echo ' + base64.b64encode(chunk).decode() + ' | base64 -d >> ' + dst)
        check(self.shell('sha256sum ' + dst).split()[0] == digest(src), 'CDC push mismatch')

    def pull(self, src, dst):
        check(int(self.shell('wc -c < ' + src).strip()) <= 8*1024**2, 'use ADB for >8 MiB')
        data = base64.b64decode(self.shell('base64 ' + src))
        check(self.shell('sha256sum ' + src).split()[0] == hashlib.sha256(data).hexdigest(),
              'CDC pull mismatch')
        dst.write_bytes(data)

    def close(self):
        if self.echo_changed:
            self.io.write(b'stty echo\r' + (b'exit\r' if self.login else b''))
        self.io.flush()
        time.sleep(.1)
        self.io.close()
