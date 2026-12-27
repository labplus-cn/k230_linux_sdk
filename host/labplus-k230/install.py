"""Prepare local plugin manifests without editing any client configuration."""
import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import sys
from catalog import EXAMPLES, VERSION, sources

src = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument('destination', type=Path, help='new permanent directory outside source')
dst = parser.parse_args().destination.expanduser().resolve()
if dst.is_relative_to(src):
    parser.error('choose a separate directory')
dst.mkdir(parents=True, exist_ok=False)
for name in ('board','skills','knowledge','pc'):
    shutil.copytree(src/name, dst/name, ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
for key in EXAMPLES:
    target = dst/'examples'/key
    target.mkdir(parents=True)
    for f in sources(key):
        shutil.copyfile(f, target/f.name)
        if f.suffix == '.sh':
            (target/f.name).chmod(0o755)
mqtt_ui = src/'examples/mqtt_panel/ui.so'
if mqtt_ui.is_file():
    shutil.copyfile(mqtt_ui, dst/'examples/mqtt_panel/ui.so')
for name in ('catalog.py','verify.py','transport.py','flash.py','k230.py','knowledge_server.py','README.md','requirements.txt'):
    shutil.copyfile(src/name, dst/name)


def save(name, data):
    path = dst / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding='utf8')


name = 'labplus-k230'
meta = dict(name=name, version=VERSION, description='Labplus K230 1956 and K230D AI Camera V4 Linux development',
            author={'name':'Labplus'})
save('plugin.json', dict(meta, extensions={'com.openai':{'requires_local_executor':True}}))
save('.agents/plugins/marketplace.json', dict(name=name, interface={'displayName':'Labplus K230'},
     plugins=[dict(name=name,source={'source':'local','path':'./'},category='Productivity',
                   policy={'installation':'AVAILABLE','authentication':'ON_INSTALL'})]))
save('.claude-plugin/plugin.json', meta)
save('.claude-plugin/marketplace.json', dict(name=name,owner=meta['author'],
     plugins=[dict(name=name, source='./', description=meta['description'])]))
for config in ('mcp.json','.mcp.json','workbuddy.json'):
    save(config, {'mcpServers':{name:{'type':'stdio', 'command':sys.executable,
                                     'args':[str(dst/'knowledge_server.py')]}}})
args = [sys.executable, str(dst/'k230.py')]
launch = ("& " + ' '.join("'" + s.replace("'", "''") + "'" for s in args)
          if os.name == 'nt' else shlex.join(args))
with (dst/'skills'/name/'SKILL.md').open('a', encoding='utf8') as f:
    f.write('\n本机 CLI 命令前缀\n\n    ' + launch + '\n')
shutil.make_archive(str(dst/'workbuddy-skill'), 'zip', dst/'skills', name)
print(dst)
