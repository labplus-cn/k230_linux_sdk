"""K230 two-stage face detection and local feature comparison."""
import sys
import fcntl
import cv2
import numpy as np
import nncaseruntime as nn

sys.path.append('/root/py_demo/ai')
import face_detect as fd

TARGET = np.array([[38.2946,51.6963],[73.5318,51.5014],[56.0252,71.7366],
                   [41.5493,92.3655],[70.7299,92.2041]], np.float32)


def align(image, points):
    # Least-squares 2D similarity transform using all five landmark pairs.
    src = points[:, 0] + 1j * points[:, 1]
    dst = TARGET[:, 0] + 1j * TARGET[:, 1]
    centered = src - src.mean()
    scale = np.vdot(centered, dst - dst.mean()) / max(float(np.vdot(centered, centered).real), 1e-6)
    shift = dst.mean() - scale * src.mean()
    matrix = np.array([[scale.real, -scale.imag, shift.real],
                       [scale.imag, scale.real, shift.imag]], np.float32)
    return cv2.warpAffine(image, matrix, (112,112))


def unit(vector):
    mag = float(np.sqrt(np.sum(vector * vector)))
    if not np.isfinite(mag) or mag < 1e-6:
        raise ValueError('invalid face embedding')
    return vector / mag


def score(a, b):
    return min(100., max(0., 50. + 50. * float(np.sum(a * b))))


class Vision:
    def __init__(self):
        self.lock = open("/run/lp-face-kpu.lock", "a")
        fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        fd.SENSOR_WIDTH, fd.SENSOR_HEIGHT = 640, 480
        self.detector = fd.FaceDetection('/root/app/face_detect/face_detection_320.kmodel', .65, .25)
        self.rec = nn.Interpreter()
        self.rec.load_model('face_recognition.kmodel')

    def detect(self, frame):
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        self.detector.pre_process(np.ascontiguousarray(rgb.transpose(2,0,1)[None]))
        self.detector.inference()
        return self.detector.post_process((640,480))

    def feature(self, frame, face):
        points = np.asarray(face['landmarks'], np.float32).reshape(5,2)
        patch = align(frame, points)
        data = np.ascontiguousarray(patch[:, :, ::-1].transpose(2,0,1)[None])
        tensor = nn.RuntimeTensor.from_numpy(data)
        self.rec.set_input_tensor(0, tensor)
        self.rec.run()
        return unit(self.rec.get_output_tensor(0).to_numpy().flatten().astype(np.float32))


if __name__ == '__main__':
    v = Vision()
    features = []
    for path in sys.argv[1:]:
        img = cv2.imread(path)
        h,w = img.shape[:2]
        r = min(640/w,480/h)
        frame = np.zeros((480,640,3), np.uint8)
        x,y = int(w*r),int(h*r)
        frame[:y,:x] = cv2.resize(img, (x,y))
        faces = v.detect(frame)
        print(path, 'detections', len(faces))
        if faces:
            vec = v.feature(frame, max(faces,key=lambda f:f['score']))
            print('embedding', vec.shape, 'vs previous', [round(score(vec,f),2) for f in features])
            features.append(vec)
