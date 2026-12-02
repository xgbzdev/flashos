#!/bin/bash
# Build "ByroTT 4.0.iso" (ByroTT 4.0 "Mirage": Linux + the FlashOS player).
# Copyright (c) 2026 FlashOS. All rights reserved.
#
# Runs on Ubuntu 24.04 (GitHub Actions): it takes Ubuntu's Linux kernel and
# drivers, busybox, GRUB and e2fsprogs, and puts them together with the
# player built by "make byrott4":
#
#   ISO  /boot/vmlinuz            Linux
#        /boot/initrd.gz          the whole system (it runs from memory)
#        /boot/wall.img           a slot for private files (an empty archive
#                                 here; tools/byrott4_private.py fills it)
#        /boot/grub/grub.cfg      F8: ByroTT (Normal) / (Safe-Mode) / (CLI Mode)
#        /BYR.SWF                 on FlashOS: "This OS is not compatible"
#
# Needs: sudo apt-get install busybox-static grub-pc-bin grub-efi-amd64-bin
#        grub-common xorriso mtools zstd kmod e2fsprogs ca-certificates
set -euo pipefail
OUT=${1:-"ByroTT 4.0.iso"}
B4=build/byr4
W=$(mktemp -d)
ROOT=$W/root
ISO=$W/iso
mkdir -p "$ROOT" "$ISO/boot/grub"

