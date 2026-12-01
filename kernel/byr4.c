/* ByroTT 4.0 "Mirage" (Linux edition): start-up, the boot screen, the
 * app loop (logon.byr -> launcher.byr, apps in windows), .byr packages,
 * Setup's disk list and installing ByroTT on a hard disk.
 * Copyright (c) 2026 FlashOS. All rights reserved.
 *
 * Boot modes (GRUB, F8): byrott.mode=normal | safe | cli on the kernel line.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <linux/fs.h>
#include "kernel.h"
#include "audio.h"
#include "swf.h"
#include "byr4.h"
void render_init(void);

/* ================================================================ start-up */
static char sysroot[128] = "/byrott";
static int mode_safe, mode_cli, installed;
const char *byr4_root(void) { return sysroot; }
int byr4_safe_mode(void) { return mode_safe; }
int byr4_cli_mode(void) { return mode_cli; }
int byr4_installed_disk(void) { return installed; }

static FILE *script;
static struct { u32 t; char kind[8]; char arg[160]; } sline;
static int sline_ok;

void byr4_start(const char *r) {
    snprintf(sysroot, sizeof sysroot, "%s", r);
    char cmd[1024] = "";
    const char *m = getenv("BYR_MODE");
    FILE *f = fopen("/proc/cmdline", "r");
    if (f) { if (!fgets(cmd, sizeof cmd, f)) cmd[0] = 0; fclose(f); }
    if (strstr(cmd, "byrott.mode=safe") || (m && !strcmp(m, "safe"))) mode_safe = 1;
    if (strstr(cmd, "byrott.mode=cli") || (m && !strcmp(m, "cli"))) mode_cli = 1;
    struct stat st;
    installed = !stat("/data/byrott4.installed", &st) || getenv("BYR_INSTALLED");
    const char *s = getenv("BYR_SCRIPT");
    if (s) script = fopen(s, "r");
}
void byr4_unmount_data(void) {
    sync();
    if (installed) umount2("/data", MNT_DETACH);
}

/* test scripts:  <ms> key <linux code> | type <text> | mouse <x> <y> |
 *                mdown | mup | wheel <n> | alttab | shot <name> | end      */
static int ascii_key(int c, int *shift) {
    static const char *lo = "\0\0331234567890-=\b\tqwertyuiop[]\n\0asdfghjkl;'`\0\\zxcvbnm,./";
    static const char *hi = "\0\033!@#$%^&*()_+\b\tQWERTYUIOP{}\n\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";
    *shift = 0;
    if (c == ' ') return 57;
    for (int i = 2; i < 54; i++) {
        if (lo[i] == c) return i;
        if (hi[i] == c) { *shift = 1; return i; }
    }
    return 0;
}
void byr4_script_tick(void) {
    static int busy;
    if (!script || busy) return;
    busy = 1;
    for (;;) {
        if (!sline_ok) {
            char line[256];
            if (!fgets(line, sizeof line, script)) { fclose(script); script = NULL; break; }
            line[strcspn(line, "\r\n")] = 0;
            sline.arg[0] = 0;
            if (sscanf(line, "%u %7s %159[^\n]", &sline.t, sline.kind, sline.arg) < 2) continue;
            sline_ok = 1;
        }
        if (plat_ms() < sline.t) break;
        sline_ok = 0;
        const char *k = sline.kind, *a = sline.arg;
        if (!strcmp(k, "shot")) {
            char p[256];
            snprintf(p, sizeof p, "shot_%s.ppm", a);
            byr4_screenshot(p);
            fprintf(stderr, "  [%6u ms] %s\n", plat_ms(), p);
        } else if (!strcmp(k, "end")) {
            fprintf(stderr, "  [%6u ms] end\n", plat_ms());
            exit(0);
        } else if (!strcmp(k, "key")) {
            int c = atoi(a);
            byr4_inject_key(c, 1); byr4_inject_key(c, 0);
        } else if (!strcmp(k, "down")) byr4_inject_key(atoi(a), 1);
        else if (!strcmp(k, "up")) byr4_inject_key(atoi(a), 0);
        else if (!strcmp(k, "alttab")) { byr4_inject_key(56, 1); byr4_inject_key(15, 1); byr4_inject_key(15, 0); byr4_inject_key(56, 0); }
        else if (!strcmp(k, "type")) {
            for (const char *p = a; *p; p++) {
                int sh, code;
                if (*p == '\\' && p[1] == 'n') { code = 28; sh = 0; p++; }
                else code = ascii_key(*p, &sh);
                if (!code) continue;
                if (sh) byr4_inject_key(42, 1);
                byr4_inject_key(code, 1); byr4_inject_key(code, 0);
                if (sh) byr4_inject_key(42, 0);
            }
        } else if (!strcmp(k, "mouse")) { int x = 0, y = 0; sscanf(a, "%d %d", &x, &y); byr4_inject_mouse(x, y, 0); }
        else if (!strcmp(k, "mdown")) { int x, y, b; plat_mouse(&x, &y, &b); byr4_inject_mouse(x, y, 1); }
        else if (!strcmp(k, "mup")) { int x, y, b; plat_mouse(&x, &y, &b); byr4_inject_mouse(x, y, 0); }
        else if (!strcmp(k, "wheel")) byr4_inject_wheel(atoi(a));
    }
    busy = 0;
}

