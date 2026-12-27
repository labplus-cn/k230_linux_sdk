"""Touch UI state machine. Only confirmed, normalized templates reach disk."""
import os
from pathlib import Path
import numpy as np
from vision import score, unit

MINT, BLUE, GOLD, RED = 0x57e7c2, 0x7fbfff, 0xffc468, 0xff887e
MAX_IDS, MATCH, SAMPLES = 10, 75., 5


def tag(i):
    return 'ID %02d' % i


class Controller:
    def __init__(self, folder):
        self.folder = Path(folder)
        self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.bank = {}
        for i in range(1, MAX_IDS + 1):
            path = self.path(i)
            if path.exists():
                v = np.fromfile(str(path), dtype='<f4')
                if v.size != 512:
                    raise ValueError('damaged template ' + tag(i))
                self.bank[i] = unit(v)
        self.reset()

    def path(self, i):
        return self.folder / ('id%02d.f32' % i)

    def reset(self):
        self.mode = 'live'
        self.samples = []
        self.streak = self.last_id = 0
        self.target = 0
        self.deadline = 0

    @property
    def matched_id(self):
        return self.last_id if self.mode == 'live' and self.streak >= 3 else 0

    def notice(self, text, now):
        self.reset()
        self.mode = 'notice'
        self.message = text
        self.deadline = now + 2

    def save(self):
        path = self.path(self.target)
        tmp = path.with_suffix('.new')
        try:
            with tmp.open('wb') as f:
                f.write(self.pending().astype('<f4').tobytes())
                f.flush()
                os.fsync(f.fileno())
            tmp.replace(path)
            self.bank[self.target] = self.pending()
        finally:
            tmp.unlink(missing_ok=True)

    def pending(self):
        return unit(np.mean(self.samples, axis=0))

    def closest(self, feature):
        return max(((score(feature, v), i) for i, v in self.bank.items()), default=(0,0))

    def handle(self, key, now):
        if self.deadline and now >= self.deadline:
            self.reset()
            return
        if not key:
            return
        if self.mode == 'live':
            if key == 1:
                if len(self.bank) == MAX_IDS:
                    return self.notice('人脸库已满', now)
                self.target = next(i for i in range(1, MAX_IDS+1) if i not in self.bank)
                self.mode = 'collect'
                self.deadline = now + 45
                self.next_sample = now + 2
            elif self.bank:
                self.target = min(self.bank)
                self.mode = 'browse'
                self.deadline = now + 30
            else:
                self.notice('人脸库为空', now)
        elif self.mode == 'confirm':
            if key == 1:
                self.save()
                self.notice('已保存  ' + tag(self.target), now)
            else:
                self.reset()
        elif self.mode == 'browse':
            if key == 1:
                ids = sorted(self.bank)
                self.target = ids[(ids.index(self.target)+1) % len(ids)]
                self.deadline = now + 30
            elif key == 2:
                self.mode = 'delete'
                self.deadline = now + 12
            else:
                self.reset()
        elif self.mode == 'delete':
            if key == 1:
                self.path(self.target).unlink()
                del self.bank[self.target]
                self.notice('已删除  ' + tag(self.target), now)
            else:
                self.reset()
        else:
            self.reset()

    def update(self, now, count, quality, feature):
        if self.mode == 'collect' and now >= self.next_sample:
            if count != 1 or quality:
                self.samples.clear()
            elif feature is not None:
                if self.samples and score(self.samples[0], feature) < MATCH:
                    self.samples.clear()
                    quality = '请保持同一人入镜'
                else:
                    self.samples.append(feature)
                    self.next_sample = now + .32
                if len(self.samples) == SAMPLES:
                    best, i = self.closest(self.pending())
                    if best >= MATCH:
                        self.notice('已录入  ' + tag(i), now)
                    else:
                        self.mode = 'confirm'
                        self.deadline = now + 20
        n = len(self.bank)
        if self.mode == 'confirm':
            return ('REVIEW  /  '+tag(self.target), '保存这张人脸？',
                    '仅保存本机特征，20 秒未确认自动取消', n,100,MINT,'确认保存','取消')
        if self.mode == 'collect':
            text = quality or ('保持正视  %d / 5' % len(self.samples))
            if not self.samples and self.next_sample > now and not quality:
                text = '准备采集  %d' % int(self.next_sample-now+1)
            return ('ENROLL  /  '+tag(self.target),text,'请本人同意后录入，保持一人正脸入镜',
                    n,len(self.samples)*20,BLUE,'取消录入')
        if self.mode == 'notice':
            return ('FACE LIBRARY',self.message,'即将返回识别页面',n,0,BLUE,'返回')
        if self.mode == 'browse':
            return ('LIBRARY  /  %02d'%n,tag(self.target),'本机人脸特征，删除后需重新录入',
                    n,0,BLUE,'下一位','删除','返回')
        if self.mode == 'delete':
            return ('DELETE  /  '+tag(self.target),'删除  '+tag(self.target)+'？',
                    '删除此编号的特征，操作不可撤销',n,0,RED,'确认删除','取消')
        buttons = ('人脸录入','人脸库')
        if count != 1 or quality or feature is None:
            self.streak = self.last_id = 0
            return ('LIVE  /  BF3238', quality or '等待人脸',
                    '正视摄像头，点击下方按钮录入' if not n else '请保持一人正脸入镜',
                    n,0,BLUE,*buttons)
        if not n:
            return ('LIVE  /  BF3238','未录入人脸','点击人脸录入，建立本机人脸库',
                    n,0,BLUE,*buttons)
        best, i = self.closest(feature)
        i = i if best >= MATCH else 0
        self.streak = self.streak+1 if i == self.last_id else 1
        self.last_id = i
        title = '正在比对' if self.streak < 3 else ('已匹配  '+tag(i) if i else '未匹配')
        color = BLUE if self.streak < 3 else (MINT if i else GOLD)
        return ('VERIFY  /  LIVE',title,'相似度  %.1f     /     通过分数  75'%best,n,int(best),color,*buttons)
