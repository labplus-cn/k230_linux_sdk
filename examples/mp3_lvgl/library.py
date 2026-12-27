"""Ownership of the 1956 FAT partition is exclusive to the PC or the player."""
import os
from pathlib import Path
import subprocess

DISK = '/dev/mmcblk0p3'
LUN = Path('/sys/kernel/config/usb_gadget/g1/functions/mass_storage.usb0/lun.0/file')
ROOT = Path('/run/lp-music')
SHARE = Path('/root/share/Music')


def mounted():
    return any(line.split()[:2] == [DISK, str(ROOT)] for line in Path('/proc/mounts').read_text().splitlines())


def attached():
    states=[p.read_text().strip() for p in Path('/sys/class/udc').glob('*/state')]
    return not states or any(state!='not attached' for state in states)


def claim():
    if mounted():
        return True
    if not Path(DISK).is_block_device():
        return False
    if LUN.exists() and LUN.read_text().strip():
        if attached() or LUN.read_text().strip() != DISK:
            return False
        LUN.write_text('\n')
    ROOT.mkdir(exist_ok=True)
    subprocess.run(['mount','-t','vfat','-o','ro,nosuid,noexec,nodev,utf8',DISK,str(ROOT)],check=True)
    return True


def give_back():
    if mounted():
        subprocess.run(['umount',str(ROOT)],check=True)
    if LUN.exists() and not LUN.read_text().strip():
        LUN.write_text(DISK+'\n')


def songs(usb):
    paths=[]
    for root in ([ROOT] if usb else [])+[SHARE]:
        for folder,dirs,files in os.walk(root):
            dirs[:]=[d for d in dirs if not d.startswith(('.', '$')) and d!='System Volume Information']
            for f in files:
                p=Path(folder)/f
                if f.lower().endswith('.mp3') and not f.startswith('.') and not p.is_symlink() and p.is_file():
                    paths.append(p)
    return sorted(paths,key=lambda p:p.name.casefold())
