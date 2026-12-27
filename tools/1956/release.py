"""Package the local Windows/Linux plugin, including pre-downloaded offline wheels."""
from pathlib import Path
import argparse
import sys
import gzip
import hashlib
import shutil
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument('--plugin-only', type=Path, metavar='ZIP', help='build standalone plugin without touching firmware bundles')
parser.add_argument('--wheels', type=Path)
args = parser.parse_args()
out = Path('output/1956-development')
sdk = Path('host/labplus-k230')
images = Path('output/k230_canmv_labplus_1956_defconfig/images')
sys.path.insert(0, str(sdk.resolve()))
from catalog import ADVANCED, sources
archive = args.plugin_only or out/'labplus-k230.zip'
archive.parent.mkdir(parents=True, exist_ok=True)
wheels = sorted((args.wheels or out/'wheels').glob('*.whl'))
for pattern in ['k230_flash-1.4.0-', 'pyserial-', 'win_amd64', 'manylinux', 'pyusb-', 'loguru-']:
    if not any(pattern in p.name for p in wheels):
        raise SystemExit('missing wheel ' + pattern)
with zipfile.ZipFile(archive.with_suffix('.part'), 'w', zipfile.ZIP_DEFLATED) as z:
    for p in sorted(sdk.rglob('*')):
        rel = p.relative_to(sdk)
        if not p.is_file() or p.is_symlink() or '__pycache__' in rel.parts:
            continue
        if len(rel.parts) == 1:
            if p.suffix not in ('.py','.md','.txt'):
                continue
        elif rel.parts[0] not in ('skills','examples','knowledge','pc','tests','board'):
            continue
        if 'build' not in rel.parts and p.suffix not in ('.pyc', '.kapp'):
            z.write(p, Path(sdk.name)/rel)
    for key in ADVANCED:
        for f in sources(key):
            z.write(f, Path(sdk.name)/'examples'/key/f.name)
    for f in wheels:
        z.write(f, Path(sdk.name)/'wheels'/f.name)
archive.with_suffix('.part').replace(archive)
if args.plugin_only:
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive)
    sys.exit(0)
shutil.copyfile('tools/1956/README.md', out/'FIRMWARE.md')
shutil.copyfile(sdk/'README.md', out/'APPLICATIONS.md')
img = images/'sysimage-sdcard.img'
compressed = out/'sysimage-sdcard.img.gz'
with gzip.open(images/compressed.name, 'rb') as src, img.open('rb') as raw:
    checksum = hashlib.file_digest(src, 'sha256').hexdigest()
    if checksum != hashlib.file_digest(raw, 'sha256').hexdigest():
        raise SystemExit('stale compressed image')
shutil.copyfile(images/compressed.name, compressed)
(out/'IMAGE.sha256').write_text(f'{checksum}  {img.name}\n')
files = ['firmware-source.tar.gz','downloads.tar','firmware-compiler.tar.gz',
         'k230-pc-linux-x86_64.tar.gz', archive.name, compressed.name, 'IMAGE.sha256',
         'FIRMWARE.md','APPLICATIONS.md']
with (out/'SHA256SUMS.part').open('w') as sums:
    for name in files:
        with (out/name).open('rb') as f:
            print(hashlib.file_digest(f, 'sha256').hexdigest(), ' ' + name, file=sums)
(out/'SHA256SUMS.part').replace(out/'SHA256SUMS')
