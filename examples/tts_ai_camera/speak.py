"""One-shot Mandarin prompt for the Labplus application manager."""
from pathlib import Path
import subprocess

text = '你好，我是智能摄像头。这是本地语音合成测试。'
folder = Path(__file__).resolve().parent / 'say'
(folder / 'speak-v4').chmod(0o755)
subprocess.run(['sh', 'speak.sh', text], cwd=folder, check=True)