# ---------------------------------------------------------------- the kernel
KPKG=$(apt-cache depends linux-image-generic | awk '/Depends: linux-image-[0-9]/{print $2; exit}')
KVER=${KPKG#linux-image-}
echo "kernel: $KVER"
# the .deb files are kept between builds (APT_CACHE), the mirror can be slow
KC=${APT_CACHE:-$W/debs}
mkdir -p "$KC"
( cd "$KC" && for p in "linux-image-$KVER" "linux-modules-$KVER" "linux-modules-extra-$KVER"; do
      ls ${p}_*.deb >/dev/null 2>&1 || apt-get download "$p"; done )
for p in "linux-image-$KVER" "linux-modules-$KVER" "linux-modules-extra-$KVER"; do dpkg-deb -x "$KC"/${p}_*.deb "$W/k"; done
cp "$W/k/boot/vmlinuz-$KVER" "$ISO/boot/vmlinuz"
chmod 644 "$ISO/boot/vmlinuz"

# only the drivers ByroTT needs (disks, CDs, USB, keyboards and mice,
# network cards, sound cards, the printer port, file systems)
KM="$W/k/lib/modules/$KVER/kernel"
MD="$ROOT/lib/modules/$KVER"
mkdir -p "$MD/kernel"
for p in drivers/ata drivers/scsi drivers/cdrom drivers/block/virtio_blk.ko.zst drivers/virtio \
         drivers/input drivers/hid drivers/usb/host drivers/usb/storage drivers/usb/core \
         drivers/net/ethernet/intel drivers/net/ethernet/realtek drivers/net/ethernet/amd \
         drivers/net/ethernet/broadcom/tg3.ko.zst drivers/net/virtio_net.ko.zst drivers/net/net_failover.ko.zst \
         drivers/net/mii.ko.zst drivers/net/phy drivers/ptp drivers/pps drivers/dca \
         drivers/net/ethernet/atheros drivers/net/ethernet/nvidia \
         sound/core sound/pci sound/hda sound/ac97_bus.ko.zst sound/soundcore.ko.zst sound/usb sound/x86 \
         drivers/parport drivers/char/lp.ko.zst drivers/usb/class \
         fs/isofs fs/ext4 fs/jbd2 fs/mbcache.ko.zst fs/fat fs/nls lib/crc16.ko.zst lib/libcrc32c.ko.zst \
         crypto drivers/i2c drivers/platform/x86/wmi.ko.zst drivers/acpi drivers/leds drivers/firmware \
         net/core drivers/net/ethernet/qualcomm lib \
         net/wireless net/mac80211 net/rfkill drivers/net/wireless/intel/iwlwifi drivers/net/wireless/ath \
         drivers/net/wireless/realtek drivers/net/wireless/ralink drivers/net/wireless/mediatek \
         drivers/net/wireless/broadcom/brcm80211 drivers/bcma drivers/ssb drivers/mmc; do
    [ -e "$KM/$p" ] || continue
    mkdir -p "$MD/kernel/$(dirname "$p")"
    cp -a "$KM/$p" "$MD/kernel/$(dirname "$p")/"
done
cp "$W/k/lib/modules/$KVER"/modules.{order,builtin,builtin.modinfo} "$MD/" 2>/dev/null || true
find "$MD" -name '*.ko.zst' -exec zstd -q -d --rm {} \;
depmod -b "$ROOT" "$KVER"

# ---------------------------------------------------------------- programs
mkdir -p "$ROOT"/{bin,sbin,etc,proc,sys,dev,run,tmp,data,cdrom,mnt,usr/bin,usr/sbin,usr/lib,usr/share/udhcpc,byrott,lib64,lib/x86_64-linux-gnu}
cp /bin/busybox "$ROOT/bin/busybox"
for a in $("$ROOT/bin/busybox" --list); do
    [ -e "$ROOT/bin/$a" ] || ln -s busybox "$ROOT/bin/$a"
done
# dynamic programs and their libraries (GRUB's installer, ext4 tools)
copy_prog() {
    local f=$1
    cp -L "$f" "$ROOT$f" 2>/dev/null || { mkdir -p "$ROOT$(dirname "$f")"; cp -L "$f" "$ROOT$f"; }
    for l in $(ldd "$f" | grep -o '/[^ ]*'); do
        [ -e "$ROOT$l" ] && continue
        mkdir -p "$ROOT$(dirname "$l")"
        cp -L "$l" "$ROOT$l"
    done
}
for p in /usr/sbin/wpa_supplicant /usr/sbin/wpa_cli /usr/sbin/grub-install /usr/bin/grub-mkimage /usr/sbin/grub-bios-setup /usr/sbin/grub-probe \
         /usr/bin/grub-editenv /sbin/mke2fs /sbin/e2fsck /sbin/blkid; do
    [ -e "$p" ] && copy_prog "$p" || echo "missing $p"
done
ln -sf mke2fs "$ROOT/sbin/mkfs.ext4"
# Wi-Fi firmware (the newest file of each Intel card, and the common others)
# (Ubuntu splits the firmware: linux-firmware and the packages it depends on)
FWP="linux-firmware $(apt-cache depends linux-firmware | awk '/Depends: linux-firmware/{print $2}' | sort -u | tr '\n' ' ')"
echo "firmware packages: $FWP"
( cd "$KC" && for p in $FWP; do ls ${p}_*.deb >/dev/null 2>&1 || apt-get download "$p" || true; done )
mkdir -p "$W/fw" "$ROOT/lib/firmware"
for p in $FWP; do for d in "$KC"/${p}_*.deb; do [ -f "$d" ] || continue
dpkg-deb --fsys-tarfile "$d" | tar -x -C "$W/fw" --wildcards \
    './lib/firmware/iwlwifi-*' './lib/firmware/ath9k_htc/*' './lib/firmware/ath10k/*' './lib/firmware/ath11k/*' \
    './lib/firmware/rtlwifi/*' './lib/firmware/rtw88/*' './lib/firmware/rtw89/*' './lib/firmware/mediatek/mt76*' \
    './lib/firmware/mediatek/WIFI_*' './lib/firmware/rt2870*' './lib/firmware/rt73*' './lib/firmware/brcm/brcmfmac43*' \
    './lib/firmware/regulatory.db*' './usr/lib/firmware/*' 2>/dev/null || true
done; done
[ -d "$W/fw/usr/lib/firmware" ] && { mkdir -p "$W/fw/lib/firmware"; cp -a "$W/fw/usr/lib/firmware/." "$W/fw/lib/firmware/"; }
F=$W/fw/lib/firmware
if [ -d "$F" ]; then
    ( cd "$F" && for pre in $(ls iwlwifi-* 2>/dev/null | sed -E 's/-[0-9]+\.ucode.*$//' | sort -u); do
          ls ${pre}-*.ucode* 2>/dev/null | sort -V | tail -1; done; ls iwlwifi-*.pnvm* 2>/dev/null ) > "$W/iwl.txt" || true
    for f in $(cat "$W/iwl.txt"); do cp -a "$F/$f" "$ROOT/lib/firmware/"; done
    for d in ath9k_htc ath10k ath11k rtlwifi rtw88 rtw89 mediatek brcm; do [ -d "$F/$d" ] && cp -a "$F/$d" "$ROOT/lib/firmware/"; done
    cp -a "$F"/rt2870* "$F"/rt73* "$F"/regulatory.db* "$ROOT/lib/firmware/" 2>/dev/null || true
    # ath11k is big: keep it only for the common cards
    rm -rf "$ROOT/lib/firmware/ath11k/IPQ"* "$ROOT/lib/firmware/ath11k/QCN"* 2>/dev/null || true
fi
du -sh "$ROOT/lib/firmware" || true

mkdir -p "$ROOT/usr/lib/grub"
cp -a /usr/lib/grub/i386-pc "$ROOT/usr/lib/grub/"
mkdir -p "$ROOT/usr/share/grub" && cp -a /usr/share/grub/* "$ROOT/usr/share/grub/" 2>/dev/null || true
mkdir -p "$ROOT/etc/default" && echo 'GRUB_DISTRIBUTOR=ByroTT' > "$ROOT/etc/default/grub"

# ---------------------------------------------------------------- ByroTT
cp $B4/byrott $B4/flashfs.bin $B4/font.bin "$ROOT/byrott/"
cp /etc/ssl/certs/ca-certificates.crt "$ROOT/byrott/certs.pem"
echo "nameserver 10.0.2.3" > "$ROOT/etc/resolv.conf"
echo "root:x:0:0:root:/:/bin/sh" > "$ROOT/etc/passwd"
echo "root:x:0:" > "$ROOT/etc/group"

cat > "$ROOT/usr/share/udhcpc/default.script" <<'EOF'
#!/bin/sh
# udhcpc: set the address, the gateway and the DNS server
case "$1" in
    deconfig) ip addr flush dev "$interface"; ip link set "$interface" up ;;
    bound|renew)
        ip addr flush dev "$interface"
        ip addr add "$ip/${mask:-24}" dev "$interface"
        [ -n "$router" ] && { ip route del default 2>/dev/null; for r in $router; do ip route add default via "$r" dev "$interface"; break; done; }
        : > /etc/resolv.conf
        for d in $dns; do echo "nameserver $d" >> /etc/resolv.conf; done
        echo "$ip" > /run/byrott/ip
        echo "[ OK ] Network: $interface $ip" >> /run/byrott/boot.log ;;
esac
EOF
chmod +x "$ROOT/usr/share/udhcpc/default.script"

cat > "$ROOT/init" <<'EOF'
#!/bin/sh
# ByroTT 4.0 "Mirage": Linux starts this; it starts the FlashOS player.
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
mount -t proc proc /proc
mount -t sysfs sys /sys
mount -t devtmpfs dev /dev
mkdir -p /dev/pts && mount -t devpts devpts /dev/pts
mount -t tmpfs run /run
mount -t tmpfs tmp /tmp
mkdir -p /run/byrott
log() { echo "$1" >> /run/byrott/boot.log; }
CLI=0; grep -q 'byrott.mode=cli' /proc/cmdline && CLI=1
SAFE=0; grep -q 'byrott.mode=safe' /proc/cmdline && SAFE=1
[ $CLI = 1 ] && echo "ByroTT 4.0 - Mirage: starting (CLI Mode)"

# drivers: the ones every PC needs, then the ones for the devices found
for m in ata_piix ata_generic pata_acpi ahci sd_mod sr_mod cdrom isofs ext4 vfat nls_cp437 nls_iso8859_1 \
         virtio_pci virtio_blk virtio_net virtio_input \
         ehci_pci ohci_pci uhci_hcd xhci_pci usb_storage usbhid hid_generic \
         i8042 atkbd psmouse evdev parport_pc lp; do modprobe -q $m 2>/dev/null; done
if [ $SAFE = 0 ]; then
    for a in $(cat /sys/bus/pci/devices/*/modalias 2>/dev/null) $(cat /sys/bus/usb/devices/*/modalias 2>/dev/null); do
        modprobe -q "$a" 2>/dev/null
    done
fi
log "[ OK ] Drivers loaded"
sleep 1

# the ByroTT CD (or USB stick) with the system files
for d in /dev/sr0 /dev/sr1 /dev/sd? /dev/vd?; do
    [ -b "$d" ] || continue
    if mount -t iso9660 -o ro "$d" /cdrom 2>/dev/null; then
        [ -f /cdrom/boot/vmlinuz ] && { log "[ OK ] ByroTT CD in $d"; break; }
        umount /cdrom
    fi
done

# the installed ByroTT disk (ext4, label BYROTT4)
P=$(blkid | grep 'LABEL="BYROTT4"' | head -1 | cut -d: -f1)
if [ -n "$P" ] && mount -t ext4 "$P" /data 2>/dev/null; then
    if [ -f /data/byrott4.installed ]; then
        echo "$P" > /run/byrott/datapart
        D=$(echo "$P" | sed -e 's/p[0-9]*$//' -e 's/[0-9]*$//')
        echo "$D" > /run/byrott/datadev
        log "[ OK ] Mounted /data ($P)"
    else
        umount /data
    fi
else
    log "[SKIP] ByroTT is not installed"
fi

# Wi-Fi: wpa_supplicant for the first Wi-Fi card, with the saved networks
WCONF=/run/byrott/wpa.conf
[ -d /data ] && [ -f /data/byrott4.installed ] && WCONF=/data/wifi.conf
WIF=""
for i in /sys/class/net/*; do [ -d "$i/wireless" ] && { WIF=${i##*/}; break; }; done
if [ $SAFE = 0 ] && [ -n "$WIF" ]; then
    [ -f $WCONF ] || printf 'ctrl_interface=/run/wpa_supplicant\nupdate_config=1\n' > $WCONF
    mkdir -p /run/wpa_supplicant
    ip link set "$WIF" up
    wpa_supplicant -B -i "$WIF" -c $WCONF -P /run/wpa.pid >/dev/null 2>&1 && log "[ OK ] Wi-Fi: $WIF" || log "[FAIL] Wi-Fi: $WIF"