/* ================================================================ drawing */
void byr4_draw_text(int x, int y, const char *s, u32 col, int sc) {
    const u8 *font = plat_font();
    for (; *s; s++, x += 8 * sc) {
        const u8 *g = font + (u8)*s * 16;
        for (int r = 0; r < 16; r++)
            for (int b = 0; b < 8; b++)
                if (g[r] & (0x80 >> b)) video_fill(x + b * sc, y + r * sc, sc, sc, col);
    }
}
static void blit(const bitmap *b, int x0, int y0) {
    u32 *bb = video_bb();
    for (int y = 0; y < b->h; y++) {
        int sy = y0 + y;
        if (sy < 0 || sy >= scr_h) continue;
        for (int x = 0; x < b->w; x++) {
            int sx = x0 + x;
            if (sx < 0 || sx >= scr_w) continue;
            u32 s = b->px[y * b->w + x], a = s >> 24;
            if (!a) continue;
            u32 d = bb[sy * scr_w + sx];
            if (a < 255) {
                u32 r = (((s >> 16) & 255) * a + ((d >> 16) & 255) * (255 - a)) / 255;
                u32 g = (((s >> 8) & 255) * a + ((d >> 8) & 255) * (255 - a)) / 255;
                u32 bl = ((s & 255) * a + (d & 255) * (255 - a)) / 255;
                s = 0xFF000000u | (r << 16) | (g << 8) | bl;
            }
            bb[sy * scr_w + sx] = s | 0xFF000000u;
        }
    }
}
static bitmap *load_png(const char *name) {
    kfile f;
    if (!fs_find(name, &f)) return NULL;
    return image_decode_file(f.data, f.size);
}
static void disc(int cx, int cy, int r, u32 col) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r) video_fill(cx + x, cy + y, 1, 1, col);
}

/* ================================================================ boot screen */
/* sand, the ByroTT logo, and four dots under it that light up in turn
 * (as Ubuntu's); the start-up sound plays (not in Safe Mode) */
