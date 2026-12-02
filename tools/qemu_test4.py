#!/usr/bin/env python3
"""ByroTT 4.0 "Mirage" in QEMU: boot the ISO, press keys, take screenshots.
Copyright (c) 2026 FlashOS. All rights reserved.

  qemu_test4.py ISO OUTDIR MODE [files...]

MODE  f8cli   CD: F8 at the start -> the boot options -> CLI Mode; commands
      setup   CD + empty disk: Setup installs ByroTT on the disk
      boot    the disk only: logon -> desktop, Alt+Tab, Ctrl+T
      safe    the disk, F8 -> Safe Mode
      audio   CD + AC'97 recorded to a WAV file (the start-up sound)
"""
import os
import socket
import subprocess
import sys
import time

from PIL import Image

iso, outdir, mode = sys.argv[1], sys.argv[2], sys.argv[3]
extra = sys.argv[4:]
os.makedirs(outdir, exist_ok=True)
sock_path = f"/tmp/byr4-{mode}.sock"
if os.path.exists(sock_path):
    os.unlink(sock_path)

media = []
if mode in ("f8cli", "audio", "net"):
    media = ["-cdrom", iso, "-boot", "d"]
elif mode == "setup":
    media = ["-drive", f"file={extra[0]},format=raw,if=ide,index=0", "-cdrom", iso, "-boot", "d"]
else:   # boot, safe: the installed disk only
    media = ["-drive", f"file={extra[0]},format=raw,if=ide,index=0", "-boot", "c"]
dev = ["-nic", "user,model=e1000"]
if mode == "audio":
    dev += ["-audiodev", f"wav,id=snd0,path={extra[0]}", "-device", "AC97,audiodev=snd0"]
else:
    dev += ["-audiodev", "none,id=snd0", "-device", "AC97,audiodev=snd0"]
accel = ["-accel", "kvm"] if os.access("/dev/kvm", os.R_OK | os.W_OK) else ["-accel", "tcg"]
print("accel:", accel[1])
serial = os.path.abspath(os.path.join(outdir, f"serial_{mode}.txt"))
qemu = subprocess.Popen(["qemu-system-x86_64", "-m", "1024", "-vga", "std", "-display", "none", "-serial", f"file:{serial}",
                         "-monitor", f"unix:{sock_path},server,nowait"] + accel + media + dev)
for _ in range(100):
    if os.path.exists(sock_path):
        break
    time.sleep(0.1)
mon = socket.socket(socket.AF_UNIX)
mon.connect(sock_path)
mon.settimeout(1)
SLOW = 1 if accel[1] == "kvm" else 4


def cmd(c):
    mon.sendall((c + "\n").encode())
    time.sleep(0.12)
    try:
        mon.recv(65536)
    except socket.timeout:
        pass


def grab():
    path = os.path.abspath(os.path.join(outdir, f"_{mode}.ppm"))
    cmd(f"screendump {path}")
    time.sleep(0.4)
    try:
        return Image.open(path).convert("RGB")
    except Exception:
        return None


def shot(name):
    im = grab()
    if im:
        im.save(os.path.join(outdir, f"b4_{mode}_{name}.png"))
    print("screenshot", name, flush=True)
    return im


def frac(im, rgb, tol=40):
    """how much of the screen is near this colour"""
    if im is None:
        return 0
    small = im.resize((128, 96))
    px = list(small.getdata())
    n = sum(1 for p in px if all(abs(p[i] - rgb[i]) <= tol for i in range(3)))
    return n / len(px)


def wait_for(test, timeout, what):
    t0 = time.time()
    while time.time() - t0 < timeout * SLOW:
        im = grab()
        if im is not None and test(im):
            print(f"  {what} after {time.time() - t0:.0f} s", flush=True)
            return True
        time.sleep(1)
    print(f"  TIMEOUT waiting for {what}", flush=True)
    return False


KEYS = {" ": "spc", "\n": "ret", "-": "minus", "=": "equal", ".": "dot", ",": "comma", "/": "slash",
        "'": "apostrophe", ";": "semicolon", "\\": "backslash", "[": "bracket_left", "]": "bracket_right"}
SHIFT = {'"': "apostrophe", "!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8",
         "(": "9", ")": "0", "_": "minus", "+": "equal", ":": "semicolon", "<": "comma", ">": "dot", "?": "slash"}


