"""Build a bilingual table in exactly the SDK model's class order."""
from pathlib import Path
import array
import json
import re
import subprocess
import sys
import wave

header, speaker, data = sys.argv[1:]
zh = Path('labels.txt').read_text().split()
en = re.findall(r'"([^"]+)"', re.search(r'classes\s*\{([^}]+)\}', Path(header).read_text()).group(1))
assert len(zh) == len(en) == 80 and en[67] == 'cell phone'
Path('.obj/labels.h').write_text('static const char *labels[][2]={\n' +
    ''.join('{"%s","%s"},\n' % pair for pair in zip(zh,en)) + '};\n')
sounds = []
Path('voice').mkdir(exist_ok=True)
for index, name in enumerate(zh):
    path = f'voice/{index}.wav'
    sounds.append(path)
    subprocess.run([speaker,'--path='+data,'-v','cmn','-s','145','-a','70',
                    '-w','.obj/word.wav',name], check=True)
    with wave.open('.obj/word.wav') as src, wave.open(path,'wb') as dst:
        assert src.getsampwidth()==2 and src.getnchannels()==1
        dst.setparams(src.getparams())
        pcm = array.array('h',src.readframes(src.getnframes()))
        gain = 24500 / max(map(abs,pcm))
        dst.writeframes(bytes(src.getframerate()//10*2)+array.array('h',(int(x*gain) for x in pcm)).tobytes())
manifest = dict(name='lp_yolo_v4', runtime='native', entry='yolo_v4',
                assets=['yolov8n_320.kmodel','bus.jpg']+sounds)
Path('app.json').write_text(json.dumps(manifest,indent=2)+'\n')