#define SAND 0xFFD8BC8Cu
#define SAND_DOT 0xFFB89868u
static void boot_screen(u32 ms) {
    bitmap *logo = load_png("boot_logo.png");
    int cx = scr_w / 2, cy = scr_h / 2 - 30;
    int sound = 0;
    if (!mode_safe && audio_init()) {
        music_forget();
        sound = !kstricmp(music_open("startup.mp3"), "ok");
    }
    u32 t0 = plat_ms();
    while (plat_ms() - t0 < ms) {
        u32 t = plat_ms() - t0;
        video_fill(0, 0, scr_w, scr_h, mode_safe ? 0xFF000000u : SAND);
        if (logo) blit(logo, cx - logo->w / 2, cy - logo->h / 2);
        int lit = (int)(t / 300) % 4;
        for (int i = 0; i < 4; i++) disc(cx - 45 + i * 30, cy + 130, 6, i == lit ? 0xFFFFFFFFu : SAND_DOT);
        if (mode_safe) byr4_draw_text(cx - 9 * 8, cy + 170, "Safe Mode", 0xFFFFFFFFu, 2);
        video_present(0, 0, scr_w, scr_h);
        if (sound) { music_tick(); audio_pump(); }
        plat_poll();
        plat_sleep(16);
    }
    if (sound) {   /* let the jingle finish */
        u32 t1 = plat_ms();
        while (music_playing() && !music_done() && plat_ms() - t1 < 8000) {
            music_tick(); audio_pump(); plat_poll();
            u32 t = plat_ms() - t0;   /* the dots go on while it plays */
            video_fill(0, 0, scr_w, scr_h, SAND);
            if (logo) blit(logo, cx - logo->w / 2, cy - logo->h / 2);
            for (int i = 0; i < 4; i++) disc(cx - 45 + i * 30, cy + 130, 6, i == (int)(t / 300) % 4 ? 0xFFFFFFFFu : SAND_DOT);
            video_present(0, 0, scr_w, scr_h);
            plat_sleep(16);
        }
        music_stop();
    }
}

/* ================================================================ .byr packages */
/* "BYR1", u32 count, then count x { u16 name length, name, u32 size, data }.
 * manifest.txt says name=, icon=, main= (the SWF; app.swf if not given). */
static u32 le32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
int byr_unpack(const u8 *d, u32 n, const char *want, const u8 **out, u32 *outn) {
    if (n < 8 || memcmp(d, "BYR1", 4)) return 0;
    char mainname[64] = "app.swf";
    if (!want) {
        const u8 *m;
        u32 mn;
        if (byr_unpack(d, n, "manifest.txt", &m, &mn)) {
            for (u32 i = 0; i + 5 < mn; i++)
                if ((i == 0 || m[i - 1] == '\n') && !memcmp(m + i, "main=", 5)) {
                    u32 k = 0;
                    i += 5;
                    while (i < mn && m[i] != '\n' && m[i] != '\r' && k < 63) mainname[k++] = (char)m[i++];
                    mainname[k] = 0;
                    break;
                }
        }
        want = mainname;
    }
    u32 cnt = le32(d + 4), p = 8;
    for (u32 i = 0; i < cnt && p + 2 <= n; i++) {
        u32 nl = d[p] | (d[p + 1] << 8);
        p += 2;
        if (p + nl + 4 > n) return 0;
        const u8 *nm = d + p;
        p += nl;
        u32 sz = le32(d + p);
        p += 4;
        if (p + sz > n) return 0;
        if (nl == strlen(want) && !kstrnicmp((const char *)nm, want, nl)) { *out = d + p; *outn = sz; return 1; }
        p += sz;
    }
    return 0;
}

static u8 *runbuf;
static u32 runcap;
static void *run_alloc(u32 n) {
    if (n > runcap) { free(runbuf); runbuf = malloc(n); runcap = runbuf ? n : 0; }
    return runbuf;
}
const u8 *byr4_find_app(const char *name, u32 *size) {
    kfile f;
    const u8 *d = NULL;
    u32 n = 0;
    if (fs_find(name, &f)) { d = f.data; n = f.size; }
    else d = docs_read(name, &n, run_alloc);
    if (!d) return NULL;
    const u8 *s;
    u32 sn;
    if (byr_unpack(d, n, NULL, &s, &sn)) { d = s; n = sn; }
    if (n < 8 || !((d[0] == 'F' || d[0] == 'C' || d[0] == 'Z') && d[1] == 'W' && d[2] == 'S')) return NULL;
    *size = n;
    return d;
}

