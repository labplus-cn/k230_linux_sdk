"""Source inventory shared by the SDK, offline archive and installed plugin."""
from pathlib import Path
import shutil
import json

VERSION = '0.2.0'
ROOT = Path(__file__).resolve().parent
ADVANCED = ('face_lvgl', 'mp3_lvgl', 'face_ai_camera', 'plate_ai_camera',
            'ocr_ai_camera', 'tts_ai_camera', 'kws_ai_camera',
            'open_kws_ai_camera', 'yolo_ai_camera')
EXAMPLES = {p.parent.name: p.parent for p in (ROOT / 'examples').glob('*/app.json')
            if not p.is_symlink() and not p.parent.is_symlink()}
for key in ADVANCED:
    if key not in EXAMPLES and ROOT.parent.name == 'host':
        EXAMPLES[key] = ROOT.parents[1] / 'examples' / key


def sources(key):
    folder = EXAMPLES[key]
    if folder.is_symlink() or not (folder / 'app.json').is_file():
        raise ValueError('missing example ' + key)
    for f in sorted(folder.iterdir()):
        if f.is_symlink() or not f.is_file():
            continue
        if f.suffix in ('.py', '.cc', '.cpp', '.c', '.h', '.sh', '.md', '.json', '.txt'):
            yield f


def scaffold(key, dst):
    """Copy an editable example and sibling sources, never replacing user files."""
    projects = [key]
    if key in ADVANCED and key not in ('face_lvgl', 'mp3_lvgl', 'face_ai_camera', 'tts_ai_camera'):
        projects.append('face_ai_camera')
    if key == 'yolo_ai_camera':
        projects.append('tts_ai_camera')
    dst.mkdir(parents=True, exist_ok=False)
    for project in projects:
        folder = dst / project
        folder.mkdir()
        for f in sources(project):
            shutil.copyfile(f, folder / f.name)
            if f.suffix == '.sh':
                (folder / f.name).chmod(0o755)
    return dst / key


def check_board(app, board):
    """Prevent cross-family uploads for known example application IDs."""
    for key in (*ADVANCED, 'ai_camera_v4', 'mqtt_panel'):
        if json.loads((EXAMPLES[key] / 'app.json').read_text(encoding='utf8'))['name'] == app:
            if key.endswith('_ai_camera') or key == 'ai_camera_v4':
                supported = ('k230d-labplus-ai-camera_v4_emmc', 'k230d-labplus-ai-camera_v4_sdcard')
            else:
                supported = ('k230_canmv_labplus_1956',)
            if board not in supported:
                raise ValueError(f'{app} requires {" or ".join(supported)}, connected {board}')
            return
