"""Labplus K230 host tool. Use python k230.py --help."""
import argparse
import json
from pathlib import Path
import secrets
import shlex
import subprocess as sp
import sys
import tempfile
import zipfile

from board.manager import check, digest, manifest, unpack
import catalog
import flash
import transport

HERE = Path(__file__).resolve().parent
MANAGER = '/opt/labplus/manager.py'


def package(folder, dest):
    folder = folder.resolve()
    m = json.loads((folder / 'app.json').read_text(encoding='utf-8'))
    files = manifest(m)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        pkg = tmp / 'app.zip'
        binary = None
        if 'source' in m:
            src = (folder / m['source']).resolve()
            check(m['runtime'] == 'native' and src.is_relative_to(folder)
                  and src.suffix in ('.c', '.cc', '.cpp'), 'invalid native source')
            binary = tmp / 'program'
            tool = 'k230-cc' if src.suffix == '.c' else 'k230-c++'
            sp.run([tool, '-O2', '-g', '-Wall', str(src), '-o', str(binary)], check=True)
        with zipfile.ZipFile(pkg, 'w', zipfile.ZIP_DEFLATED) as z:
            for f in ['app.json'] + files:
                path = (folder / f).resolve()
                check(path.is_relative_to(folder), 'asset outside project')
                data = (binary if binary and f == m['entry'] else path).read_bytes()
                z.writestr(zipfile.ZipInfo(f), data, compress_type=zipfile.ZIP_DEFLATED)
        unpack(pkg, tmp / 'check')
        key = digest(pkg)
        dest.mkdir(parents=True, exist_ok=True)
        target = dest / (key + '.kapp')
        if target.exists():
            check(digest(target) == key, 'existing file damaged')
        else:
            with target.open('xb') as out:
                out.write(pkg.read_bytes())
        return target


def setup(link):
    for src, dst in [('manager.py', MANAGER), ('S98labplus', '/etc/init.d/S98labplus')]:
        stage = '/tmp/lp-' + secrets.token_hex(12)
        source = HERE / 'board' / src
        if link.shell(f'if test -f {dst}; then sha256sum {dst}; fi').split()[:1] == [digest(source)]:
            continue
        link.push(source, stage)
        link.shell(f'mkdir -p /opt/labplus && cp {stage} {dst}.new && chmod 755 {dst}.new && '
                   f'mv {dst}.new {dst} && rm {stage}')
    return {'manager': MANAGER, 'installed': True}


def mqtt_options(sub):
    commands = sub.add_parser('mqtt', help='Labplus Mosquitto broker').add_subparsers(
        dest='action', required=True)
    for action in ('status', 'start', 'stop', 'restart'):
        commands.add_parser(action)
    account = commands.add_parser('set-user', help='create a user or change its password')
    account.add_argument('user')
    account.add_argument('--password-stdin', action='store_true')
    commands.add_parser('del-user').add_argument('user')
    commands.add_parser('port').add_argument('number', type=int)
    commands.add_parser('listen').add_argument('scope', choices=['local', 'lan'])
    commands.add_parser('autostart').add_argument('mode', choices=['on', 'off'])


def mqtt(link, a):
    args = ['/usr/bin/lp-mqtt', a.action]
    for key in ('user', 'scope', 'mode', 'number'):
        if hasattr(a, key):
            args.append(str(getattr(a, key)))
    command = shlex.join(args)
    if a.action != 'set-user':
        return json.loads(link.shell(command))

    # Never place the password in a shell command, argv, or the JSON response.
    if a.password_stdin:
        password = a.input_password
    else:
        import getpass
        password = getpass.getpass('MQTT password: ')
        check(password == getpass.getpass('Confirm password: '), 'password mismatch')
    check(len(password) >= 6 and len(password.encode()) <= 128 and not any(ch in password for ch in '\0\r\n'),
          'password must be at least 6 characters, at most 128 UTF-8 bytes without line breaks')
    remote = '/run/lp-mqtt-' + secrets.token_hex(16)
    link.shell('mkdir -m 700 ' + remote)
    try:
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / 'input'
            src.write_bytes(password.encode() + b'\n')
            link.push(src, remote + '/input')
        return json.loads(link.shell(command + ' < ' + remote + '/input'))
    finally:
        link.shell('rm -f ' + remote + '/input && rmdir ' + remote)