/* ================================================================ app loop */
extern int quit_requested, swf_window, swf_locked;
extern const char *swf_window_title;
static char launch_arg[256], run_req[64], next_app[64];
u32 byr_win_color = 0xFFFF8C1Au;
static int power_req;
const char *byr_launch_arg(void) { return launch_arg; }
int byr_installed(void) { return installed; }
void byr_run(const char *name, const char *back, u32 color) {
    if (color) byr_win_color = 0xFF000000u | color;
    kstrcpy(run_req, name, sizeof run_req);
    kstrcpy(launch_arg, back, sizeof launch_arg);
    quit_requested = 1;
}
void byr_next(const char *name, const char *arg) {
    kstrcpy(next_app, name, sizeof next_app);
    kstrcpy(launch_arg, arg ? arg : "", sizeof launch_arg);
    quit_requested = 1;
}
void byr_power(int what) { power_req = what; quit_requested = 1; }
static void after_play(void) {
    if (power_req == 1) plat_reboot();
    if (power_req == 2) plat_poweroff();
}

static void play_windowed(const char *name) {
    u32 size;
    const u8 *data = byr4_find_app(name, &size);
    if (!data) { kstrcpy(launch_arg + kstrlen(launch_arg), "|not a SWF file", 64); return; }
    const char *err = NULL;
    swf_window = 1;
    swf_window_title = !kstricmp(name, "ballgame.swf") ? "Ball Game v2.0" : name;
    swf_play(data, size, &err);
    swf_window = 0;
    if (err) {
        u32 l = kstrlen(launch_arg);
        kstrcpy(launch_arg + l, "|", 2);
        kstrcpy(launch_arg + l + 1, err, sizeof launch_arg - l - 1);
    }
}

static void app_missing(const char *name) {
    for (;;) {
        video_fill(0, 0, scr_w, scr_h, 0xFF000000u);
        int x = scr_w / 2 - 300, y = scr_h / 2 - 60;
        byr4_draw_text(x, y, "Byrott Is Not Found Or Installation", 0xFFFFFFFFu, 2);
        byr4_draw_text(x, y + 34, "Gone Wrong", 0xFFFFFFFFu, 2);
        byr4_draw_text(x, y + 68, "Missing:", 0xFFFFFFFFu, 2);
        byr4_draw_text(x + 160, y + 68, name, 0xFFFFFFFFu, 2);
        byr4_draw_text(x, y + 120, "Restart with F8 > ByroTT (CLI Mode) to repair it.", 0xFFFFFFFFu, 1);
        video_present(0, 0, scr_w, scr_h);
        plat_sleep(500);
    }
}

void kmain(void) {
    u32 hsize;
    void *heap = plat_heap(&hsize);
    heap_init(heap, hsize);
    plat_init();
    video_init();
    render_init();
    if (mode_cli) { cli_main(); return; }
    cd_scan();
    boot_screen(getenv("BYR_FAST") ? 300 : 2600);
    kstrcpy(next_app, installed ? "logon.byr" : "setup.byr", sizeof next_app);
    char cur[64] = "";
    for (;;) {
        if (next_app[0]) { kstrcpy(cur, next_app, sizeof cur); next_app[0] = 0; }
        u32 size;
        const u8 *data = byr4_find_app(cur, &size);
        if (!data) app_missing(cur);
        run_req[0] = 0;
        power_req = 0;
        const char *err = NULL;
        swf_locked = 1;
        swf_window_title = NULL;
        swf_play(data, size, &err);
        swf_locked = 0;
        after_play();
        if (run_req[0]) { play_windowed(run_req); continue; }
        if (!next_app[0]) launch_arg[0] = 0;
    }
}

