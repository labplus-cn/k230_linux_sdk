"""Touch control for the 1956 firmware's Mosquitto service."""
import ctypes as ct
import json
import os
import re
import secrets
import signal
import struct
import subprocess
import time

from hotspot import Hotspot, IP
import numpy as np
import paho.mqtt.client as mqtt

BG, CARD, KEY, TEXT = 0x0c1521, 0x172638, 0x253950, 0xf2f7ff
DIM, TEAL, BLUE, WARN = 0xa4b9cf, 0x62e5c3, 0x9ecbff, 0xffb78a
EVENT = struct.Struct('llHHi')
CTL = '/usr/bin/lp-mqtt'
running = True


def stop(*_):
    global running
    running = False


def control(*args, password=None):
    data = None if password is None else (password+'\n').encode()
    p = subprocess.run([CTL,*args],input=data,capture_output=True,timeout=14)
    if p.returncode:
        raise RuntimeError('MQTT control failed')
    return json.loads(p.stdout)


def network():
    p = subprocess.run(['ip','-o','-4','addr','show'],capture_output=True,text=True,timeout=2)
    return [m for m in re.findall(r' inet ([0-9.]+)/',p.stdout) if not m.startswith('127.')]


def connections(port):
    with open('/proc/net/tcp') as f:
        return sum(line.split()[3]=='01' and line.split()[1].endswith(':%04X'%port)
                   for line in list(f)[1:])


class LocalClient:
    sub_topic = pub_topic = 'labplus/1956/loopback'
    payload = 'hello-1956'
    subscribed_now = False
    last_topic = ''

    def __init__(self):
        self.client = None
        self.status = '未连接'
        self.received = self.sent = 0
        self.latest = ''
        self.ready = False
        self.pending = None

    def close(self, status='已断开'):
        if self.client:
            self.client.disconnect()
        self.client = None
        self.pending = None
        self.ready = False
        self.subscribed_now = False
        self.status = status

    def connect(self, port, name, password):
        self.close('正在连接')
        if getattr(self,'name',None)!=name:
            self.sub_topic=self.pub_topic='labplus/1956/loopback'
            self.payload='hello-1956'
        self.name=name
        self.last_topic = ''
        self.latest = ''
        self.sent = self.received = 0
        c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, reconnect_on_failure=False)
        c.username_pw_set(name, password)
        c.on_connect = self.connected
        c.on_subscribe = self.subscribed
        c.on_message = self.message
        c.on_unsubscribe = self.unsubscribed
        c.on_publish = self.published
        self.client = c
        self.deadline = time.monotonic() + 5
        try:
            c.connect('127.0.0.1', port, 30)
        except OSError:
            self.close('连接失败，请检查服务')

    def connected(self, c, data, flags, code, props):
        if code.is_failure:
            self.close('登录失败，请检查密码')
        else:
            self.ready = True
            self.status = '已连接'

    def request(self, action):
        if not self.ready or self.pending:
            return
        if action == 'subscribe':
            rc, mid = self.client.subscribe(self.sub_topic, qos=1)
        elif action == 'unsubscribe':
            rc, mid = self.client.unsubscribe(self.sub_topic)
        else:
            info = self.client.publish(self.pub_topic, self.payload, qos=1, retain=False)
            rc, mid = info.rc, info.mid
        if rc:
            self.close('操作失败，请重连')
            return
        self.pending = action, mid
        self.deadline = time.monotonic() + 5
        self.status = '等待确认'

    def subscribed(self, c, data, mid, codes, props):
        if self.pending == ('subscribe', mid):
            self.pending = None
            self.subscribed_now = bool(codes) and not codes[0].is_failure
            self.status = '订阅成功' if self.subscribed_now else '订阅失败'

    def unsubscribed(self, c, data, mid, codes, props):
        if self.pending == ('unsubscribe', mid):
            self.pending = None
            self.subscribed_now = any(code.is_failure for code in codes)
            self.status = '取消失败' if self.subscribed_now else '已取消订阅'

    def published(self, c, data, mid, code, props):
        if self.pending == ('send', mid):
            self.pending = None
            if code.is_failure:
                self.status = '发布失败'
            else:
                self.sent += 1
                self.status = '发布成功'

    def message(self, c, data, msg):
        self.received += 1
        self.last_topic = msg.topic
        self.latest = ' '.join(msg.payload[:256].decode(errors='replace').split())

    def poll(self):
        if not self.client:
            return False
        before = self.status, self.received
        rc = self.client.loop(timeout=0)
        if self.client and rc:
            self.close('连接已断开，请重新登录')
        elif self.client and time.monotonic() > self.deadline:
            if not self.ready:
                self.close('连接超时')
            elif self.pending:
                self.close('确认超时，请重连')
        return before != (self.status, self.received)


