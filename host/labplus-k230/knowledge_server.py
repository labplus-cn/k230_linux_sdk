"""Read-only MCP stdio service. No USB access, commands or arbitrary paths."""
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
PAGES = {p.stem: p for p in (ROOT / 'knowledge').glob('*.md')}
EXAMPLES = {p.parent.name: p.parent for p in (ROOT / 'examples').glob('*/app.json')}


def answer(method, p):
    if method == 'initialize':
        v = p.get('protocolVersion')
        versions = ('2024-11-05', '2025-03-26', '2025-06-18', '2025-11-25')
        return dict(protocolVersion=v if v in versions else versions[-1], capabilities={'tools': {}},
                    serverInfo={'name': 'labplus-k230', 'version': '0.1.0'})
    if method == 'ping':
        return {}
    if method == 'tools/list':
        return {'tools': [dict(name=name, description=desc,
                         inputSchema={'type':'object','properties':{'id':{'type':'string','enum':sorted(src)}},
                                      'required':['id'], 'additionalProperties':False})
                          for name, desc, src in [('guide','Labplus 1956 硬件、应用、MQTT 和 USB 指南',PAGES),
                                                  ('example','1956 示例项目源码',EXAMPLES)]]}
    if method == 'tools/call':
        key = p.get('arguments', {}).get('id')
        if p['name'] == 'guide' and key in PAGES:
            content = PAGES[key].read_text(encoding='utf8')
        elif p['name'] == 'example' and key in EXAMPLES:
            content = '\n'.join(f.name + '\n' + f.read_text(encoding='utf8')
                                for f in sorted(EXAMPLES[key].iterdir())
                                if f.suffix in ('.py','.c','.cpp','.json','.txt') and not f.is_symlink())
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