fi

# the network (not in Safe Mode): DHCP in the background
if [ $SAFE = 0 ]; then
    touch /run/byrott/dhcp.busy
    (
        for i in /sys/class/net/*; do n=${i##*/}; [ "$n" = lo ] || ip link set "$n" up; done
        ip link set lo up
        sleep 1
        [ -n "$WIF" ] && sleep 5            # let Wi-Fi join a saved network
        for i in /sys/class/net/*; do
            n=${i##*/}; [ "$n" = lo ] && continue
            [ -d "$i/wireless" ] && ! grep -q 1 "$i/carrier" 2>/dev/null && continue
            udhcpc -i "$n" -n -q -t 4 -T 2 -s /usr/share/udhcpc/default.script >/dev/null 2>&1 && break
        done
        [ -s /run/byrott/ip ] || log "[FAIL] Network: no address (DHCP)"
        rm -f /run/byrott/dhcp.busy
    ) &
fi

# the player, for ever (it restarts if it stops); its messages also go to
# the serial port (for tests) and to /run/byrott/player.log
cd /tmp
S=/dev/null; [ -c /dev/ttyS0 ] && S=/dev/ttyS0
{ echo "--- init: boot.log"; cat /run/byrott/boot.log; ls -l /dev/fb* /dev/input /dev/snd 2>&1; } > $S 2>&1
while true; do
    /byrott/byrott 2>&1 | tee -a /run/byrott/player.log > $S
    if [ -f /run/byrott/power ]; then
        sync
        grep -q off /run/byrott/power && poweroff -f
        reboot -f
    fi
    sleep 1