class Panel:
    def __init__(self):
        self.lib = ct.CDLL('./ui.so')
        self.screen = np.zeros((800,480,3),np.uint8)
        if self.lib.open_ui(ct.c_void_p(self.screen.ctypes.data)) or self.lib.setup_fonts():
            raise RuntimeError('Cannot initialize LVGL')
        self.x = self.y = self.down = self.index = 0
        self.ap = Hotspot()
        self.stations = 0
        self.local = LocalClient()
        self.state = {}
        self.ips = []
        self.count = 0
        self.home()
        self.refresh()

    def home(self, message=''):
        self.page = 'home'
        self.message = message
        self.value = self.user = self.pending = ''
        self.visible = self.upper = self.replace = False
        self.activity = time.monotonic()

    def refresh(self):
        self.state = control('status')
        if self.ap.active:
            if not self.ap.healthy():
                self.ap.stop()
                self.home('热点已停止')
            else:
                try:
                    self.stations=int(re.search(r'num_sta(?:\[0\])?=(\d+)',self.ap.status())[1])
                except (OSError,TypeError,subprocess.SubprocessError):
                    self.stations=None
        self.ips = network()
        if self.ap.active and IP in self.ips:
            self.ips.remove(IP)
            self.ips.insert(0,IP)
        self.count = connections(self.state['port']) if self.state['running'] else 0
        self.index %= max(1,len(self.state['users']))
        self.updated = time.monotonic()

    def label(self,x,y,s,size=1,color=TEXT,w=None):
        self.lib.write_ui(x,y,w or 462-x,size,color,s.encode())

    def button(self,action,x,y,w,h,s,bg=KEY,fg=TEXT,size=1):
        self.keys.append(action)
        self.lib.button(len(self.keys),x,y,w,h,size,bg,fg,s.encode())

    def header(self,title):
        self.lib.panel(20,25,6,32,3,TEAL)
        self.label(40,18,title,3)
        if self.page=='home':
            self.label(326,31,'LABPLUS 1956',0,BLUE)
        else:
            self.button('home',350,15,110,51,'返回')

    def dashboard(self):
        s = self.state
        live,lan = s['running'],s['scope']=='lan'
        accent = TEAL if live else WARN
        self.header('MQTT 服务器')
        self.lib.panel(20,86,440,185,22,CARD)
        self.lib.panel(42,112,12,12,6,accent)
        self.label(65,102,'运行中' if live else '已停止',1,accent)
        self.label(300,104,'TCP 连接   %d'%self.count,0,DIM)
        addr = (self.ips[0] if self.ips else '') if lan else '127.0.0.1'
        self.label(40,148,('%s:%d'%(addr,s['port'])) if addr else '未联网，请开启热点',3)
        hint = ('局域网  /  明文 TCP' if lan else '仅本机  /  回环地址')
        self.label(41,219,hint+'    ·    账号认证',0,DIM)
        self.button('stop' if live else 'start',20,287,278,66,
                    '停止服务' if live else '启动服务',WARN if live else TEAL,BG,2)
        self.button('ap',312,287,148,66,'热点详情' if self.ap.active else '热点设置',KEY,TEAL)
        self.label(23,378,'服务设置',1,BLUE)
        if self.ap.active:
            self.label(238,380,self.ap.ssid,0,TEAL)
        else:
            self.label(314,380,'持久化已开启',0,DIM)
        for i,(title,val,action) in enumerate([
                ('访问范围','局域网' if lan else '仅本机','scope'),
                ('监听端口',str(s['port']),'port'),
                ('开机自启','已开启' if s['autostart'] else '已关闭','auto'),
                ('账号管理','%d 个账号'%len(s['users']),'accounts')]):
            y=420+i*73
            self.lib.panel(20,y,440,63,15,CARD)
            self.label(40,y+16,title)
            self.button(action,271,y+6,179,51,val+'   >',KEY,TEAL if action=='auto' and s['autostart'] else TEXT)
        note='请先添加账号，再启动服务' if not s['users'] else (
             '未获取局域网 IP' if not self.ips else '设备 IP   '+self.ips[0])
        self.label(22,722,self.message or note,0,WARN if self.message else DIM,266)
        self.button('client',298,719,162,61,'本机客户端',KEY,TEAL if self.local.ready else BLUE)

    def hotspot_page(self):
        self.header('无线热点')
        a=self.ap
        self.lib.panel(20,89,440,394,20,CARD)
        self.label(38,110,'热点名称    /    WPA2',0,DIM)
        self.button('ssid',34,148,412,59,self.ssid+'   >',KEY,TEAL,1)
        self.label(38,224,'热点密码    /    8 位',0,DIM)
        self.button('wifi_key',34,261,412,59,self.wifi_key+'   >',KEY,TEXT,2)
        self.label(38,343,'MQTT 地址',0,DIM)
        address=IP+':'+str(self.state['port'])
        if not a.active: address='热点未开启'
        elif self.state['scope']!='lan': address='请先切换到局域网'
        elif not self.state['running']: address='请先启动服务'
        self.label(38,386,address,2,BLUE)
        if a.active and self.stations is not None:
            self.label(270,345,'接入设备   %d'%self.stations,0,TEAL)
        self.label(22,510,self.message or '点击名称或密码即可修改。',0,WARN if self.message else BLUE)
        self.label(22,553,'修改后保存会重启热点，请重新连接。',0,DIM)
        self.label(22,596,'热点仅供本地通信，退出面板后关闭。',0,DIM)
        if a.active:
            self.button('ap_stop',20,682,182,70,'关闭热点',KEY,WARN)
            self.button('ap_apply',215,682,245,70,'保存并应用',TEAL,BG)
        else:
            self.button('ap_apply',20,682,440,70,'保存并开启热点',TEAL,BG)

    def client_page(self):
        self.header('本机客户端')
        c=self.local
        users=self.state['users']
        if c.ready:
            self.label(22,92,c.status,1,TEAL)
            self.label(155,94,c.name,0,BLUE,172)
            self.button('disconnect',336,79,124,52,'断开',KEY,WARN)
            self.lib.panel(20,148,440,142,18,CARD)
            self.label(36,165,'订阅主题',1,BLUE)
            if not c.pending:
                self.button('unsubscribe' if c.subscribed_now else 'subscribe',
                            301,157,146,50,'取消订阅' if c.subscribed_now else '订阅',
                            KEY if c.subscribed_now else TEAL,BG if not c.subscribed_now else WARN)
            self.field('sub_topic',218,c.sub_topic,not c.subscribed_now and not c.pending)
            self.lib.panel(20,305,440,221,18,CARD)
            self.label(36,325,'发布主题',1,BLUE)
            if not c.pending:
                self.button('send',301,315,146,50,'发布',TEAL,BG)
            self.field('pub_topic',375,c.pub_topic,not c.pending)
            self.field('payload',445,'消息   '+c.payload,not c.pending)
            self.lib.panel(20,542,440,192,18,CARD)
            self.label(36,558,'最近消息',1,BLUE)
            self.label(223,560,'发送 %d    接收 %d'%(c.sent,c.received),0,DIM)
            self.label(36,604,c.last_topic[:72] or '等待订阅消息',0,TEAL,404)
            self.label(36,658,c.latest[:54] or ('（空消息）' if c.received else ''),1,TEXT,404)
            self.label(24,752,'点击输入框编辑。修改订阅前请先取消订阅。',0,DIM)
            return
        self.lib.panel(20,90,440,154,20,CARD)
        self.label(40,110,c.status,2,TEAL if c.ready else WARN)
        self.label(40,180,'127.0.0.1:%d    /    QoS 1'%self.state['port'],1,BLUE)
        self.label(26,277,'账号',1,DIM)
        self.label(106,277,users[self.index] if users else '请先添加账号',1,TEXT,210)
        if len(users)>1 and not c.client:
            self.button('choose',322,265,140,55,'选择账号')
        self.label(26,385,'登录后可订阅主题、发布消息。',1,BLUE)
        self.label(26,440,'订阅与发布可以分别设置主题。',0,DIM)
        self.label(26,480,'使用相同主题即可测试消息回传。',0,DIM)
        if c.client:
            self.button('disconnect',20,605,440,64,'断开')
        elif users and self.state['running']:
            self.button('login',20,605,440,64,'输入密码并连接',TEAL,BG)
        elif users:
            self.button('client_start',20,605,440,64,'启动服务',TEAL,BG)
        else:
            self.button('accounts',20,605,440,64,'账号管理')
        self.label(24,746,'返回首页后保持连接，退出面板后断开。',0,DIM)

    def field(self,key,y,value,enabled):
        short=value if len(value)<=25 else value[:11]+'…'+value[-11:]
        if enabled:
            self.button(key,33,y,414,58,short+'   >',KEY,TEXT,0)
        else:
            self.label(42,y+14,short,0,TEAL)

    def edit_limit(self):
        return {'ssid':20,'wifi_key':8}.get(self.page,72)

    def topic_editor(self):
        field=self.page
        self.header({'ssid':'热点名称','wifi_key':'热点密码','sub_topic':'订阅主题','pub_topic':'发布主题','payload':'消息内容'}[field])
        self.label(22,86,{'ssid':'最多 20 位，首尾不能有空格','wifi_key':'输入 8 位密码，不含空格','sub_topic':'支持单层 + 和末尾多层 # 通配符',
                           'pub_topic':'填写具体主题，例如 room/temp',
                           'payload':'发布文本消息，不保留'}[field],0,BLUE)
        self.lib.panel(16,129,448,111,15,CARD)
        for n in range(3):
            self.label(29,137+31*n,self.value[24*n:24*(n+1)],0)
        self.label(20,253,self.message or '%d / %d'%(len(self.value),self.edit_limit()),0,WARN if self.message else DIM)
        rows=['1234567890','qwertyuiop','asdfghjkl-','zxcvbnm._/', '+#:@{}",!?']
        for i,row in enumerate(rows):
            for j,ch in enumerate(row):
                ch=ch.upper() if self.upper else ch
                self.button('key'+ch,12+j*46,294+i*62,42,56,ch)
        for i,(key,title) in enumerate([('case','小写' if self.upper else '大写'),
                                         ('key ','空格'),('clear','清空'),('back','退格')]):
            self.button(key,12+i*115,612,111,60,title)
        self.button('save',16,699,448,72,'确认',TEAL,BG,2)

    def choose_account(self):
        self.header('选择账号')
        users=self.state['users']
        start=self.offset
        self.label(22,90,'共 %d 个账号    第 %d / %d 页'%(len(users),start//6+1,(len(users)+5)//6),0,BLUE)
        for i in range(start,min(start+6,len(users))):
            self.button('pick'+str(i),20,139+86*(i-start),440,73,users[i],
                        TEAL if i==self.index else CARD,BG if i==self.index else TEXT,0)
        if start:
            self.button('earlier',20,692,210,68,'上一页')
        if start+6<len(users):
            self.button('later',250,692,210,68,'下一页')

    def accounts(self):
        self.header('账号管理')
        users=self.state['users']
        self.lib.panel(20,100,440,224,20,CARD)
        self.label(42,126,'当前账号     %d / %d'%((self.index+1) if users else 0,len(users)),1,BLUE)
        self.label(42,175,users[self.index] if users else '还没有账号',2)
        if users:
            self.button('prev',40,242,192,58,'上一个')
            self.button('next',248,242,192,58,'下一个')
        self.button('add',20,351,440,65,'添加账号',TEAL,BG,2)
        if users:
            self.button('change',20,435,213,60,'修改密码')
            self.button('delete',247,435,213,60,'删除账号',KEY,WARN)
        self.label(24,545,'每个账号都可以发布和订阅普通主题。',0,DIM)
        self.label(24,582,'修改账号会断开现有连接。',0,DIM)
        self.label(24,619,'删除最后一个账号会停止服务并关闭自启。',0,DIM)
        self.label(24,705,self.message,1,TEAL)

    def editor(self):
        login=self.page=='login'
        secret=login or self.page=='password'
        port=self.page=='port'
        self.header('客户端登录' if login else '监听端口' if port else ('设置密码' if secret else '添加账号'))
        self.label(24,108,'端口范围 1024 - 65535' if port else (
            self.user if secret else '账号名以字母或数字开头'),1,BLUE)
        self.lib.panel(20,155,440,74,16,CARD)
        value=self.value if not secret or self.visible else '*'*len(self.value)
        self.label(35,171,value[-23:] or ('输入端口' if port else ('输入密码' if secret else '输入账号名')),2,TEXT if value else DIM)
        if secret:
            self.button('show',20,243,127,55,'隐藏' if self.visible else '显示')
            if not login: self.button('generate',158,243,166,55,'随机生成')
            self.label(344,257,'%d / 32'%len(self.value),0,DIM)
        self.label(22,320,self.message or ('仅用于本次连接，不保存密码' if login else '保存后将重启运行中的服务' if port else (
            '至少 6 位，请先记下新密码' if secret else '支持字母、数字、下划线、点和短横线')),0,WARN if self.message else DIM)
        rows=['123','456','789','0'] if port else ['1234567890','qwertyuiop','asdfghjkl-','zxcvbnm._@']
        for i,row in enumerate(rows):
            step=148 if port else 46
            for j,ch in enumerate(row):
                ch=ch.upper() if self.upper else ch
                self.button('key'+ch,(480-step*len(row))//2+2+j*step,366+i*62,step-4,56,ch)
        if not port:
            self.button('case',14,620,146,60,'小写' if self.upper else '大写')
        self.button('clear',167,620,146,60,'清空')
        self.button('back',320,620,146,60,'退格')
        self.button('save',16,707,448,69,'下一步' if self.page=='name' else '连接' if login else '确认保存',TEAL,BG,2)

    def confirm(self):
        self.header('确认操作')
        title,lines={
            'lan':('开放局域网访问',['将在全部 IPv4 接口监听。','MQTT 用户名、密码和消息以明文传输。','仅在可信局域网内使用，请勿映射到公网。']),
            'delete':('删除账号',[self.user,'此账号的设备将无法再登录。','若为最后一个账号，将停服并关闭自启。']),
            'stop':('停止服务',['所有已连接的客户端都会断开。','保留消息和账号不会删除。','开机自启设置保持不变。'])
        }[self.pending]
        self.lib.panel(20,122,440,351,21,CARD)
        self.label(40,166,title,2,WARN)
        for i,text in enumerate(lines): self.label(40,245+58*i,text,0)
        self.button('home',20,534,208,67,'取消')
        self.button('yes',244,534,216,67,'确认',WARN,BG,2)

    def draw(self):
        self.keys=[]
        self.lib.clear_ui()
        if self.page=='home': self.dashboard()
        elif self.page in ('sub_topic','pub_topic','payload','ssid','wifi_key'): self.topic_editor()
        elif self.page=='choose': self.choose_account()
        elif self.page=='accounts': self.accounts()
        elif self.page=='client': self.client_page()
        elif self.page=='ap': self.hotspot_page()
        elif self.page=='confirm': self.confirm()
        else: self.editor()
        self.lib.refresh()

    def apply(self,*args,password=None):
        try:
            result=control(*args,password=password)
            self.home('已保存' if args[0] not in ('start','stop') else '服务状态已更新')
            self.state=result
            if args[0] in ('del-user','set-user'):
                self.page='accounts'
                self.index=result['users'].index(args[1]) if args[0]=='set-user' else 0
            self.refresh()
        except (OSError,RuntimeError,subprocess.TimeoutExpired):
            self.home('操作失败，请检查端口、账号和服务日志')
            self.refresh()

    def handle(self,k):
        self.activity=time.monotonic()
        self.message=''
        s=self.state
        users=s['users']
        editing=self.page in ('sub_topic','pub_topic','payload','ssid','wifi_key')
        if k=='home' and self.page in ('ssid','wifi_key'):
            self.value=''
            self.page='ap'
        elif k=='home' and (editing or self.page in ('choose','login')):
            self.value=''
            self.page='client'
        elif k=='home': self.home()
        elif k in ('client','client_start'):
            if k=='client_start': self.apply('start')
            self.refresh()
            if not self.message or self.state['running']:
                self.page='client'
                if self.local.client and self.local.name in self.state['users']:
                    self.index=self.state['users'].index(self.local.name)
        elif k=='choose':
            self.offset=self.index//6*6
            self.page='choose'
        elif k in ('earlier','later'):
            self.offset+=6 if k=='later' else -6
        elif k.startswith('pick'):
            self.index=int(k[4:])
            self.page='client'
        elif k=='login':
            self.page='login'
            self.user=users[self.index]
            self.value=''
            self.visible=self.upper=False
        elif k=='disconnect': self.local.close()
        elif k in ('subscribe','unsubscribe','send'): self.local.request(k)
        elif k in ('sub_topic','pub_topic','payload'):
            self.page=k
            self.value=getattr(self.local,k)
            self.upper=False
        elif k=='ap':
            self.ssid,self.wifi_key=self.ap.ssid,self.ap.password
            self.page='ap'
        elif k in ('ssid','wifi_key'):
            self.page=k
            self.value=getattr(self,k)
            self.upper=False
        elif k=='ap_apply':
            try:
                self.ap.configure(self.ssid,self.wifi_key)
                self.refresh()
                self.message='已保存，热点已开启'
            except (RuntimeError,OSError,subprocess.SubprocessError):
                self.message='应用失败，请检查网卡或网段冲突'
        elif k=='ap_stop':
            self.ap.stop()
            self.home('热点已关闭')
            self.refresh()
        elif k=='refresh': self.refresh()
        elif k=='accounts': self.refresh(); self.page='accounts'
        elif k in ('prev','next'): self.index=(self.index+(1 if k=='next' else -1))%len(users)
        elif k in ('start','auto') and not users:
            self.page='accounts'
            self.message='请先添加账号'
        elif k=='start': self.apply('start')
        elif k=='auto': self.apply('autostart','off' if s['autostart'] else 'on')
        elif k=='scope' and s['scope']=='lan': self.apply('listen','local')
        elif k in ('scope','delete','stop'):
            self.page='confirm'
            self.pending='lan' if k=='scope' else k
            if k=='delete': self.user=users[self.index]
        elif k=='yes':
            if self.pending=='lan': self.apply('listen','lan')
            elif self.pending=='delete': self.apply('del-user',self.user)
            else: self.apply('stop')
        elif k in ('add','change','port'):
            self.page={'add':'name','change':'password','port':'port'}[k]
            self.value=''
            self.visible=self.upper=False
            self.replace=k=='change'
            if self.replace: self.user=users[self.index]
        elif k=='show': self.visible=not self.visible
        elif k=='generate': self.value='%06d'%secrets.randbelow(1000000); self.visible=True
        elif k=='case': self.upper=not self.upper
        elif k=='back': self.value=self.value[:-1]
        elif k=='clear': self.value=''
        elif k.startswith('key'):
            limit=self.edit_limit() if editing else {'login':32,'password':32,'name':24,'port':5}[self.page]
            if len(self.value)<limit: self.value+=k[3:]
        elif k=='save':
            if self.page in ('ssid','wifi_key'):
                if self.page=='ssid' and (not self.value or self.value.strip()!=self.value):
                    self.message='名称不能为空或以空格开头、结尾'
                elif self.page=='wifi_key' and (len(self.value)!=8 or ' ' in self.value):
                    self.message='请填写 8 位密码，不含空格'
                else:
                    setattr(self,self.page,self.value)
                    self.page='ap'
                    self.value=''
                    self.message='请点保存应用新设置'
            elif editing:
                if self.page!='payload' and not self.value.strip():
                    self.message='主题不能为空'
                elif self.page=='pub_topic' and any(ch in self.value for ch in '+#'):
                    self.message='发布主题不能包含 + 或 #'
                elif self.page=='sub_topic' and not re.fullmatch(
                        r'(?:[^+#/]*|[+])(?:/(?:[^+#/]*|[+]))*(?:/#)?|#', self.value):
                    self.message='通配符须独占一层，# 只能在末尾'
                else:
                    setattr(self.local,self.page,self.value)
                    self.value=''
                    self.page='client'
            elif self.page=='port':
                if 1024<=int(self.value or 0)<=65535: self.apply('port',self.value)
                else: self.message='请输入 1024 至 65535 之间的端口'
            elif self.page=='name':
                if not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9_.-]{0,23}',self.value):
                    self.message='请输入有效账号名'
                elif self.value in users: self.message='账号已存在，请使用修改密码'
                else:
                    self.user,self.value=self.value,''
                    self.page='password'
                    self.upper=False
            elif self.page=='login':
                self.local.connect(s['port'],self.user,self.value)
                self.value=self.user=''
                self.visible=False
                self.page='client'
            elif len(self.value)<6: self.message='密码至少需要 6 位'
            else: self.apply('set-user',self.user,password=self.value)

    def run(self):
        fd=os.open('/dev/input/event0',os.O_RDONLY|os.O_NONBLOCK)
        if self.lib.display_open(): raise RuntimeError('DRM busy')
        dirty=True
        try:
            # A root-created empty directory requests one start, never a boot default.
            try:
                os.rmdir('/run/lp-mqtt-ap-once')
            except FileNotFoundError:
                pass
            else:
                self.handle('ap')
                self.handle('ap_apply')
            while running:
                now=time.monotonic()
                if self.local.poll() and self.page in ('client','home'):
                    dirty=True
                if not self.down and self.page in ('home','ap') and now-self.updated>4:
                    self.refresh()
                    if self.page=='home' and now-self.activity>6: self.message=''
                    dirty=True
                if self.page not in ('home','client') and now-self.activity>90:
                    self.home()
                    self.refresh()
                    dirty=True
                if self.visible and now-self.activity>15:
                    self.visible=False
                    dirty=True
                if dirty:
                    self.draw()
                    rgb=self.screen[:,:,::-1].copy()
                    if self.lib.present(ct.c_void_p(rgb.ctypes.data)): raise RuntimeError('DRM flip')
                    dirty=False
                try: data=os.read(fd,EVENT.size*64)
                except BlockingIOError:
                    time.sleep(.015)
                    continue
                if not data: raise IOError('touch disconnected')
                for _,_,kind,code,v in EVENT.iter_unpack(data):
                    if kind==3 and code==0: self.x=v
                    elif kind==3 and code==1: self.y=v
                    elif kind==1 and code==330: self.down=v
                    elif kind==0 and code==0:
                        event=self.lib.touch(self.x,self.y,self.down)
                        if event and event<=len(self.keys):
                            self.handle(self.keys[event-1])
                            dirty=True
        finally:
            self.ap.stop()
            self.local.close()
            os.close(fd)
            self.screen.fill(0)
            self.lib.present(ct.c_void_p(self.screen.ctypes.data))
            self.lib.display_close()


if __name__=='__main__':
    signal.signal(signal.SIGTERM,stop)
    signal.signal(signal.SIGINT,stop)
    Panel().run()
