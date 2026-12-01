#!/bin/bash
# ByroTT 4.0's start-up sound: the classic Ubuntu login sound, from Ubuntu's
# own ubuntu-sounds package (Copyright Canonical Ltd., Creative Commons
# Attribution-ShareAlike). It replaces apps/byrott/music/startup.mp3 in the
# build (the file in the repository is ByroTT's own chiptune, the fallback).
# Needs: apt-get download, ffmpeg.  Copyright (c) FlashOS.
set -euo pipefail
W=$(mktemp -d)
( cd "$W" && apt-get download ubuntu-sounds )
dpkg-deb -x "$W"/ubuntu-sounds_*.deb "$W/x"
ls "$W/x/usr/share/sounds/ubuntu/stereo/" || true
SRC=""
for n in desktop-login system-ready; do
    for e in ogg oga wav; do
        f="$W/x/usr/share/sounds/ubuntu/stereo/$n.$e"
        [ -f "$f" ] && { SRC=$f; break 2; }
    done
done
[ -n "$SRC" ] || { echo "no Ubuntu start-up sound found"; exit 1; }
echo "start-up sound: $SRC"
ffmpeg -loglevel error -y -i "$SRC" -codec:a libmp3lame -b:a 128k -ar 44100 apps/byrott/music/startup.mp3
mkdir -p build/byr4
cp "$W/x/usr/share/doc/ubuntu-sounds/copyright" build/byr4/ubuntu-sounds-copyright.txt
ls -l apps/byrott/music/startup.mp3