/* ================================================================ disks + Setup */
typedef struct { char dev[32]; u32 mb; char model[41]; } sdisk;
static sdisk disks[8];
static int ndisks = -1;
static void scan_disks(void) {
    ndisks = 0;
    DIR *d = opendir("/sys/block");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && ndisks < 8) {
        const char *n = e->d_name;
        if (strncmp(n, "sd", 2) && strncmp(n, "hd", 2) && strncmp(n, "vd", 2) && strncmp(n, "nvme", 4) && strncmp(n, "mmcblk", 6)) continue;
        char p[300], v[64] = "";
        snprintf(p, sizeof p, "/sys/block/%s/size", n);
        FILE *f = fopen(p, "r");
        unsigned long long sect = 0;
        if (f) { if (fscanf(f, "%llu", &sect) != 1) sect = 0; fclose(f); }
        if (sect < 2048ull * 1024) continue;              /* under 1 GB */
        snprintf(p, sizeof p, "/sys/block/%s/device/model", n);
        f = fopen(p, "r");
        if (f) { if (!fgets(v, sizeof v, f)) v[0] = 0; fclose(f); }
        v[strcspn(v, "\r\n")] = 0;
        for (int k = (int)strlen(v) - 1; k >= 0 && v[k] == ' '; k--) v[k] = 0;
        snprintf(disks[ndisks].dev, sizeof disks[ndisks].dev, "/dev/%s", n);
        disks[ndisks].mb = (u32)(sect / 2048);
        snprintf(disks[ndisks].model, sizeof disks[ndisks].model, "%s", v[0] ? v : n);
        ndisks++;
    }
    closedir(d);
}
int byr_disk_count(void) { if (ndisks < 0) scan_disks(); return ndisks; }
u32 byr_disk_mb(int i) { return i >= 0 && i < byr_disk_count() ? disks[i].mb : 0; }
const char *byr_disk_model(int i) { return i >= 0 && i < byr_disk_count() ? disks[i].model : ""; }

/* a box drawn by the system while it installs (the SWF waits) */
static void inst_box(const char *l1, const char *l2, int pct) {
    int bx = scr_w / 2 - 360, by = scr_h / 2 - 120, bw = 720, bh = 240;
    video_fill(bx - 4, by - 4, bw + 8, bh + 8, 0xFF000000u);
    video_fill(bx, by, bw, bh, 0xFF00E0E8u);
    video_fill(bx + 4, by + 4, bw - 8, bh - 8, 0xFF000000u);
    byr4_draw_text(bx + 24, by + 24, "INSTALLING PLEASE DO NOT SHUT DOWN...", 0xFF00E0E8u, 2);
    byr4_draw_text(bx + 24, by + 80, l1, 0xFFFFFFFFu, 1);
    byr4_draw_text(bx + 24, by + 104, l2, 0xFFE0E0E0u, 1);
    if (pct >= 0) {
        video_fill(bx + 24, by + 170, bw - 48, 28, 0xFF003438u);
        video_fill(bx + 24, by + 170, (bw - 48) * pct / 100, 28, 0xFF00E0E8u);
    }
    video_present(bx - 4, by - 4, bw + 8, bh + 8);
}
static int sh(const char *cmd) {
    int r = system(cmd);
    if (r) fprintf(stderr, "byrott: '%s' failed (%d)\n", cmd, r);
    return r == 0;
}
static const char *partdev(const char *dev, char *out) {   /* /dev/sda -> /dev/sda1, nvme0n1 -> nvme0n1p1 */
    int digit = dev[strlen(dev) - 1] >= '0' && dev[strlen(dev) - 1] <= '9';
    sprintf(out, "%s%s1", dev, digit ? "p" : "");
    return out;
}

/* Setup: partition the disk (one partition), format it (ext4, label
 * BYROTT4), copy the system and install GRUB. "ok" or what went wrong. */
