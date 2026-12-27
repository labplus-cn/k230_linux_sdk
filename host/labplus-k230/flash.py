"""Labplus 1956 eMMC and AI Camera V4 SD/eMMC image checks, before handing off to Kendryte k230-flash."""
import sys
from pathlib import Path
import struct
import zlib
from board.manager import check, digest


def inspect_image(path):
    mib = 1024**2
    size = path.stat().st_size
    check(path.suffix == '.img' and 128*mib < size <= 2176*mib, 'expected raw Labplus .img')
    with path.open('rb') as f:
        sector = f.read(512)
        check(sector[510:] == b'\x55\xaa', 'MBR missing')
        for i, expected in enumerate([(131,8192,163840), (131,262144,4194304),
                                      (12,4456448,10813440), (0,0,0)]):
            check(struct.unpack_from('<B3xII', sector, 450 + 16*i) == expected,
                  'unexpected partition layout')
        boot_devices = []
        for offset in (0x300000, 0x320000):
            f.seek(offset)
            env = f.read(8192)
            boot_devices.append([x for x in env[4:].split(b"\0") if x.startswith(b"mmc_boot_dev_num=")])
            check(zlib.crc32(env[4:]) == int.from_bytes(env[:4], 'little')
                  and b'bootcmd=run blinux;' in env, 'invalid U-Boot environment')
        for offset in (4, 128):
            f.seek(offset*mib+1024+56)
            check(f.read(2) == b'\x53\xef', 'ext filesystem missing')
        f.seek(128*mib + 1024)
        sb = f.read(1024)
        blocks = struct.unpack_from('<I', sb, 4)[0]
        block_size = 1024 << min(7, struct.unpack_from('<I', sb, 24)[0])
        check(blocks and 128*mib + blocks*block_size <= size, 'truncated root filesystem')
        f.seek(4*mib)
        boot = f.read(80*mib)
        targets = {b'k230-canmv-labplus-1956-lcd.dtb': 'EMMC',
                   b'k230d-labplus-ai-camera_v4_sdcard.dtb': 'SDCARD',
                   b'k230d-labplus-ai-camera_v4_emmc.dtb': 'EMMC'}
        matches = [name for name in targets if name in boot]
        check(len(matches) == 1, 'unrecognized or ambiguous Labplus boot partition')
        name = matches[0]
        medium = targets[name]
        if name.startswith(b'k230d-'):
            expected = b'mmc_boot_dev_num=' + (b'0' if medium == 'EMMC' else b'1')
            check(boot_devices == [[expected], [expected]], 'wrong boot device for AI Camera')
    return dict(image=str(path.resolve()), bytes=size, sha256=digest(path),
                medium=medium, board=name.decode()[:-4])


def devices():
    if sys.platform.startswith('linux') and not Path('/dev/bus/usb').exists():
        print('USB bus unavailable. In WSL attach BootROM or use Windows Python.', file=sys.stderr)
        return []
    import libusb_package
    import usb.backend.libusb1 as libusb
    # Initialize PyUSB's cached backend from the wheel when no system DLL exists.
    check(libusb.get_backend() or libusb_package.get_libusb1_backend(), 'libusb unavailable')
    from k230_flash.api import find_devices
    return find_devices()


def write(path, port, expected, confirm, medium='EMMC'):
    check(confirm and expected and port, 'need --port-path, --sha256 and --confirm-erase')
    info = inspect_image(path)
    check(expected == info['sha256'], 'image SHA256 mismatch')
    check(medium in ('EMMC','SDCARD') and info.get('medium') == medium,
          'image and --medium disagree, check board and storage')
    boards = devices()
    check(len(boards) == 1 and boards[0]['port_path'] == port, 'connect only the selected BootROM device')
    from k230_flash.main import main
    main(['-d', port, '-m', medium,
                    '--auto-reboot', '--log-level', 'INFO', '0x0', info['image']])
    return dict(info, reboot_requested=True)
