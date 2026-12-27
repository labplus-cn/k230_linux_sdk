"""Read-only MCP stdio service. No USB access, commands or arbitrary paths."""
import json
from catalog import ROOT, VERSION, EXAMPLES, ADVANCED, sources
import sys

PAGES = {p.stem: p for p in (ROOT / 'knowledge').glob('*.md')}
PAGES.update({key: EXAMPLES[key] / 'README.md' for key in ADVANCED})


def answer(method, p):
    if method == 'initialize':
        v = p.get('protocolVersion')
        versions = ('2024-11-05', '2025-03-26', '2025-06-18', '2025-11-25')
        return dict(protocolVersion=v if v in versions else versions[-1], capabilities={'tools': {}},
                    serverInfo={'name': 'labplus-k230', 'version': VERSION})
    if method == 'ping':
        return {}
    if method == 'tools/list':
        tools = [dict(name=name, description=desc,
                         inputSchema={'type':'object','properties':{'id':{'type':'string','enum':sorted(src)}},
                                      'required':['id'], 'additionalProperties':False})
                          for name, desc, src in [('guide','Labplus 1956 和 AI Camera V4 硬件、AI 模型、语音、视觉、音频、MQTT、USB 和示例指南',PAGES),
                                                  ('example','Labplus K230 示例源码，可用 file 选单个文件，@list 列目录',EXAMPLES)]]
        tools[1]['inputSchema']['properties']['file'] = {'type': 'string'}
        return {'tools': tools}
    if method == 'tools/call':
        key = p.get('arguments', {}).get('id')
        if p['name'] == 'guide' and key in PAGES and not PAGES[key].is_symlink():
            content = PAGES[key].read_text(encoding='utf8')
        elif p['name'] == 'example' and key in EXAMPLES:
            files = {f.name: f for f in sources(key)}
            filename = p['arguments'].get('file')
            if filename == '@list':
                content = '\n'.join(files)
            elif filename is None:
                content = '\n'.join(n + '\n' + f.read_text(encoding='utf8') for n, f in files.items())
            elif filename in files:
                content = files[filename].read_text(encoding='utf8')
            else:
                return {'isError': True, 'content': [{'type':'text','text':'unknown file'}]}
        else:
            return {'isError':True, 'content':[{'type':'text','text':'unknown topic'}]}
        return {'content':[{'type':'text','text':content}]}
    raise KeyError(method)


def respond(line):
    msg = {'jsonrpc':'2.0','id':None}
    try:
        req = json.loads(line)
        if 'id' not in req:
            return
        msg['id'] = req['id']
        msg['result'] = answer(req['method'], req.get('params', {}))
    except json.JSONDecodeError:
        msg['error'] = dict(code=-32700, message='Parse error')
    except KeyError:
        msg['error'] = dict(code=-32601, message='Method not found')
    except (ValueError, TypeError, AttributeError, OSError):
        msg['error'] = dict(code=-32602, message='Invalid parameters')
    return msg


if __name__ == '__main__':
    for line in sys.stdin.buffer:
        result = respond(line)
        if result:
            print(json.dumps(result), flush=True)