const char *byr_install(int i) {
    if (i < 0 || i >= byr_disk_count()) return "that drive is not there";
    const char *dev = disks[i].dev;
    char part[48], cmd[512];
    partdev(dev, part);
    /* the system files come from the CD (or the disk ByroTT runs from) */
    const char *src = NULL;
    struct stat st;
    if (!stat("/cdrom/boot/vmlinuz", &st)) src = "/cdrom";
    else if (!stat("/data/boot/vmlinuz", &st)) src = "/data";
    if (!src) return "start the computer from the ByroTT CD to install";
    if (installed && !strcmp(src, "/data")) return "ByroTT is already installed here";
    inst_box("Preparing the drive...", disks[i].model, 5);
    /* one Linux partition over the whole disk, from 1 MB */
    int fd = open(dev, O_RDWR);
    if (fd < 0) return "cannot open the drive";
    static u8 z[1 << 20];
    memset(z, 0, sizeof z);
    if (pwrite(fd, z, sizeof z, 0) != (ssize_t)sizeof z) { close(fd); return "cannot write the drive"; }
    u8 mbr[512];
    memset(mbr, 0, 512);
    u32 total = disks[i].mb * 2048u, start = 2048, count = total - start;
    u8 *pe = mbr + 446;
    pe[0] = 0x80;                       /* bootable */
    pe[1] = 0xFE; pe[2] = 0xFF; pe[3] = 0xFF;
    pe[4] = 0x83;                       /* Linux */
    pe[5] = 0xFE; pe[6] = 0xFF; pe[7] = 0xFF;
    memcpy(pe + 8, &start, 4);
    memcpy(pe + 12, &count, 4);
    u32 sig = 0xB7770000u | (plat_ms() & 0xFFFF);
    memcpy(mbr + 440, &sig, 4);
    mbr[510] = 0x55; mbr[511] = 0xAA;
    int ok = pwrite(fd, mbr, 512, 0) == 512;
    fsync(fd);
    ioctl(fd, BLKRRPART, 0);
    close(fd);
    if (!ok) return "cannot write the drive";
    for (int t = 0; t < 50 && stat(part, &st); t++) plat_sleep(100);
    inst_box("Formatting the drive...", part, 20);
    snprintf(cmd, sizeof cmd, "/sbin/mke2fs -q -F -t ext4 -L BYROTT4 %s", part);
    if (!sh(cmd)) return "formatting failed";
    inst_box("Copying ByroTT...", "", 45);
    mkdir("/mnt", 0755);
    mkdir("/mnt/t", 0755);
    if (mount(part, "/mnt/t", "ext4", 0, NULL)) return "cannot use the new partition";
    snprintf(cmd, sizeof cmd, "mkdir -p /mnt/t/boot/grub /mnt/t/docs && cp %s/boot/vmlinuz %s/boot/initrd.gz /mnt/t/boot/ "
                              "&& (cp %s/boot/wall.img /mnt/t/boot/ 2>/dev/null; true)", src, src, src);
    ok = sh(cmd);
    if (ok) {
        snprintf(cmd, sizeof cmd, "cp %s/grub-disk.cfg /mnt/t/boot/grub/grub.cfg", sysroot);
        ok = sh(cmd);
    }
    if (ok) ok = sh("echo 'ByroTT 4.0 - Mirage' > /mnt/t/byrott4.installed");
    /* the documents of the CD session (tried without installing) come along */
    if (ok && !installed) sh("cp /tmp/docs/* /mnt/t/docs/ 2>/dev/null; true");
    inst_box("Installing the boot loader (GRUB)...", "", 75);
    if (ok) {
        snprintf(cmd, sizeof cmd, "/usr/sbin/grub-install --target=i386-pc --boot-directory=/mnt/t/boot "
                                  "--modules='part_msdos ext2 all_video gfxterm' %s", dev);
        ok = sh(cmd);
    }
    sync();
    umount("/mnt/t");
    if (!ok) return "copying the system failed";
    inst_box("Done.", "", 100);
    return "ok";
}

/* Delete ByroTT: the disk is wiped (FlashOS is discontinued) */
const char *byr_uninstall(void) {
    if (!installed) return "ByroTT is not installed";
    char dev[64] = "";
    FILE *f = fopen("/run/byrott/datadev", "r");
    if (f) { if (!fgets(dev, sizeof dev, f)) dev[0] = 0; fclose(f); }
    dev[strcspn(dev, "\r\n")] = 0;
    if (!dev[0]) return "cannot find ByroTT's disk";
    byr4_unmount_data();
    int fd = open(dev, O_WRONLY);
    if (fd < 0) return "cannot open the disk";
    static u8 z[4 << 20];
    int ok = pwrite(fd, z, sizeof z, 0) == (ssize_t)sizeof z;
    fsync(fd);
    close(fd);
    installed = 0;
    return ok ? "ok" : "cannot write the disk";
}
