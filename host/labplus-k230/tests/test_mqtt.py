from io import StringIO
from unittest import TestCase
from unittest.mock import patch, Mock
import k230


class BrokerCLI(TestCase):
    def cli(self, *args):
        link = Mock()
        link.shell.return_value = '{}'
        with patch.object(k230.transport, 'ADB', return_value=link), \
             patch('sys.argv', ['k230.py', 'mqtt', *args]):
            k230.main()
        return link

    def test_commands(self):
        for args in [('port','1884'), ('status',), ('listen','local'), ('autostart','off')]:
            self.cli(*args).shell.assert_called_once_with('/usr/bin/lp-mqtt '+' '.join(args))

    def test_password_not_in_command(self):
        secret = 'test-only-123456'
        with patch('sys.stdin',StringIO(secret+'\n')):
            link = self.cli('set-user','test','--password-stdin')
        self.assertNotIn(secret, str(link.mock_calls))
        self.assertIn('/usr/bin/lp-mqtt set-user test < /run/',str(link.mock_calls))

    def test_six_digits(self):
        with patch("sys.stdin",StringIO("012345\n")):
            self.cli("set-user","test","--password-stdin")

    def test_short_password(self):
        with patch('sys.stdin',StringIO('short\n')), self.assertRaises(ValueError):
            self.cli('set-user','test','--password-stdin')

    def test_panel(self):
        manifest = k230.json.loads((k230.HERE/'examples/mqtt_panel/app.json').read_text())
        self.assertEqual(manifest['name'],'lp_mqtt')
        self.assertEqual(k230.manifest(manifest),['main.py','ui.so','hotspot.py'])
