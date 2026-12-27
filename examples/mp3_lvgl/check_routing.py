"""Verify the 1956 ALSA default mix using a file sink, without opening a speaker."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    config = Path('/etc/asound.conf').read_text()
    device = '"hw:K230I2SINNO,0"'
    if config.count(device) != 1:
        raise RuntimeError('Expected the 1956 firmware speaker route')
    samples = [10000, 2000, -10000, -2000, 4000, 0, 0, -4000,
               6000, 6000, 5000, -5000, 32767, 32767, -32768, -32768]
    data = struct.pack('<16h', *samples) * 256
    with tempfile.TemporaryDirectory() as folder:
        conf = Path(folder) / 'test.conf'
        sink = Path(folder) / 'out.raw'
        conf.write_text('pcm.silent { type null }\n'
                        f'pcm.test {{ type file slave.pcm "silent" file "{sink}" format "raw" }}\n'
                        + config.replace(device, '"test"'))
        for rate in (8000, 44100, 48000):
            for channels in (1, 2):
                subprocess.run(['aplay', '-q', '-D', 'default', '--buffer-time=160000',
                                '--period-time=40000', '-t', 'raw', '-r', str(rate),
                                '-f', 'S16_LE', '-c', str(channels)],
                               input=data, check=True, timeout=10,
                               env=dict(os.environ, ALSA_CONFIG_PATH=str(conf)))
                actual = struct.unpack_from(f'<{32//channels}h', sink.read_bytes())
                expected = samples if channels == 1 else [
                    (l+r)/2 for l, r in zip(samples[::2], samples[1::2])]
                if any(actual[::2]) or any(abs(x-y)>1 for x,y in zip(actual[1::2], expected)):
                    raise RuntimeError(f'Incorrect output at {rate} Hz, {channels} channels')
                print('OK', rate, channels)
                sink.unlink()


if __name__ == '__main__':
    main()
