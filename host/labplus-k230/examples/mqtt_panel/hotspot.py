"""Private, session-only WPA2 AP on the board's spare wireless interface."""
from pathlib import Path
import secrets
import json
import os
import re
import subprocess as sp
import tempfile
import time

IP = '192.168.4.1'
IF = 'wlan1'


def run(*args):
    return sp.run(args, capture_output=True, text=True, timeout=3, check=True).stdout


class Hotspot:
    def __init__(self, config=Path('/data/apps/lp_mqtt/hotspot.json')):
        self.folder = None
        self.jobs = []
        self.active = self.assigned = False
        self.config = config
        try:
            settings = json.loads(config.read_text())
            self.ssid, self.password = settings['ssid'], settings['password']
            if not self.valid(self.ssid,self.password):
                raise ValueError()
        except (OSError,ValueError,TypeError,KeyError):
            mac = Path('/sys/class/net/'+IF+'/address')
            suffix = mac.read_text().strip().replace(':','')[-4:] if mac.exists() else '1956'
            self.ssid = 'Labplus-1956-'+suffix.upper()
            self.password = '%08d' % secrets.randbelow(100000000)

    @staticmethod
    def valid(ssid,password):
        return (isinstance(ssid,str) and isinstance(password,str)
                and re.fullmatch(r'[ -~]{1,20}',ssid) and ssid.strip()==ssid
                and re.fullmatch(r'[!-~]{8}',password) is not None)

    def save(self):
        with tempfile.NamedTemporaryFile('w',dir=self.config.parent,delete=False) as f:
            try:
                json.dump(dict(ssid=self.ssid,password=self.password),f)
                f.flush()
                os.fsync(f.fileno())
                f.close()
                os.replace(f.name,self.config)
            finally:
                Path(f.name).unlink(missing_ok=True)

    def configure(self,ssid,password):
        if not self.valid(ssid,password):
            raise ValueError('invalid hotspot settings')
        old = self.ssid,self.password
        live = self.active
        if live and old==(ssid,password):
            return
        self.stop()
        self.ssid,self.password = ssid,password
        try:
            self.start()
        except Exception:
            self.ssid,self.password = old
            if live:
                self.start()
            raise

    def start(self):
        if self.folder:
            return
        if '192.168.4.' in run('ip','-4','route') or 'inet ' in run('ip','-4','addr','show','dev',IF):
            raise RuntimeError('address in use')
        flags = int(Path('/sys/class/net/'+IF+'/flags').read_text(),16)
        if flags & 1:
            raise RuntimeError('interface busy')
        self.folder = tempfile.TemporaryDirectory(dir='/run',prefix='lp-ap-')
        try:
            d = Path(self.folder.name)
            (d/'ap.conf').write_text(f"""interface={IF}
driver=nl80211
ctrl_interface={d}/ctrl
ssid={self.ssid}
hw_mode=g
channel=6
auth_algs=1
wpa=2
wpa_key_mgmt=WPA-PSK
rsn_pairwise=CCMP
wpa_passphrase={self.password}
""")
            (d/'leases').touch()
            (d/'dhcp.conf').write_text(f"""interface {IF}
start 192.168.4.10
end 192.168.4.50
max_leases 41
lease_file {d}/leases
pidfile {d}/dhcp.pid
option subnet 255.255.255.0
option lease 3600
""")
            self.spawn('hostapd',str(d/'ap.conf'))
            for _ in range(35):
                time.sleep(.1)
                if self.jobs[0].poll() is not None:
                    raise RuntimeError('hostapd exited')
                if (d/'ctrl'/IF).exists() and 'state=ENABLED' in self.status():
                    break
            else:
                raise RuntimeError('AP timeout')
            run('ip','addr','add',IP+'/24','dev',IF)
            self.assigned = True
            self.spawn('udhcpd','-f',str(d/'dhcp.conf'))
            time.sleep(.3)
            if not self.healthy():
                raise RuntimeError('DHCP failed')
            self.save()
            self.active = True
        except Exception:
            self.stop()
            raise

    def status(self):
        return run('hostapd_cli','-p',self.folder.name+'/ctrl','-i',IF,'status')

    def spawn(self,*cmd):
        self.jobs.append(sp.Popen(cmd,stdout=sp.DEVNULL,stderr=sp.DEVNULL))

    def healthy(self):
        return len(self.jobs)==2 and all(j.poll() is None for j in self.jobs)

    def stop(self):
        if not self.folder:
            return
        for j in reversed(self.jobs):
            if j.poll() is None:
                j.terminate()
                try:
                    j.wait(.5)
                except sp.TimeoutExpired:
                    j.kill()
                    j.wait()
        if self.assigned:
            sp.run(['ip','addr','del',IP+'/24','dev',IF],capture_output=True)
        sp.run(['ip','link','set',IF,'down'],capture_output=True)
        self.jobs.clear()
        self.folder.cleanup()
        self.folder = None
        self.active = self.assigned = False