def main():
    parser = argparse.ArgumentParser()
    conn = parser.add_mutually_exclusive_group()
    conn.add_argument('--serial', help='ADB serial')
    conn.add_argument('--port', help='idle CDC getty, e.g. COM91')
    sub = parser.add_subparsers(dest='cmd', required=True)
    sub.add_parser('examples', help='list bundled projects')
    new = sub.add_parser('new', help='copy an example with sibling dependencies')
    new.add_argument('id', choices=sorted(catalog.EXAMPLES))
    new.add_argument('destination', type=Path, help='new workspace')
    for cmd in ('devices', 'info', 'diagnose', 'setup', 'list', 'flash-devices', 'upgrade-mode'):
        sub.add_parser(cmd)
    sub.add_parser('inspect').add_argument('image', type=Path)
    f = sub.add_parser('flash', help='destructive, 1956 eMMC or AI Camera V4 SD/eMMC')
    f.add_argument('image', type=Path)
    f.add_argument('--medium', choices=['EMMC','SDCARD'], default='EMMC')
    f.add_argument('--port-path', required=True)
    f.add_argument('--sha256', required=True)
    f.add_argument('--confirm-erase', action='store_true', required=True)
    for c in ('pack', 'upload'):
        p = sub.add_parser(c)
        p.add_argument('project', type=Path)
        if c == 'pack':
            p.add_argument('output', type=Path)
    p = sub.add_parser('import')
    p.add_argument('via', choices=['mtp', 'disk'])
    p.add_argument('sha256')
    for c in ('run','stop','status','logs','rollback','autostart','fetch','screenshot'):
        p = sub.add_parser(c)
        p.add_argument('name')
        if c == 'autostart':
            p.add_argument('mode', choices=['on','off'])
        if c == 'fetch':
            p.add_argument('file')
        if c in ('fetch','screenshot'):
            p.add_argument('output', type=Path)
    mqtt_options(sub)
    a = parser.parse_args()
    cmd = a.cmd
    if cmd == 'examples':
        return sorted(catalog.EXAMPLES)
    if cmd == 'new':
        return str(catalog.scaffold(a.id, a.destination).resolve())
    if cmd == 'devices':
        return transport.devices()
    if cmd == 'flash-devices':
        return flash.devices()
    if cmd == 'flash':
        return flash.write(a.image, a.port_path, a.sha256, a.confirm_erase, a.medium)
    if cmd == 'inspect':
        return flash.inspect_image(a.image)
    if cmd == 'pack':
        f = package(a.project, a.output)
        return dict(package=str(f), sha256=f.stem)
    # Read redirected input before WSL launches Windows adb.exe, which can
    # consume inherited stdin even for a device query.
    if cmd == 'mqtt' and a.action == 'set-user' and a.password_stdin:
        a.input_password = sys.stdin.readline().rstrip('\r\n')
    link = transport.CDC(a.port) if a.port else transport.ADB(a.serial)

    def call(*args):
        return json.loads(link.shell(shlex.join(['python3', MANAGER, *args])))

    try:
        if cmd == 'mqtt':
            return mqtt(link, a)
        if cmd == 'setup':
            return setup(link)
        if cmd == 'info':
            return link.shell('uname -m; cat /etc/version/release_version; python3 -V; '
                              'sha256sum /boot/k.dtb; ls /dev/video*; df -h /; '
                              'cat /sys/class/udc/*/state')
        if cmd == 'diagnose':
            return link.shell(
                'g=/sys/kernel/config/usb_gadget/g1; '
                'uname -a; uptime; free; df -h /; '
                'cat "$g/idVendor" "$g/idProduct" "$g/UDC"; '
                'cat /sys/class/udc/*/state; ls -1 "$g/configs/c.1"; '
                'cat "$g/functions/mass_storage.usb0/lun.0/file" 2>/dev/null; '
                'grep mmcblk /proc/mounts; tail -20 /run/usb-gadget.log; '
                'dmesg | grep -iE "dwc2|disconnect|usb reset|udc|oom|bf3238|isp.*fail|mmc.*error" | tail -50')
        if cmd == 'upgrade-mode':
            link.shell('test -x /bin/reboot_to_upgrade || exit 1; lun=/sys/kernel/config/usb_gadget/g1/'
                       'functions/mass_storage.usb0/lun.0/file; '
                       'if test -e "$lun"; then f=$(cat "$lun") && test -z "$f" || { echo "eject first"; exit 1; }; fi')
            return link.shell('sync; (sleep 2; /bin/reboot_to_upgrade) </dev/null >/dev/null 2>&1 & :')
        if cmd == 'upload':
            catalog.check_board(json.loads((a.project / 'app.json').read_text(encoding='utf8'))['name'], link.board)
            with tempfile.TemporaryDirectory() as tmp:
                f = package(a.project, Path(tmp))
                dst = '/tmp/' + f.name
                link.push(f, dst)
                try:
                    return call('upload', f.stem)
                finally:
                    link.shell('rm -f ' + dst)
        if cmd == 'import':
            return call(a.via, a.sha256)
        if cmd in ('fetch','screenshot'):
            remote = call('fetch', a.name, getattr(a, 'file', 'preview.jpg'))
            check(not a.output.exists(), 'output exists')
            with tempfile.TemporaryDirectory(dir=a.output.resolve().parent) as tmp:
                stage = Path(tmp) / 'result'
                link.pull(shlex.quote(remote), stage)
                stage.rename(a.output)
            return str(a.output)
        if cmd == 'list':
            return call(cmd)
        return call(cmd, a.name, getattr(a, 'mode', ''))
    finally:
        link.close()


if __name__ == '__main__':
    try:
        result = main()
        print(result if isinstance(result, str) else json.dumps(result, indent=2))
    except Exception as e:
        sys.exit(str(e))
