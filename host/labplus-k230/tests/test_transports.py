"""Test actual shell framing and data movement with a local shell, no USB required."""
from pathlib import Path
import os
import subprocess as sp
import sys
import tempfile
import unittest
from unittest.mock import patch

from transport import ADB, CDC
import k230


@unittest.skipUnless(sys.platform.startswith('linux'), 'Linux pseudo terminal test')
class LocalLinks(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.src = self.dir / 'test.dat'
        self.src.write_bytes(os.urandom(4687))

    def exercise(self, link):
        dst = self.dir / 'out'
        remote = str(self.dir/'remote')
        link.push(self.src, remote)
        link.pull(remote, dst)
        self.assertEqual(self.src.read_bytes(), dst.read_bytes())
        self.assertEqual(link.shell('echo -n "sample"'), 'sample')
        with self.assertRaises(ValueError):
            link.shell('false')

    def test_adb(self):
        adb = self.dir / 'adb'
        adb.write_text('''#!/bin/sh
if [ "$1" = devices ]; then printf "List of devices attached\\nboard\\tdevice\\n"; exit; fi
shift 2
case "$1" in
  shell) case "$2" in *release_version*) echo "CONF:k230_canmv_labplus_1956";; esac
         cmd=$(printf '%s' "$2" | sed 's@cat /etc/version/release_version@echo CONF:k230_canmv_labplus_1956@')
         sh -c "$cmd";;
  push|pull) cp "$2" "$3";;
esac
''')
        adb.chmod(0o755)
        with patch.dict(os.environ, ADB=str(adb)):
            link = ADB('board')
            self.exercise(link)
            with self.assertRaises(ValueError):
                ADB('wrong')

    def test_serial(self):
        import pty
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        # Commands come in over the master, exactly as on the 1956 ttyGS0.
        p = sp.Popen(['sh'], stdin=slave, stdout=slave, stderr=slave, env=dict(os.environ,PS1=''))
        self.addCleanup(p.wait, 2)
        self.addCleanup(p.kill)
        link = CDC.__new__(CDC)
        class Terminal:
            def reset_input_buffer(self):
                pass

            def write(self, data):
                os.write(master, data)

            @property
            def in_waiting(self):
                return 0

            def read(self, size):
                import select
                if select.select([master], [], [], .1)[0]:
                    return os.read(master, 4096)
                return b''

        link.io = Terminal()
        link.shell('stty -echo')
        self.exercise(link)


class FlashIntegration(unittest.TestCase):
    def test_kendryte_cli(self):
        try:
            from k230_flash import main
        except ImportError:
            self.skipTest('k230-flash not installed')
        import flash
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)/'test.img'
            path.write_bytes(b'placeholder')
            info = dict(sha256='test', image=str(path), medium='EMMC')
            with patch.object(flash, 'devices',return_value=[dict(port_path='1-1')]), \
                 patch.object(flash, 'inspect_image',return_value=info), \
                 patch.object(main,'_setup_logging'), patch.object(main,'_wait_for_device_ready'), \
                 patch.object(main.api,'flash_addr_file_pairs') as writer:
                flash.write(path,'1-1','test',True)
                opts = writer.call_args.kwargs
                self.assertEqual(opts['port_path'],'1-1')
                self.assertTrue(opts['auto_reboot'])
                self.assertEqual(opts['addr_filename_pairs'][0][0],0)
                self.assertIn('EMMC',str(opts['media_type']).upper())
                info['medium'] = 'SDCARD'
                flash.write(path,'1-1','test',True,'SDCARD')
                self.assertIn('SDCARD',str(writer.call_args.kwargs['media_type']).upper())
