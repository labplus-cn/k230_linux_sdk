"""Check installed MCP endpoints. Board test is opt-in and uses a separate app."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from catalog import ADVANCED, ROOT, VERSION


def require(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def verify_server(config):
    server = json.loads((ROOT/config).read_text(encoding='utf8'))['mcpServers']['labplus-k230']
    requests = [('initialize', {}), ('tools/list', {})]
    for key in ADVANCED:
        for tool in ('guide', 'example'):
            requests.append(('tools/call', {'name': tool, 'arguments': {'id': key}}))
    data = ''.join(json.dumps(dict(id=i, method=m, params=p, jsonrpc='2.0')) + '\n'
                   for i, (m, p) in enumerate(requests))
    replies = subprocess.check_output([server['command'], *server['args']], input=data,
                                      text=True, timeout=30)
    results = [json.loads(line)['result'] for line in replies.splitlines()]
    require(results[0]['serverInfo']['version'] == VERSION, 'stale MCP server')
    require(len(results) == len(requests), 'missing MCP replies')
    for result in results[2:]:
        require(not result.get('isError') and result['content'][0]['text'], 'missing topic')
    print(config, VERSION, {t['name']:len(t['inputSchema']['properties']['id']['enum'])
                            for t in results[1]['tools']})


def cli(*args):
    return subprocess.check_output([sys.executable, ROOT/'k230.py', *args], text=True, timeout=90)


def verify_device():
    app = 'lp_plugin_check'
    with tempfile.TemporaryDirectory() as d:
        project = Path(d)
        (project/'app.json').write_text(json.dumps(dict(name=app, runtime='python', entry='main.py')))
        marker = 'Labplus test ' + VERSION
        (project/'main.py').write_text(f'print({marker!r})\n')
        sha = json.loads(cli('pack', project, project/'dist'))['sha256']
        for state in json.loads(cli('list')):
            if state['name'] == app:
                require(state['current'] == sha and not state['running'] and not state['autostart'],
                        'test app ID in use')
        require(json.loads(cli('upload', project))['current'] == sha, 'wrong upload')
        cli('run', app)
        for _ in range(10):
            state = json.loads(cli('status', app))
            if not state['running']:
                break
            time.sleep(.3)
        require(not state['running'] and state['release'] == sha and state.get('exit') == 0,
                'test app failed')
        require(marker in cli('logs', app), 'missing log')
        print(app, sha, 'exit 0, log OK')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--device', action='store_true', help='upload and run lp_plugin_check over ADB')
    args = parser.parse_args()
    for config in ('mcp.json', '.mcp.json', 'workbuddy.json'):
        verify_server(config)
    if args.device:
        verify_device()
