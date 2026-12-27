"""Board check with synthetic vectors and an empty temporary gallery. Stop lp_face first."""
import tempfile
import time
import numpy as np
from controller import Controller
from led import Indicator, p2

with tempfile.TemporaryDirectory() as folder, p2() as line:
    controller = Controller(folder)
    known = np.ones(512, np.float32) / np.sqrt(512)
    controller.bank[1] = known
    led = Indicator(line)
    start = time.monotonic()
    prev = line.read()
    edges = []
    while True:
        now = time.monotonic()
        t = now - start
        if t > 7:
            break
        if t < .6:
            vector = -known
        elif t < 3.8 or t >= 4.6:
            vector = known
        else:
            vector = None
        controller.update(now, int(vector is not None), '', vector)
        led.update(controller.matched_id, now)
        state = line.read()
        if state != prev:
            edges.append((state, t))
            print('readback', state, '%.3f' % t)
            prev = state
        time.sleep(min(.02, led.timeout()))
    assert [v for v,t in edges] == [True,False,True,False], edges
    assert .6 < edges[0][1] < .8 and 4.6 < edges[2][1] < 4.8
    for i in (0,2):
        assert 1.98 < edges[i+1][1]-edges[i][1] < 2.05
    print('PASS: reject, match, hold, leave and re-match')