done
EOF
chmod +x "$ROOT/init"

# the installed disk's GRUB menu (the CD's is below)
grub_cfg() {   # $1 = how to find the files
cat <<EOF
# ByroTT 4.0 "Mirage" - press F8 while it starts for the boot options
$1
insmod all_video
insmod gfxterm
set gfxmode=1024x768x32,1024x768,auto
set timeout_style=hidden
set timeout=2
set default=0
menuentry "ByroTT (Normal)" {
    set gfxpayload=1024x768x32,1024x768,keep
    linux /boot/vmlinuz quiet loglevel=3 fbcon=nodefer console=ttyS0,115200 console=tty0 vt.global_cursor_default=0 byrott.mode=normal
    initrd /boot/initrd.gz /boot/wall.img
}
submenu "ByroTT boot options" --hotkey=f8 {
    menuentry "ByroTT (Normal)" {
        set gfxpayload=1024x768x32,1024x768,keep
        linux /boot/vmlinuz quiet loglevel=3 fbcon=nodefer console=ttyS0,115200 console=tty0 vt.global_cursor_default=0 byrott.mode=normal
        initrd /boot/initrd.gz /boot/wall.img
    }
    menuentry "ByroTT (Safe-Mode)" {
        set gfxpayload=800x600x32,800x600,keep
        linux /boot/vmlinuz quiet loglevel=3 fbcon=nodefer console=ttyS0,115200 console=tty0 vt.global_cursor_default=0 byrott.mode=safe
        initrd /boot/initrd.gz /boot/wall.img
    }
    menuentry "ByroTT (CLI Mode)" {
        set gfxpayload=1024x768x32,1024x768,keep
        linux /boot/vmlinuz loglevel=7 console=ttyS0,115200 console=tty0 byrott.mode=cli
        initrd /boot/initrd.gz /boot/wall.img
    }
}
EOF
}
grub_cfg 'search --no-floppy --label BYROTT4 --set=root' > "$ROOT/byrott/grub-disk.cfg"
grub_cfg 'search --no-floppy --file /boot/byrott4.cd --set=root' > "$ISO/boot/grub/grub.cfg"
echo "ByroTT 4.0 - Mirage" > "$ISO/boot/byrott4.cd"

# ---------------------------------------------------------------- the ISO
( cd "$ROOT" && find . | cpio -o -H newc --quiet | gzip -6 ) > "$ISO/boot/initrd.gz"
python3 tools/byrott4_private.py --empty "$ISO/boot/wall.img"
cp $B4/byr.swf "$ISO/BYR.SWF"
[ -f $B4/ubuntu-sounds-copyright.txt ] && cp $B4/ubuntu-sounds-copyright.txt "$ISO/SOUNDS.TXT"
cat > "$ISO/README.TXT" <<'EOF'
ByroTT 4.0 - Mirage
Start the computer from this CD (BIOS or UEFI). Press F8 while it starts for
ByroTT (Normal), ByroTT (Safe-Mode) and ByroTT (CLI Mode).
Linux + the FlashOS player.
Start-up sound: the Ubuntu login sound (Canonical Ltd., CC BY-SA, ubuntu-sounds).
EOF
grub-mkrescue -o "$OUT" "$ISO" -- -volid BYROTT4 2>&1 | tail -3
ls -l "$OUT" "$ISO/boot"
du -sh "$ROOT"
