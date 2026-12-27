import time
while True:
    print('uptime', open('/proc/uptime').read().split()[0])
    time.sleep(1)
