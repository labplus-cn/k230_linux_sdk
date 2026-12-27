"""Shared package checks and Linux application supervisor for Labplus K230 Linux boards."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess as sp
import sys
import tempfile
import time
import zipfile

ROOT = Path('/data/apps')
LIMIT = 128 * 1024**2
LOG = 512 * 1024
LUN = Path('/sys/kernel/config/usb_gadget/g1/functions/mass_storage.usb0/lun.0/file')
def usb_partition(release):
    if 'CONF:k230d-labplus-ai-camera_v4_sdcard' in release.splitlines():
        return '/dev/mmcblk1p3'
    return '/dev/mmcblk0p3'


_release = Path('/etc/version/release_version')
PART = usb_partition(_release.read_text() if _release.is_file() else '')


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def name(s):
    check(re.fullmatch('[A-Za-z][A-Za-z0-9_-]{0,39}', s), 'invalid application id')
    return s


def relative(s):
    check(len(s) < 200 and all(re.fullmatch('[A-Za-z0-9_][A-Za-z0-9_.-]*', x)
                               for x in s.split('/')), 'unsafe filename')
    return s


def manifest(m):
    name(m['name'])
    check(m['runtime'] in ('python', 'native'), 'runtime')
    files = [relative(m['entry'])] + [relative(f) for f in m.get('assets', [])]
    check(len(set(files)) == len(files) <= 256 and 'app.json' not in files, 'duplicate file')
    return files


def elf(header):
    check(header[:6] == b'\x7fELF\x02\x01' and header[18:20] == b'\xf3\0', 'need RV64 Linux ELF')


def unpack(src, dst):
    check(src.stat().st_size <= LIMIT + 1024**2, 'package too large')
    with zipfile.ZipFile(src) as z:
        check(len(z.infolist()) <= 257 and z.getinfo('app.json').file_size <= 16384
              and sum(i.file_size for i in z.infolist()) <= LIMIT, 'package limits')
        m = json.loads(z.read('app.json'))
        files = manifest(m) + ['app.json']
        check(sorted(z.namelist()) == sorted(files), 'package file list mismatch')
        for f in files:
            target = dst / f
            target.parent.mkdir(parents=True, exist_ok=True)
            with z.open(f) as inp, target.open('xb') as out:
                shutil.copyfileobj(inp, out)
        if m['runtime'] == 'native':
            with (dst / m['entry']).open('rb') as binary:
                elf(binary.read(20))
            (dst / m['entry']).chmod(0o755)
        return m['name']


def save(p, data):
    t = p.with_suffix('.tmp')
    t.write_text(json.dumps(data))
    t.replace(p)


def read(p):
    return json.loads(p.read_text()) if p.exists() else {}


def stamp(pid):
    try:
        fields = Path('/proc/%d/stat' % pid).read_text().rsplit(')', 1)[1].split()
        boot = Path('/proc/sys/kernel/random/boot_id').read_text().strip()
        return None if fields[0] == 'Z' else boot + ':' + fields[19]
    except OSError:
        return None


def alive(s):
    return bool(s.get('tick') and stamp(s['pid']) == s['tick'])


def status(app):
    s = read(app / 'state.json')
    return dict(s, running=alive(s), **read(app / 'version.json'),
                autostart=(app / 'autostart').exists(), name=app.name)


def idle(app):
    check(not status(app)['running'], 'stop the running application first')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def install(pkg, expected):
    with tempfile.TemporaryDirectory(dir=ROOT) as tmp:
        copy = Path(tmp) / 'in.zip'
        check(pkg.stat().st_size <= LIMIT + 1024**2, 'oversize')
        shutil.copyfile(pkg, copy)
        rev = digest(copy)
        check(rev == expected, 'SHA256 mismatch')
        stage = Path(tmp) / 'release'
        app = ROOT / unpack(copy, stage)
        idle(app)
        app.mkdir(exist_ok=True)
        v = read(app / 'version.json')
        if v.get('current') != rev:
            if not (app / rev).exists():
                stage.rename(app / rev)
            save(app / 'version.json', dict(current=rev, previous=v.get('current')))
            (app / 'autostart').unlink(missing_ok=True)
        return status(app)


def supervise(app):
    # Child has its own session. Only the matching supervisor receives stop.
    state = app / 'state.json'
    folder = current(app)
    m = read(folder / 'app.json')
    entry = str(folder / m['entry'])
    cmd = [sys.executable, '-Bu', entry] if m['runtime'] == 'python' else [entry]
    log = app / 'run.log'
    log.write_bytes(b'')
    (app / 'old.log').unlink(missing_ok=True)
    s = dict(pid=os.getpid(), tick=stamp(os.getpid()), started=time.time(), release=folder.name)
    stop = []
    signal.signal(signal.SIGTERM, lambda *_: stop.append(time.monotonic()))
    save(state, s)
    try:
        import select
        proc = sp.Popen(cmd, cwd=folder, stdout=sp.PIPE, stderr=sp.STDOUT, start_new_session=True)
        while proc.poll() is None:
            if stop:
                sig = signal.SIGKILL if time.monotonic() - stop[0] > 2 else signal.SIGTERM
                os.killpg(proc.pid, sig)
            if select.select([proc.stdout], [], [], .1)[0]:
                chunk = os.read(proc.stdout.fileno(), 16384)
                if chunk:
                    if log.stat().st_size >= LOG:
                        log.replace(app / 'old.log')
                    with log.open('ab') as out:
                        out.write(chunk)
                else:
                    time.sleep(.05)
        os.set_blocking(proc.stdout.fileno(), False)
        with log.open('ab') as out:
            out.write(proc.stdout.read(LOG) or b'')
        s['exit'] = proc.returncode
    except Exception as e:
        s['error'] = str(e)
        if 'proc' in locals() and proc.poll() is None:
            proc.kill()
            proc.wait()
    finally:
        s.pop('tick')
        save(state, s)


def current(app):
    return app / read(app / 'version.json')['current']


def start(app):
    idle(app)
    current(app)
    p = sp.Popen([sys.executable, __file__, '_supervise', app.name], stdin=sp.DEVNULL,
                 stdout=sp.DEVNULL, stderr=sp.DEVNULL, start_new_session=True)
    for _ in range(100):
        s = status(app)
        if s.get('pid') == p.pid:
            return s
        time.sleep(.03)
    raise RuntimeError('supervisor startup failed')


def disk(pkg, sha):
    check(LUN.read_text().strip() == '', 'eject the USB disk on PC first')
    check(PART not in Path('/proc/mounts').read_text(), 'partition already mounted')
    with tempfile.TemporaryDirectory(dir='/run') as tmp:
        try:
            sp.run(['mount', '-t', 'vfat', '-o', 'ro,nodev,noexec,nosuid', PART, tmp], check=True)
            try:
                return install(Path(tmp) / pkg, sha)
            finally:
                sp.run(['umount', tmp], check=True)
        finally:
            if PART not in Path('/proc/mounts').read_text() and not LUN.read_text().strip():
                LUN.write_text(PART + '\n')


def dispatch(cmd, key='', arg=''):
    if cmd in ('list', 'boot'):
        apps = sorted(p.parent for p in ROOT.glob('*/version.json'))
        if cmd == 'list':
            return [status(a) for a in apps]
        for a in apps:
            if (a / 'autostart').exists() and not status(a)['running']:
                start(a)
        return
    if cmd in ('upload', 'mtp', 'disk'):
        check(re.fullmatch('[a-f0-9]{64}', key), 'need package SHA256')
        pkg = key + '.kapp'
        if cmd == 'disk':
            return disk(pkg, key)
        return install(Path('/tmp' if cmd == 'upload' else '/root/share') / pkg, key)
    app = ROOT / name(key)
    check((app / 'version.json').exists(), 'unknown app')
    if cmd == 'run':
        return start(app)
    if cmd == 'stop':
        s = status(app)
        if alive(s):
            os.kill(s['pid'], signal.SIGTERM)
            for _ in range(60):
                time.sleep(.1)
                if not status(app)['running']:
                    break
            idle(app)
    elif cmd == 'rollback':
        idle(app)
        v = read(app / 'version.json')
        check(v.get('previous'), 'no previous release')
        save(app / 'version.json', dict(current=v['previous'], previous=v['current']))
        (app / 'autostart').unlink(missing_ok=True)
    elif cmd == 'autostart':
        check(arg in ('on', 'off'), 'on/off')
        flag = app / 'autostart'
        flag.touch() if arg == 'on' else flag.unlink(missing_ok=True)
    elif cmd == 'logs':
        return ''.join(p.read_bytes()[-8192:].decode(errors='replace')
                       for p in [app / 'old.log', app / 'run.log'] if p.exists())[-8192:]
    elif cmd == 'fetch':
        root = current(app)
        file = (root / relative(arg)).resolve()
        check(file.is_relative_to(root) and file.is_file(), 'file missing')
        return str(file)
    else:
        check(cmd == 'status', 'unknown command')
    return status(app)


if __name__ == '__main__':
    import fcntl
    ROOT.mkdir(parents=True, exist_ok=True)
    if sys.argv[1] == '_supervise':
        supervise(ROOT / name(sys.argv[2]))
    else:
        with (ROOT / '.lock').open('a') as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            print(json.dumps(dispatch(*sys.argv[1:])))
