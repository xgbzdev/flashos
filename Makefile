# FlashOS build.  Copyright (c) 2026 FlashOS. All rights reserved.
#
#   make            -> build/FlashOS.iso   (boot CD / VM / USB stick)
#   make run        -> boot it in QEMU
#   make sim        -> render screenshots with the host simulator (no emulator needed)

CC      ?= gcc
PY      ?= python3
CFLAGS  := -m32 -march=i686 -mno-sse -mno-sse2 -mno-mmx -mfpmath=387 -O2 \
           -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-builtin-printf \
           -fno-asynchronous-unwind-tables -fno-exceptions -nostdlib -Wall -Wextra
LDFLAGS := -m elf_i386 -T kernel/linker.ld -nostdlib

KSRC    := kernel/music.c kernel/main.c kernel/lib.c kernel/video.c kernel/fs.c kernel/inflate.c \
           kernel/render.c kernel/player.c kernel/avm1.c kernel/ata.c kernel/net.c kernel/cdfs.c kernel/audio.c kernel/image.c kernel/textfield.c kernel/docs.c kernel/flv.c
KOBJ    := $(patsubst kernel/%.c,build/%.o,$(KSRC) kernel/plat_pc.c)
FILES   := $(wildcard swf/*.swf) $(wildcard files/*)

all: build/FlashOS.iso

build/%.o: kernel/%.c kernel/kernel.h kernel/swf.h kernel/audio.h | build
	$(CC) $(CFLAGS) -c $< -o $@

build/audio.o: kernel/audio.c kernel/audio.h kernel/minimp3.h | build
	$(CC) $(CFLAGS) -Wno-sign-compare -Wno-unused-parameter -Ikernel/libc -c $< -o $@

build/entry.o: kernel/entry.asm | build
	nasm -f elf32 $< -o $@

build/flashkrn.elf: build/entry.o $(KOBJ) kernel/linker.ld
	ld $(LDFLAGS) -o $@ build/entry.o $(KOBJ)
	@if nm $@ | grep -q ' U '; then nm $@ | grep ' U '; echo "undefined symbols"; exit 1; fi

build/flashkrn.bin: build/flashkrn.elf
	objcopy -O binary $< $@

build/mbr.bin: boot/mbr.asm | build
	nasm -f bin $< -o $@

S2FLAGS := -m16 -march=i386 -Os -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
           -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -mno-sse -Wall -Wextra

build/stage2.o: boot/stage2.c | build
	$(CC) $(S2FLAGS) -c $< -o $@

build/s2entry.o: boot/s2entry.asm | build
	nasm -f elf32 $< -o $@

build/stage2.bin: build/s2entry.o build/stage2.o boot/stage2.ld
	ld -m elf_i386 -T boot/stage2.ld -nostdlib -o build/stage2.elf build/s2entry.o build/stage2.o
	@if nm build/stage2.elf | grep -q ' U '; then nm build/stage2.elf | grep ' U '; exit 1; fi
	objcopy -O binary build/stage2.elf $@
	@test $$(stat -c %s $@) -le 28672 || (echo "stage2 too big"; exit 1)
	@if objdump -d -Mi8086 build/stage2.elf | grep -E '^\s+[0-9a-f]+:\s+(f[23] )?(a[4-7]|a[a-f])\s' ; then \
		echo "stage2: 16-bit string instruction (would wrap at 64 KB)"; exit 1; fi

build/loader.bin: boot/loader.asm | build
	nasm -f bin $< -o $@

swf/bounce.swf swf/flashlogo.swf &: tools/make_demo_swf.py
	$(PY) tools/make_demo_swf.py swf

# Flash Notepad (an app for the Flash notepad CD, not built into the OS)
APPFONTS := --font apps/notepad/ComicNeue-Regular.ttf "Comic Neue" --font apps/notepad/ComicNeue-Bold.ttf "Comic Neue Bold"
build/apps/FlashNotepad.swf: apps/notepad/notepad.as tools/asc.py apps/notepad/ComicNeue-Regular.ttf apps/notepad/ComicNeue-Bold.ttf | build
	mkdir -p build/apps
	$(PY) tools/asc.py $< $@ $(APPFONTS) --title "Flash Notepad"
build/apps/Maze.swf: apps/maze/maze.as tools/asc.py apps/maze/PressStart2P-Regular.ttf | build
	mkdir -p build/apps
	$(PY) tools/asc.py $< $@ --font apps/maze/PressStart2P-Regular.ttf "Press Start 2P" --title "Maze 3D" --fps 30
build/apps/BallGame.swf: apps/byrott/ballgame.as tools/asc.py apps/byrott/unifont.otf | build
	mkdir -p build/apps
	$(PY) tools/asc.py $< $@ --font apps/byrott/unifont.otf "Unifont" --title "Ball Game v2.0" --size 800x560 --fps 30 --bg 990000
apps: build/apps/FlashNotepad.swf build/apps/Maze.swf build/apps/BallGame.swf
.PHONY: apps

build/flashfs.bin: tools/mkfs.py swf/bounce.swf swf/flashlogo.swf $(FILES) | build
	$(PY) tools/mkfs.py $@ $(sort $(wildcard swf/*.swf) $(wildcard files/*))

build/FlashOS.iso: build/mbr.bin build/loader.bin build/stage2.bin build/flashkrn.bin build/flashfs.bin tools/mkiso.py
	$(PY) tools/mkiso.py build/mbr.bin build/loader.bin build/flashkrn.bin build/flashfs.bin build/stage2.bin $@

# ---- ByroTT: a Flash desktop that a modified FlashOS starts by itself ----
# build/ByroTT.iso boots the ByroTT edition of FlashOS (normal terminal; type
# Byr.swf to install). Once installed it starts ByroTT directly.
BYRDIR  := build/byr
BYROBJ  := $(patsubst kernel/%.c,$(BYRDIR)/%.o,$(KSRC) kernel/plat_pc.c)
# ByroTT uses one pixel font, GNU Unifont, like its Scratch mock-up
BYRFONTS := --font apps/byrott/unifont.otf "Unifont" --font apps/byrott/DejaVuSansCondensed-Bold.ttf "DejaVu Sans Condensed Bold"
# private/wallpapers: pictures that stay out of the public repository
BYRWALL := $(sort $(wildcard apps/byrott/wallpapers/*.jpg) $(wildcard private/wallpapers/*.jpg))
BYRART  := $(wildcard apps/byrott/art/icon_*.png) $(wildcard apps/byrott/art/avatar_*.png) apps/byrott/music/byrott-theme.mp3 apps/byrott/art/logo_big.png apps/byrott/art/logo_mid.png \
           apps/byrott/art/logo_small.png apps/byrott/art/logo_tiny.png apps/byrott/art/start_btn.png apps/byrott/art/web_offline.png

$(BYRDIR)/%.o: kernel/%.c kernel/kernel.h kernel/swf.h kernel/audio.h | build
	mkdir -p $(BYRDIR)
	$(CC) $(CFLAGS) -DBYROTT -c $< -o $@
$(BYRDIR)/audio.o: kernel/audio.c kernel/audio.h kernel/minimp3.h | build
	mkdir -p $(BYRDIR)
	$(CC) $(CFLAGS) -DBYROTT -Wno-sign-compare -Wno-unused-parameter -Ikernel/libc -c $< -o $@
$(BYRDIR)/flashkrn.elf: build/entry.o $(BYROBJ) kernel/linker.ld
	ld $(LDFLAGS) -o $@ build/entry.o $(BYROBJ)
	@if nm $@ | grep -q ' U '; then nm $@ | grep ' U '; echo "undefined symbols"; exit 1; fi
$(BYRDIR)/flashkrn.bin: $(BYRDIR)/flashkrn.elf
	objcopy -O binary $< $@
$(BYRDIR)/byr.swf: apps/byrott/setup.as tools/asc.py apps/byrott/unifont.otf | build
	mkdir -p $(BYRDIR)
	$(PY) tools/asc.py $< $@ --font apps/byrott/unifont.otf "Unifont" --title "ByroTT Setup" --fps 30
$(BYRDIR)/byrott.swf: apps/byrott/byrott.as tools/asc.py apps/byrott/unifont.otf | build
	mkdir -p $(BYRDIR)
	$(PY) tools/asc.py $< $@ $(BYRFONTS) --title "ByroTT" --fps 30
$(BYRDIR)/flashfs.bin: tools/mkfs.py $(BYRDIR)/byr.swf $(BYRDIR)/byrott.swf build/FlashOS.iso build/apps/Maze.swf build/apps/FlashNotepad.swf $(BYRWALL) $(BYRART)
	cp build/FlashOS.iso $(BYRDIR)/flashos.iso
	cp build/apps/Maze.swf $(BYRDIR)/store_maze.swf
	cp build/apps/FlashNotepad.swf $(BYRDIR)/store_flashnotepad.swf
	$(PY) tools/mkfs.py $@ $(BYRDIR)/byr.swf $(BYRDIR)/byrott.swf $(BYRDIR)/flashos.iso $(BYRDIR)/store_maze.swf $(BYRDIR)/store_flashnotepad.swf $(BYRWALL) $(BYRART)
build/ByroTT.iso: build/mbr.bin build/loader.bin build/stage2.bin $(BYRDIR)/flashkrn.bin $(BYRDIR)/flashfs.bin tools/mkiso.py
	$(PY) tools/mkiso.py build/mbr.bin build/loader.bin $(BYRDIR)/flashkrn.bin $(BYRDIR)/flashfs.bin build/stage2.bin $@ \
		--label BYROTT --file BYR.SWF=$(BYRDIR)/byr.swf
byrott: build/ByroTT.iso
$(BYRDIR)/sim: host/sim.c $(KSRC) kernel/kernel.h kernel/swf.h | build
	mkdir -p $(BYRDIR)
	cc -DHOSTED -DBYROTT -O2 -g -Ikernel -o $@ host/sim.c $(KSRC) -lm
.PHONY: byrott

# ---- ByroTT 4.0 "Mirage": Linux + the FlashOS player (a Linux program) ----
# make byrott4 builds the player and its files; the ISO (Linux kernel,
# GRUB, busybox) is put together by tools/byrott4_iso.sh (CI downloads them).
B4      := build/byr4
B4SRC   := kernel/music.c kernel/lib.c kernel/video.c kernel/fs.c kernel/inflate.c kernel/render.c \
           kernel/player.c kernel/avm1.c kernel/cdfs.c kernel/audio.c kernel/image.c kernel/textfield.c \
           kernel/flv.c kernel/byr4.c kernel/cli4.c host/linux.c
B4FONT  := --font apps/byrott/unifont.otf "Unifont"
B4ART   := $(filter-out %_s.png,$(wildcard apps/byrott/art/icon_*.png)) $(wildcard apps/byrott/art/icon_*_s.png) \
           $(wildcard apps/byrott/art/avatar_*.png) apps/byrott/art/logo_big.png apps/byrott/art/logo_mid.png \
           apps/byrott/art/logo_small.png apps/byrott/art/logo_tiny.png apps/byrott/art/web_offline.png \
           apps/byrott/music/byrott-theme.mp3 apps/byrott/music/startup.mp3
$(B4)/byrott: $(B4SRC) kernel/kernel.h kernel/swf.h kernel/audio.h kernel/byr4.h | build
	mkdir -p $(B4)
	cc -static -O2 -g -Wall -Wno-format-truncation -Wno-format-overflow -Wno-unused-function -DHOSTED -DBYROTT -DLINUXOS \
		-Ikernel -o $@ $(B4SRC) -lssl -lcrypto -lm -lpthread 2>&1 | grep -v "statically linked\|in function" || true
	test -x $@
$(B4)/art.stamp: tools/byrott_tiles.py apps/byrott/unifont.otf $(wildcard apps/byrott/art/*.png) | build
	$(PY) tools/byrott_tiles.py $(B4)
	touch $@
$(B4)/%.full.as: apps/byrott/tiles.inc.as apps/byrott/%.as | build
	mkdir -p $(B4)
	cat $^ > $@
$(B4)/logon.byr: $(B4)/logon.full.as tools/asc.py tools/mkbyr.py $(B4)/art.stamp
	$(PY) tools/asc.py $< $(B4)/logon.swf $(B4FONT) --title "Logon" --fps 30
	$(PY) tools/mkbyr.py $@ --name "Logon" --main $(B4)/logon.swf --icon apps/byrott/art/icon_about.png
$(B4)/launcher.byr: $(B4)/launcher.full.as tools/asc.py tools/mkbyr.py $(B4)/art.stamp
	$(PY) tools/asc.py $< $(B4)/launcher.swf $(BYRFONTS) --title "ByroTT" --fps 30
	$(PY) tools/mkbyr.py $@ --name "ByroTT Desktop" --main $(B4)/launcher.swf --icon apps/byrott/art/logo_small.png
$(B4)/setup.byr: apps/byrott/setup4.as tools/asc.py tools/mkbyr.py | build
	mkdir -p $(B4)
	$(PY) tools/asc.py $< $(B4)/setup.swf $(B4FONT) --title "ByroTT Setup" --fps 30
	$(PY) tools/mkbyr.py $@ --name "ByroTT Setup" --main $(B4)/setup.swf --icon apps/byrott/art/logo_small.png
$(B4)/cliprog.swf: apps/byrott/cliprog.as tools/asc.py | build
	mkdir -p $(B4)
	$(PY) tools/asc.py $< $@ $(B4FONT) --title "ByroTT CLI program" --fps 30
$(B4)/byr.swf: apps/byrott/incompat.as tools/asc.py | build
	mkdir -p $(B4)
	$(PY) tools/asc.py $< $@ $(B4FONT) --title "ByroTT 4.0" --fps 30
$(B4)/flashfs.bin: tools/mkfs.py $(B4)/logon.byr $(B4)/launcher.byr $(B4)/setup.byr $(B4)/cliprog.swf $(B4)/art.stamp \
                   build/apps/Maze.swf build/apps/FlashNotepad.swf build/apps/BallGame.swf $(B4ART)
	cp build/apps/Maze.swf $(B4)/store_maze.swf
	cp build/apps/FlashNotepad.swf $(B4)/store_flashnotepad.swf
	cp build/apps/BallGame.swf $(B4)/ballgame.swf
	$(PY) tools/mkfs.py $@ $(B4)/logon.byr $(B4)/launcher.byr $(B4)/setup.byr $(B4)/cliprog.swf $(B4)/tileset.png \
		$(B4)/tileset.txt $(B4)/boot_logo.png $(B4)/wall_sand.jpg $(B4)/icon_earth.png $(B4)/icon_earth_s.png \
		$(B4)/store_maze.swf $(B4)/store_flashnotepad.swf $(B4)/ballgame.swf $(B4ART)
# private/wallpapers/pyramids-planet.jpg stays out of the public build: a
# local build adds it as extra.bin (see tools/byrott4_private.py)
$(B4)/font.bin: host/make_font.py | build
	mkdir -p $(B4)
	$(PY) host/make_font.py $@
byrott4: $(B4)/byrott $(B4)/flashfs.bin $(B4)/font.bin $(B4)/byr.swf
.PHONY: byrott4

run: build/FlashOS.iso
	qemu-system-i386 -m 256 -vga std -cdrom $< -boot d

run-usb: build/FlashOS.iso
	qemu-system-i386 -m 256 -vga std -drive file=$<,format=raw

# ---- host simulator: the same kernel code, rendered to PNG files ----
build/sim: host/sim.c $(KSRC) kernel/kernel.h kernel/swf.h | build
	cc -DHOSTED -O2 -g -Ikernel -o $@ host/sim.c $(KSRC) -lm

build/s2test: boot/stage2.c host/s2test.c | build
	cc -DHOSTED_S2 -O1 -g -o $@ boot/stage2.c host/s2test.c

sim: build/sim build/flashfs.bin
	$(PY) host/make_font.py build/font.bin
	cd build && ./sim ../host/script.txt

build:
	mkdir -p build

clean:
	rm -rf build

.PHONY: all run run-usb sim clean
