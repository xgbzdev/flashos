#!/usr/bin/env python3
"""Make a ByroTT 4.0 app package (.byr).  Copyright (c) 2026 FlashOS.

  mkbyr.py OUT.byr --name "App Name" --main app.swf [--icon icon.png] [file ...]

A .byr is "BYR1", a u32 count, then for each file: u16 name length, name,
u32 size, data. manifest.txt (written here) says name=, main= and icon=.
"""
import os
import struct
import sys


def main():
    a = sys.argv[1:]
    out, name, main_, icon, files = a[0], None, None, None, []
    i = 1
    while i < len(a):
        if a[i] == "--name": name = a[i + 1]; i += 2
        elif a[i] == "--main": main_ = a[i + 1]; i += 2
        elif a[i] == "--icon": icon = a[i + 1]; i += 2
        else: files.append(a[i]); i += 1
    entries = []
    man = "name=%s\nmain=app.swf\n" % (name or os.path.basename(out)[:-4])
    if icon:
        man += "icon=icon.png\n"
    entries.append(("manifest.txt", man.encode()))
    entries.append(("app.swf", open(main_, "rb").read()))
    if icon:
        entries.append(("icon.png", open(icon, "rb").read()))
    for f in files:
        entries.append((os.path.basename(f), open(f, "rb").read()))
    b = b"BYR1" + struct.pack("<I", len(entries))
    for n, d in entries:
        nb = n.encode()
        b += struct.pack("<H", len(nb)) + nb + struct.pack("<I", len(d)) + d
    open(out, "wb").write(b)
    print("%s: %d bytes, %d files" % (out, len(b), len(entries)))


if __name__ == "__main__":
    main()
