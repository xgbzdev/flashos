#!/usr/bin/env python3
"""ByroTT 4.0: the /boot/wall.img slot of the ISO (private files).

  byrott4_private.py --empty WALL.IMG          an empty slot (public builds)
  byrott4_private.py ISO FILE...               put FILE... in the ISO's slot

wall.img is a second initramfs archive that GRUB loads after initrd.gz:
a gzip'd cpio, padded with zeros to 4 MiB. Files in it become
/byrott/extra.bin (a FlashFS archive) that the player adds to its system
files. Private pictures (private/wallpapers/pyramids-planet.jpg) go there in
a local build, so they are never in the public repository or its releases.
Copyright (c) 2026 FlashOS. All rights reserved.
"""
import gzip
import io
import os
import struct
import subprocess
import sys
import tempfile

SLOT = 4 << 20


def cpio(entries):
    """newc cpio: entries = [(path, data or None for a folder)]"""
    out = io.BytesIO()
    ino = 1
    for path, data in entries + [("TRAILER!!!", b"")]:
        mode = 0o040755 if data is None else 0o100644
        if path == "TRAILER!!!":
            mode = 0
        d = b"" if data is None else data
        name = path.encode() + b"\0"
        hdr = "070701%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X" % (
            ino, mode, 0, 0, 1, 0, len(d), 0, 0, 0, 0, len(name), 0)
        out.write(hdr.encode() + name)
        out.write(b"\0" * (-(110 + len(name)) % 4))
        out.write(d)
        out.write(b"\0" * (-len(d) % 4))
        ino += 1
    return out.getvalue()


def slot(files):
    entries = []
    if files:
        here = os.path.dirname(os.path.abspath(__file__))
        with tempfile.TemporaryDirectory() as t:
            fs = os.path.join(t, "extra.bin")
            subprocess.check_call([sys.executable, os.path.join(here, "mkfs.py"), fs] + files)
            entries = [("byrott", None), ("byrott/extra.bin", open(fs, "rb").read())]
    z = gzip.compress(cpio(entries), 9)
    if len(z) > SLOT:
        raise SystemExit("the private files are too big for the slot (%d bytes)" % len(z))
    return z + b"\0" * (SLOT - len(z))


def find_extent(iso, want):
    """(offset, size) of a file in an ISO 9660 image, e.g. want = ['boot', 'wall.img']"""
    def rd(lba, n):
        iso.seek(lba * 2048)
        return iso.read(n)
    pvd = rd(16, 2048)
    root = pvd[156:156 + 34]
    lba, size = struct.unpack("<I", root[2:6])[0], struct.unpack("<I", root[10:14])[0]
    for k, part in enumerate(want):
        d = rd(lba, size)
        p, found = 0, None
        while p < len(d):
            n = d[p]
            if n == 0:
                p = (p // 2048 + 1) * 2048
                continue
            rec = d[p:p + n]
            nm = rec[33:33 + rec[32]].decode("latin-1").split(";")[0].rstrip(".").lower()
            if nm == part.lower():
                found = (struct.unpack("<I", rec[2:6])[0], struct.unpack("<I", rec[10:14])[0])
                break
            p += n
        if not found:
            raise SystemExit("%s not found in the ISO" % "/".join(want))
        lba, size = found
    return lba * 2048, size


def main():
    a = sys.argv[1:]
    if a and a[0] == "--empty":
        open(a[1], "wb").write(slot([]))
        return
    iso_path, files = a[0], a[1:]
    data = slot(files)
    with open(iso_path, "r+b") as iso:
        off, size = find_extent(iso, ["boot", "wall.img"])
        if size != SLOT:
            raise SystemExit("wall.img in the ISO is %d bytes, not %d" % (size, SLOT))
        iso.seek(off)
        iso.write(data)
    print("%s: %d private file(s) in /boot/wall.img" % (iso_path, len(files)))


if __name__ == "__main__":
    main()
