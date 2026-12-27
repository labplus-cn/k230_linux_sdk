import contextlib
import json
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import time
import unittest
from unittest.mock import patch
import zipfile

import flash
import k230
import knowledge_server as mcp
from board import manager as mgr


class Tools(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.d = Path(temp.name)
        self.proj = k230.HERE / 'examples'

    def test_unsafe(self):
        for path in ('/root/.profile','..','a/../../b',r'..\x','a//b','a;id'):
            with self.assertRaises(ValueError):
                mgr.relative(path)
        with self.assertRaises(ValueError):
            mgr.elf(Path(sys.executable).read_bytes()[:20])
        f = self.d/'bad.kapp'
        with zipfile.ZipFile(f,'w') as z:
            z.writestr('app.json', (self.proj/'hello/app.json').read_bytes())
            z.writestr('main.py','')
            z.writestr('../bad','')
        with self.assertRaises(ValueError):
            mgr.unpack(f, self.d)

    @unittest.skipUnless(sys.platform.startswith('linux'), 'Linux board supervisor')
    def test_deploy(self):
        script = self.d/'manager.py'
        script.write_text(Path(mgr.__file__).read_text().replace("Path('/data/apps')",f"Path({str(self.d / 'apps')!r})"))
        def cli(*args):
            return json.loads(sp.check_output([sys.executable, script, *args]))
        def upload(src):
            f = k230.package(src, self.d)
            with patch.object(mgr, 'ROOT', self.d/'apps'):
                mgr.ROOT.mkdir(exist_ok=True)
                with self.assertRaises(ValueError):
                    mgr.install(f, '0'*64)
                return mgr.install(f, f.stem)
        a = upload(self.proj/'hello')
        self.assertEqual(a, upload(self.proj/'hello'))
        cli('run','lp_hello')
        for _ in range(50):
            if not cli('status','lp_hello')['running']:
                break
            time.sleep(.05)
        self.assertIn('Hello from 1956',cli('logs','lp_hello'))
        src = self.d/'p'
        src.mkdir()
        (src/'app.json').write_bytes((self.proj/'hello/app.json').read_bytes())
        (src/'main.py').write_bytes((self.proj/'monitor/main.py').read_bytes())
        upload(src)
        cli('autostart','lp_hello','on')
        try:
            cli('boot')
            self.assertTrue(cli('status','lp_hello')['running'])
            with self.assertRaises(ValueError):
                upload(self.proj/'hello')
        finally:
            cli('stop','lp_hello')
        st = cli('rollback','lp_hello')
        self.assertEqual(a['current'], st['current'])
        self.assertFalse(st['autostart'])

    def test_mcp(self):
        for name, data in [('guide',mcp.PAGES),('example',mcp.EXAMPLES)]:
            for key in data:
                self.assertTrue(mcp.answer('tools/call',dict(name=name, arguments={'id':key}))['content'][0]['text'])
        self.assertTrue(mcp.answer('tools/call',dict(name='guide',arguments={'id':'../secret'}))['isError'])

    def test_advanced(self):
        for key in k230.catalog.ADVANCED:
            self.assertIn(key, mcp.PAGES)
            project = k230.catalog.scaffold(key, self.d/key)
            self.assertTrue((project/'build.sh').is_file())
            if key == 'yolo_ai_camera':
                self.assertTrue((project.parent/'face_ai_camera/scanout.c').is_file())
                self.assertTrue((project.parent/'tts_ai_camera/build.sh').is_file())
            with self.assertRaises(FileExistsError):
                k230.catalog.scaffold(key, self.d/key)
        def example(file):
            return mcp.answer('tools/call', dict(name='example', arguments={'id':'open_kws_ai_camera','file':file}))
        for f in ('main.cc', 'commands.h', 'build.sh'):
            self.assertIn(f, example('@list')['content'][0]['text'])
            self.assertTrue(example(f)['content'][0]['text'])
        self.assertTrue(example('../catalog.py')['isError'])

    def test_board_guard(self):
        for board in ('k230d-labplus-ai-camera_v4_sdcard', 'k230d-labplus-ai-camera_v4_emmc'):
            k230.catalog.check_board('lp_yolo_v4', board)
            with self.assertRaises(ValueError):
                k230.catalog.check_board('lp_face', board)
        with self.assertRaises(ValueError):
            k230.catalog.check_board('lp_open_v4', 'k230_canmv_labplus_1956')

    def test_disk_busy(self):
        lun = self.d/'lun'
        lun.write_text(mgr.PART)
        with patch.object(mgr,'LUN',lun), patch.object(sp,'run') as run:
            with self.assertRaises(ValueError):
                mgr.disk('app.kapp','')
            run.assert_not_called()

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux /proc/mounts")
    def test_disk_failure_returns_lun(self):
        lun = self.d/'lun'
        lun.touch()
        with patch.object(mgr,'LUN',lun), patch.object(sp,'run') as run, \
             patch.object(mgr,'install',side_effect=ValueError('corrupt')), \
             patch.object(mgr.tempfile, 'TemporaryDirectory', return_value=contextlib.nullcontext(str(self.d))):
            with self.assertRaisesRegex(ValueError, 'corrupt'):
                mgr.disk('app.kapp', 'test')
            self.assertEqual(run.call_args_list[0].args[0][4], 'ro,nodev,noexec,nosuid')
            self.assertEqual(run.call_args_list[-1].args[0][0], 'umount')
            self.assertEqual(lun.read_text().strip(), mgr.PART)

    def test_portable_package(self):
        a = k230.package(self.proj / 'camera', self.d)
        b = k230.package(self.proj / 'camera', self.d / 'new')
        self.assertEqual(a.stem, b.stem)
        self.assertEqual(a.stem, mgr.digest(a))
        self.assertEqual(mgr.unpack(b, self.d / 'app'), 'lp_camera')

    def test_plugin(self):
        dst = self.d / 'plugin space'
        sp.check_output([sys.executable, k230.HERE / 'install.py', dst])
        for config in ('mcp.json', '.mcp.json', 'workbuddy.json'):
            server = json.loads((dst / config).read_text(encoding='utf8'))['mcpServers']['labplus-k230']
            requests = [('initialize', {}), ('tools/list', {}),
                        ('tools/call', {'name':'guide', 'arguments':{'id':'board'}}),
                        ('tools/call', {'name':'example', 'arguments':{'id':'camera'}})]
            payload = ''.join(json.dumps(dict(id=i, method=m, params=p, jsonrpc='2.0'))+'\n'
                              for i, (m,p) in enumerate(requests))
            lines = sp.check_output([server['command'], *server['args']], input=payload, text=True)
            responses = [json.loads(line)['result'] for line in lines.splitlines()]
            self.assertEqual(len(responses), 4)
            self.assertEqual(responses[0]['serverInfo']['version'], k230.catalog.VERSION)
            for tool in responses[1]['tools']:
                self.assertTrue(set(k230.catalog.ADVANCED) <= set(tool['inputSchema']['properties']['id']['enum']))
            self.assertIn('VideoCapture', str(responses[-1]))

    def test_ai_camera(self):
        from unittest.mock import Mock
        link = Mock()
        link.shell.return_value = 'CONF:k230d-labplus-ai-camera_v4_emmc'
        k230.transport.identify(link)
        self.assertEqual(mgr.usb_partition(link.shell.return_value), '/dev/mmcblk0p3')
        link.shell.return_value = 'CONF:k230d-labplus-ai-camera_v4_sdcard'
        k230.transport.identify(link)
        self.assertEqual(mgr.usb_partition(link.shell.return_value), '/dev/mmcblk1p3')
        link.shell.return_value += '-unknown'
        with self.assertRaises(ValueError):
            k230.transport.identify(link)
        info = dict(sha256='test', image='camera.img', medium='SDCARD')
        with patch.object(flash, 'inspect_image', return_value=info), patch.object(flash, 'devices') as devices:
            with self.assertRaisesRegex(ValueError, 'medium'):
                flash.write('camera.img','1-1','test',True)
            devices.assert_not_called()

    def test_flash_guards(self):
        f = self.d/'bad.img'
        f.write_bytes(b'x')
        with self.assertRaises(ValueError):
            flash.inspect_image(f)
        with patch.object(flash,'inspect_image',return_value={'sha256':'ok','image':'firmware.img','medium':'EMMC'}), \
             patch.object(flash,'devices',return_value=[{'port_path':'1-1'}]):
            for port,key,confirm in [('1-1','ok',False),('2-1','ok',True),('1-1','wrong',True)]:
                with self.assertRaises(ValueError):
                    flash.write(f,port,key,confirm)


if __name__ == '__main__':
    unittest.main()
