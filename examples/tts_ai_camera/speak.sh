#!/bin/sh
set -eu
cd "$(dirname "$0")"
text=${1:-你好，我是智能摄像头。这是本地语音合成测试。}
wav=$(mktemp /tmp/lp-speech.XXXXXX)
trap 'rm -f "$wav"' EXIT
./speak-v4 --path="$PWD" -v cmn -s 150 -a 38 -w "$wav" -- "$text"
aplay "$wav"