def type_text(t):
    for ch in t:
        if ch in KEYS:
            cmd("sendkey " + KEYS[ch])
        elif ch in SHIFT:
            cmd("sendkey shift-" + SHIFT[ch])
        elif ch.isupper():
            cmd("sendkey shift-" + ch.lower())
        else:
            cmd("sendkey " + ch)
        time.sleep(0.03)


def press_f8_menu():
    """F8 while GRUB waits (it waits 2 s, hidden)"""
    t0 = time.time()
    while time.time() - t0 < 12 * SLOW:
        cmd("sendkey f8")
        time.sleep(0.25)
        im = grab()
        if im is not None and frac(im, (170, 170, 170), 20) > 0.003 and frac(im, (0, 0, 0), 20) > 0.6:
            # GRUB's grey-on-black menu
            time.sleep(0.5)
            return True
    return False


ORANGE = (255, 140, 26)
SAND = (216, 188, 140)
CYAN = (108, 222, 226)

try:
    if mode == "f8cli":
        ok = press_f8_menu()
        shot("01_grub_menu" if ok else "01_no_menu")
        cmd("sendkey down"); cmd("sendkey down"); time.sleep(0.3)
        shot("02_cli_selected")
        cmd("sendkey ret")
        time.sleep(4 * SLOW)
        shot("03_verbose_boot")
        wait_for(lambda im: frac(im, (90, 220, 90), 30) > 0.0003 and frac(im, (0, 0, 0), 25) > 0.8, 90, "the CLI")
        time.sleep(2)
        shot("04_cli")
        for line, name in [("color blue", "05_color"), ("", None), ("text 312 200 \"Hello from ByroTT!\" white", None), ("", None),
                           ("rect 362 300 300 150 orange", None), ("", None), ("circle 512 375 50 white", "06_drawing"), ("", None),
                           ("list", None), ("export hello.swf", None), ("disks", None), ("apps", "07_commands"),
                           ("play hello.swf", "08_play_swf")]:
            if line:
                type_text(line + "\n")
            else:
                cmd("sendkey spc")
            time.sleep(1.2)
            if name:
                shot(name)
        cmd("sendkey esc")
        time.sleep(1)
        type_text("net\n")
        time.sleep(4)
        type_text("log\n")
        time.sleep(1)
        shot("09_net_log")

    elif mode == "setup":
        wait_for(lambda im: frac(im, CYAN, 50) > 0.15, 120, "Setup")
        shot("01_setup")
        cmd("sendkey spc"); time.sleep(1.5)
        shot("01b_keyboard")
        cmd("sendkey spc"); time.sleep(5)
        shot("01c_wifi")
        cmd("sendkey spc"); time.sleep(1.5)
        shot("02_drives")
        cmd("sendkey spc"); time.sleep(1.5)
        shot("03_ready")
        cmd("sendkey spc")
        time.sleep(3)
        shot("04_installing")
        wait_for(lambda im: frac(im, CYAN, 50) > 0.15 and frac(im, (0, 224, 232), 20) < 0.01, 240, "Setup again (done)")
        time.sleep(1)
        shot("05_done")

    elif mode in ("boot", "safe"):
        if mode == "safe":
            ok = press_f8_menu()
            cmd("sendkey down"); time.sleep(0.3)
            shot("01_grub_safe" if ok else "01_no_menu")
            cmd("sendkey ret")
        else:
            time.sleep(2 * SLOW)
            shot("01_boot_screen")
        wait_for(lambda im: frac(im, ORANGE, 30) > 0.01, 120, "logon")
        time.sleep(2)
        shot("02_logon")
        cmd("sendkey ret")
        wait_for(lambda im: frac(im, ORANGE, 30) > 0.03, 30, "the desktop")
        time.sleep(3)
        shot("03_desktop")
        if mode == "boot":
            cmd("sendkey ctrl-t"); time.sleep(2)
            shot("04_command_runner")
            cmd("sendkey alt-tab"); time.sleep(2)
            shot("05_alt_tab")
            type_text("about\n"); time.sleep(1)

    elif mode == "audio":
        wait_for(lambda im: frac(im, SAND, 25) > 0.5, 120, "the boot screen")
        shot("01_boot_screen")
        time.sleep(6)
        shot("02_after")
finally:
    cmd("quit")
    try:
        qemu.wait(10)
    except Exception:
        qemu.kill()
    p = os.path.join(outdir, f"_{mode}.ppm")
    if os.path.exists(p):
        os.unlink(p)
