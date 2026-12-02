/* ByroTT 4.0: the FlashOS player as a Linux program.
 * Copyright (c) 2026 FlashOS. All rights reserved.
 *
 * Linux does the hardware (drivers, memory, network, disks); this file
 * connects the player to it:
 *   screen     /dev/fb0 (the framebuffer GRUB set up, via simpledrm/fbdev)
 *   keyboard   /dev/input/event* (evdev), grabbed so the text console
 *   mouse      does not see the keys; mice and tablets (absolute)
 *   sound      ALSA (kernel/audio.c, LINUXOS part)
 *   network    sockets + OpenSSL (https)  - net_* functions below
 *   files      documents in /data/docs (the installed disk) or /tmp/docs
 *   disks      /sys/block for Setup; install writes the disk with GRUB
 *   CDs        /dev/sr* read for kernel/cdfs.c (game CDs)
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <time.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/reboot.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/mount.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <poll.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#undef KEY_UP
#undef KEY_DOWN
#undef KEY_ESC
#undef KEY_F12
#define LK_UP 103
#define LK_DOWN 108
#include "kernel.h"
#include "byr4.h"

void kmain(void);

#define ROOT "/byrott"           /* the system files (from the initramfs) */
#define DATA "/data"             /* the installed disk, when there is one */

/* ================================================================ screen */
static bootinfo_t bi;
static u8 *fbmem, *fsdata, font[4096];
static int fbfd = -1, ttyfd = -1;

static void screen_open(void) {
    fbfd = open("/dev/fb0", O_RDWR);
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (fbfd >= 0 && !ioctl(fbfd, FBIOGET_VSCREENINFO, &v)) {
        /* make the framebuffer the active screen now (a quiet boot printed
         * nothing, so the text console may never have set it up) */
        v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
        ioctl(fbfd, FBIOPUT_VSCREENINFO, &v);
        ioctl(fbfd, FBIOGET_VSCREENINFO, &v);
    }
    if (fbfd >= 0 && !ioctl(fbfd, FBIOGET_VSCREENINFO, &v) && !ioctl(fbfd, FBIOGET_FSCREENINFO, &f)) {
        bi.w = (u16)v.xres;
        bi.h = (u16)v.yres;
        bi.bpp = (u8)v.bits_per_pixel;
        bi.pitch = (u16)f.line_length;
        fbmem = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd, 0);
        if (fbmem == MAP_FAILED) fbmem = NULL;
    }
    if (!fbmem) {   /* no framebuffer (tests): draw into memory */
        const char *e = getenv("BYR_SIZE");
        int w = 1024, h = 768;
        if (e) sscanf(e, "%dx%d", &w, &h);
        bi.w = (u16)w; bi.h = (u16)h; bi.bpp = 32; bi.pitch = (u16)(w * 4);
        fbmem = calloc((size_t)w * h, 4);
    }
    /* the text console must not draw over us */
    ttyfd = open("/dev/tty1", O_RDWR);
    if (ttyfd < 0) ttyfd = open("/dev/tty0", O_RDWR);
    if (ttyfd >= 0) ioctl(ttyfd, KDSETMODE, KD_GRAPHICS);
}
void byr4_text_console(int on) {   /* back to the text console (power off messages) */
    if (ttyfd >= 0) ioctl(ttyfd, KDSETMODE, on ? KD_TEXT : KD_GRAPHICS);
}
/* the screen as it is now, as a PPM (tests, "screenshot") */
int byr4_screenshot(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", bi.w, bi.h);
    for (int y = 0; y < bi.h; y++)
        for (int x = 0; x < bi.w; x++) {
            u8 *p = fbmem + y * bi.pitch + x * (bi.bpp / 8);
            fputc(p[2], f); fputc(p[1], f); fputc(p[0], f);
        }
    fclose(f);
    return 1;
}

/* ================================================================ time */
static struct timespec t0;
u32 plat_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000);
}
const char *plat_clock_name(void) { return "Linux monotonic clock"; }
void plat_sleep(u32 ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000};
    nanosleep(&t, NULL);
}
void plat_rtc(int *h, int *m, int *s, int *day, int *mon, int *year) {
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    *h = tm.tm_hour; *m = tm.tm_min; *s = tm.tm_sec;
    *day = tm.tm_mday; *mon = tm.tm_mon + 1; *year = tm.tm_year + 1900;
}

/* ================================================================ input */
/* Linux key codes 1..88 are the PC's scancode set 1, so the keyboard code
 * of the PC version (plat_pc.c) is used as it is. */
#define NK 0x57
static const char us_lo[NK] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0, 'a', 's',
    'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' ', [0x56] = '\\'};
static const char us_hi[NK] = {
    0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0, 'A', 'S',
    'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
    'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' ', [0x56] = '|'};
/* keyboard layouts: what differs from US. Latin-1 characters (the text
 * engine is 8-bit). sc, normal, Shift, AltGr, Shift+AltGr */
typedef struct { u8 sc, lo, hi, ag, ags; } kov;
static const kov L_UK[] = {{0x03, '2', '"', 0, 0}, {0x04, '3', 0xA3, 0, 0}, {0x28, '\'', '@', 0, 0}, {0x2B, '#', '~', 0, 0},
    {0x29, '`', 0xAC, '|', 0}, {0x56, '\\', '|', 0, 0}, {0}};
static const kov L_IT[] = {{0x29, '\\', '|', 0, 0}, {0x03, '2', '"', 0, 0}, {0x04, '3', 0xA3, 0, 0}, {0x07, '6', '&', 0, 0},
    {0x08, '7', '/', 0, 0}, {0x09, '8', '(', 0, 0}, {0x0A, '9', ')', 0, 0}, {0x0B, '0', '=', 0, 0},
    {0x0C, '\'', '?', '`', 0}, {0x0D, 0xEC, '^', '~', 0}, {0x1A, 0xE8, 0xE9, '[', '{'}, {0x1B, '+', '*', ']', '}'},
    {0x27, 0xF2, 0xE7, '@', 0}, {0x28, 0xE0, 0xB0, '#', 0}, {0x2B, 0xF9, 0xA7, 0, 0},
    {0x33, ',', ';', 0, 0}, {0x34, '.', ':', 0, 0}, {0x35, '-', '_', 0, 0}, {0x56, '<', '>', 0, 0}, {0}};
static const kov L_DE[] = {{0x15, 'z', 'Z', 0, 0}, {0x2C, 'y', 'Y', 0, 0}, {0x29, '^', 0xB0, 0, 0},
    {0x03, '2', '"', 0xB2, 0}, {0x04, '3', 0xA7, 0xB3, 0}, {0x07, '6', '&', 0, 0}, {0x08, '7', '/', '{', 0},
    {0x09, '8', '(', '[', 0}, {0x0A, '9', ')', ']', 0}, {0x0B, '0', '=', '}', 0}, {0x0C, 0xDF, '?', '\\', 0},
    {0x0D, 0xB4, '`', 0, 0}, {0x10, 'q', 'Q', '@', 0}, {0x1A, 0xFC, 0xDC, 0, 0}, {0x1B, '+', '*', '~', 0},
    {0x27, 0xF6, 0xD6, 0, 0}, {0x28, 0xE4, 0xC4, 0, 0}, {0x2B, '#', '\'', 0, 0},
    {0x33, ',', ';', 0, 0}, {0x34, '.', ':', 0, 0}, {0x35, '-', '_', 0, 0}, {0x56, '<', '>', '|', 0}, {0}};
static const kov L_FR[] = {{0x29, 0xB2, 0, 0, 0}, {0x02, '&', '1', 0, 0}, {0x03, 0xE9, '2', '~', 0}, {0x04, '"', '3', '#', 0},
    {0x05, '\'', '4', '{', 0}, {0x06, '(', '5', '[', 0}, {0x07, '-', '6', '|', 0}, {0x08, 0xE8, '7', '`', 0},
    {0x09, '_', '8', '\\', 0}, {0x0A, 0xE7, '9', '^', 0}, {0x0B, 0xE0, '0', '@', 0}, {0x0C, ')', 0xB0, ']', 0},
    {0x0D, '=', '+', '}', 0}, {0x10, 'a', 'A', 0, 0}, {0x11, 'z', 'Z', 0, 0}, {0x1A, '^', 0xA8, 0, 0},
    {0x1B, '$', 0xA3, 0xA4, 0}, {0x1E, 'q', 'Q', 0, 0}, {0x27, 'm', 'M', 0, 0}, {0x28, 0xF9, '%', 0, 0},
    {0x2B, '*', 0xB5, 0, 0}, {0x2C, 'w', 'W', 0, 0}, {0x32, ',', '?', 0, 0}, {0x33, ';', '.', 0, 0},
    {0x34, ':', '/', 0, 0}, {0x35, '!', 0xA7, 0, 0}, {0x56, '<', '>', 0, 0}, {0}};
static const kov L_ES[] = {{0x29, 0xBA, 0xAA, '\\', 0}, {0x02, '1', '!', '|', 0}, {0x03, '2', '"', '@', 0},
    {0x04, '3', 0xB7, '#', 0}, {0x07, '6', '&', 0xAC, 0}, {0x08, '7', '/', 0, 0}, {0x09, '8', '(', 0, 0},
    {0x0A, '9', ')', 0, 0}, {0x0B, '0', '=', 0, 0}, {0x0C, '\'', '?', 0, 0}, {0x0D, 0xA1, 0xBF, 0, 0},
    {0x1A, '`', '^', '[', 0}, {0x1B, '+', '*', ']', 0}, {0x27, 0xF1, 0xD1, 0, 0}, {0x28, 0xB4, 0xA8, '{', 0},
    {0x2B, 0xE7, 0xC7, '}', 0}, {0x33, ',', ';', 0, 0}, {0x34, '.', ':', 0, 0}, {0x35, '-', '_', 0, 0},
    {0x56, '<', '>', 0, 0}, {0}};
static const struct { const char *code; const kov *ov; } layouts[] = {
    {"us", NULL}, {"uk", L_UK}, {"it", L_IT}, {"de", L_DE}, {"fr", L_FR}, {"es", L_ES}, {NULL, NULL}};
static u8 key_lo[NK], key_hi[NK], key_ag[NK], key_ags[NK];
static char cur_layout[4] = "us";
int byr4_set_layout(const char *code) {
    for (int i = 0; layouts[i].code; i++) {
        if (kstricmp(layouts[i].code, code)) continue;
        memcpy(key_lo, us_lo, NK);
        memcpy(key_hi, us_hi, NK);
        memset(key_ag, 0, NK);
        memset(key_ags, 0, NK);
        for (const kov *o = layouts[i].ov; o && o->sc; o++) {
            key_lo[o->sc] = o->lo;
            key_hi[o->sc] = o->hi;
            key_ag[o->sc] = o->ag;
            key_ags[o->sc] = o->ags;
        }
        snprintf(cur_layout, sizeof cur_layout, "%s", layouts[i].code);
        return 1;
    }
    return 0;
}
const char *byr4_layout(void) { return cur_layout; }
static const u8 flash_code[0x59] = {
    0, 27, 49, 50, 51, 52, 53, 54, 55, 56, 57, 48, 189, 187, 8, 9,
    81, 87, 69, 82, 84, 89, 85, 73, 79, 80, 219, 221, 13, 17, 65, 83,
    68, 70, 71, 72, 74, 75, 76, 186, 222, 192, 16, 220, 90, 88, 67, 86,
    66, 78, 77, 188, 190, 191, 16, 106, 18, 32, 20, 112, 113, 114, 115, 116,
    117, 118, 119, 120, 121, 144, 145, 103, 104, 105, 109, 100, 101, 102, 107, 97,
    98, 99, 96, 110, 0, 0, 0, 122, 123};

static int k_shift, k_ctrl, k_caps, k_alt, k_altgr;
static u8 kstate[256];
#define QN 128
static int cq[QN], cq_h, cq_t;
static struct { u8 code, down, ascii, mods; } eq[QN];
static int ev_mods, ev_active, eq_h, eq_t;
static int mx = 512, my = 384, mbtn, mwheel;
static int alt_tab;              /* Alt+Tab presses not read yet (system-wide) */

static void push_char(int c) { if (cq_t - cq_h < QN) cq[cq_t++ % QN] = c; }
static void push_ev(int code, int down, int ascii) {
    if (!code) return;
    kstate[code] = (u8)down;
    if (eq_t - eq_h < QN) {
        eq[eq_t % QN].code = (u8)code;
        eq[eq_t % QN].down = (u8)down;
        eq[eq_t % QN].ascii = (u8)ascii;
        eq[eq_t % QN].mods = (u8)(kstate[16] | (kstate[17] << 1) | (kstate[18] << 2));
        eq_t++;
    }
}

static void key_event(int lk, int down) {   /* lk: Linux key code; down 0/1/2(repeat) */
    int rel = !down;
    int fc = 0;
    switch (lk) {                            /* keys with an E0 prefix on a PC */
    case LK_UP: fc = 38; if (!rel) push_char(KEY_UP); break;
    case LK_DOWN: fc = 40; if (!rel) push_char(KEY_DOWN); break;
    case KEY_LEFT: fc = 37; break;
    case KEY_RIGHT: fc = 39; break;
    case KEY_HOME: fc = 36; break;
    case KEY_END: fc = 35; break;
    case KEY_PAGEUP: fc = 33; break;
    case KEY_PAGEDOWN: fc = 34; break;
    case KEY_INSERT: fc = 45; break;
    case KEY_DELETE: fc = 46; break;
    case KEY_RIGHTCTRL: fc = 17; k_ctrl = !rel; break;
    case KEY_RIGHTALT: fc = 18; k_altgr = !rel; break;
    case KEY_KPENTER: fc = 13; if (!rel) push_char('\n'); break;
    case KEY_KPSLASH: fc = 111; if (!rel) push_char('/'); push_ev(fc, !rel, '/'); return;
    }
    if (fc) { push_ev(fc, !rel, fc == 13 ? 13 : 0); return; }
    if (lk <= 0 || lk >= 0x59) return;
    int sc = lk;
    if (sc == 0x2A || sc == 0x36) k_shift = !rel;
    if (sc == 0x1D) k_ctrl = !rel;
    if (sc == 0x38) k_alt = !rel;
    if (sc == 0x3A && down == 1) k_caps = !k_caps;
    if (sc == 0x0F && down == 1 && k_alt) {   /* Alt+Tab: Task Manager, over any app */
        extern int swf_window, quit_requested;
        alt_tab++;
        if (swf_window) quit_requested = 1;    /* back to the desktop, which opens it */
        return;
    }
    fc = flash_code[sc];
    u8 c = 0;
    if (sc < 0x3A || sc == 0x56) {
        if (!key_lo[1]) byr4_set_layout("us");
        c = (u8)(k_shift ? key_hi[sc] : key_lo[sc]);
        if (k_altgr && key_ag[sc]) c = k_shift && key_ags[sc] ? key_ags[sc] : key_ag[sc];
        int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (letter) fc = c & ~0x20;          /* AZERTY / QWERTZ: the key's own letter */
        if (letter && k_caps) c ^= 0x20;
        if (letter && k_ctrl && !rel) { push_char(c & 0x1F); push_ev(fc, 1, c); return; }
    }
    if (c == '\n') c = 13;
    push_ev(fc, !rel, c);
    if (rel) return;
    if (sc == 0x58) push_char(KEY_F12);
    else if (c == 13) push_char('\n');
    else if (c) push_char(c);
}
int byr4_alt_tab(void) { plat_poll(); int n = alt_tab; alt_tab = 0; return n; }

#define MAXDEV 16
static struct { int fd; int abs; int ax0, ax1, ay0, ay1; char path[32]; } dev[MAXDEV];
static int ndev;
static u32 last_scan;

static int has_bit(const unsigned long *bits, int n) { return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1; }
static void scan_inputs(void) {
    DIR *d = opendir("/dev/input");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && ndev < MAXDEV) {
        if (strncmp(e->d_name, "event", 5)) continue;
        char path[32];
        snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
        int known = 0;
        for (int i = 0; i < ndev; i++) if (!strcmp(dev[i].path, path)) known = 1;
        if (known) continue;
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        unsigned long evb[2] = {0}, keyb[KEY_MAX / (8 * sizeof(long)) + 1] = {0}, absb[2] = {0};
        ioctl(fd, EVIOCGBIT(0, sizeof evb), evb);
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keyb), keyb);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absb), absb);
        int kbd = has_bit(evb, EV_KEY) && has_bit(keyb, KEY_A) && has_bit(keyb, KEY_ENTER);
        int rel = has_bit(evb, EV_REL);
        int abs = has_bit(evb, EV_ABS) && has_bit(absb, ABS_X) && has_bit(absb, ABS_Y) &&
                  (has_bit(keyb, BTN_LEFT) || has_bit(keyb, BTN_TOUCH));
        if (!kbd && !rel && !abs) { close(fd); continue; }
        ioctl(fd, EVIOCGRAB, 1);
        dev[ndev].fd = fd;
        dev[ndev].abs = abs && !rel;
        snprintf(dev[ndev].path, sizeof dev[ndev].path, "%s", path);
        if (abs) {
            struct input_absinfo ax, ay;
            ioctl(fd, EVIOCGABS(ABS_X), &ax);
            ioctl(fd, EVIOCGABS(ABS_Y), &ay);
            dev[ndev].ax0 = ax.minimum; dev[ndev].ax1 = ax.maximum;
            dev[ndev].ay0 = ay.minimum; dev[ndev].ay1 = ay.maximum;
        }
        ndev++;
    }
    closedir(d);
}

void plat_poll(void) {
    u32 now = plat_ms();
    if (now - last_scan > 2000) { last_scan = now; scan_inputs(); }   /* USB mice plugged in later */
    struct input_event ev[64];
    for (int i = 0; i < ndev; i++) {
        for (;;) {
            ssize_t n = read(dev[i].fd, ev, sizeof ev);
            if (n <= 0) {
                if (n < 0 && errno == ENODEV) {   /* unplugged */
                    close(dev[i].fd);
                    dev[i] = dev[--ndev];
                    i--;
                }
                break;
            }
            for (int k = 0; k < (int)(n / sizeof ev[0]); k++) {
                struct input_event *e = &ev[k];
                if (e->type == EV_KEY) {
                    if (e->code == BTN_LEFT || e->code == BTN_TOUCH) mbtn = e->value ? mbtn | 1 : mbtn & ~1;
                    else if (e->code == BTN_RIGHT) mbtn = e->value ? mbtn | 2 : mbtn & ~2;
                    else if (e->code == BTN_MIDDLE) mbtn = e->value ? mbtn | 4 : mbtn & ~4;
                    else if (e->code < 256) key_event(e->code, e->value);
                } else if (e->type == EV_REL) {
                    if (e->code == REL_X) mx += e->value;
                    else if (e->code == REL_Y) my += e->value;
                    else if (e->code == REL_WHEEL) mwheel -= e->value;
                } else if (e->type == EV_ABS) {
                    if (e->code == ABS_X && dev[i].ax1 > dev[i].ax0)
                        mx = (int)((long long)(e->value - dev[i].ax0) * bi.w / (dev[i].ax1 - dev[i].ax0 + 1));
                    else if (e->code == ABS_Y && dev[i].ay1 > dev[i].ay0)
                        my = (int)((long long)(e->value - dev[i].ay0) * bi.h / (dev[i].ay1 - dev[i].ay0 + 1));
                }
            }
        }
    }
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;
    if (mx >= bi.w) mx = bi.w - 1;
    if (my >= bi.h) my = bi.h - 1;
    byr4_script_tick();   /* test scripts (BYR_SCRIPT) */
}
/* test scripts feed the same queues */
void byr4_inject_key(int linux_code, int down) { key_event(linux_code, down); }
void byr4_inject_mouse(int x, int y, int b) { mx = x; my = y; mbtn = b; }
void byr4_inject_wheel(int n) { mwheel += n; }

int plat_key(void) {
    plat_poll();
    eq_h = eq_t;
    if (cq_h == cq_t) return -1;
    return cq[cq_h++ % QN];
}
int plat_kevent(int *code, int *down, int *ascii) {
    plat_poll();
    if (eq_h == eq_t) { ev_active = 0; return 0; }
    *code = eq[eq_h % QN].code;
    *down = eq[eq_h % QN].down;
    *ascii = eq[eq_h % QN].ascii;
    ev_mods = eq[eq_h % QN].mods;
    ev_active = 1;
    eq_h++;
    return 1;
}
int plat_kdown(int code) {
    if (code < 0 || code >= 256) return 0;
    if (ev_active && code >= 16 && code <= 18 && (ev_mods >> (code - 16) & 1)) return 1;
    return kstate[code];
}
void plat_mouse(int *x, int *y, int *b) { plat_poll(); *x = mx; *y = my; *b = mbtn; }
void plat_mouse_set(int x, int y) { mx = x; my = y; }
int plat_wheel(void) { plat_poll(); int w = mwheel; mwheel = 0; return w; }
void plat_flush_input(void) {
    plat_poll();
    cq_h = cq_t;
    eq_h = eq_t;
    ev_active = 0;
    memset(kstate, 0, sizeof kstate);
    alt_tab = 0;
}

/* ================================================================ platform */
void plat_init(void) {}
bootinfo_t *plat_bootinfo(void) { return &bi; }
u8 *plat_fb(void) { return fbmem; }
const u8 *plat_font(void) { return font; }
const u8 *plat_fs(void) { return fsdata; }
const u8 *plat_usbfs(void) { return NULL; }
void *plat_heap(u32 *size) { *size = 96u << 20; return malloc(*size); }
static void *heap2;
static u32 heap2_size;
void *plat_heap2(u32 *size) {
    if (!heap2) {
        struct sysinfo si;
        u64 ram = !sysinfo(&si) ? (u64)si.totalram * si.mem_unit : (512ull << 20);
        u64 want = ram / 2;
        if (want > (768ull << 20)) want = 768ull << 20;
        if (want < (48ull << 20)) want = 48ull << 20;
        heap2_size = (u32)want;
        heap2 = malloc(heap2_size);
        if (!heap2) { heap2_size = 32u << 20; heap2 = malloc(heap2_size); }
    }
    *size = heap2_size;
    return heap2;
}

const char *plat_print(const u8 *d, u32 n) {
    int fd = open("/dev/lp0", O_WRONLY);
    if (fd < 0) fd = open("/dev/usb/lp0", O_WRONLY);
    if (fd < 0) return "no printer found";
    for (u32 i = 0; i < n; i++) {
        if (d[i] == '\n' && (i == 0 || d[i - 1] != '\r') && write(fd, "\r", 1) != 1) { close(fd); return "the printer stopped"; }
        if (write(fd, d + i, 1) != 1) { close(fd); return i ? "the printer stopped" : "the printer does not answer"; }
    }
    if (write(fd, "\f", 1) != 1) { close(fd); return "the printer stopped"; }
    close(fd);
    return "ok";
}

static void power(int cmd) {
    sync();
    if (getpid() != 1) {   /* started by /init: ask it */
        FILE *f = fopen("/run/byrott/power", "w");
        if (f) { fputs(cmd == RB_POWER_OFF ? "off\n" : "reboot\n", f); fclose(f); }
    }
    byr4_unmount_data();
    byr4_text_console(1);
    reboot(cmd);
    exit(0);
}
void plat_reboot(void) { power(RB_AUTOBOOT); }
void plat_poweroff(void) { power(RB_POWER_OFF); }
void plat_halt(void) { for (;;) pause(); }

/* ================================================================ files */
static u8 *slurp(const char *path, u32 *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(n + 1);
    if (b && fread(b, 1, n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[n] = 0; *size = (u32)n; }
    return b;
}
u8 *byr4_slurp(const char *path, u32 *size) { return slurp(path, size); }

/* ---- documents (the files apps save) ---- */
static char docdir[64];
static int docs_disk;
static void docs_init(void) {
    if (docdir[0]) return;
    struct stat st;
    docs_disk = byr4_installed_disk();
    snprintf(docdir, sizeof docdir, "%s", docs_disk ? DATA "/docs" : "/tmp/docs");
    mkdir(docs_disk ? DATA : "/tmp", 0755);
    if (stat(docdir, &st)) mkdir(docdir, 0755);
}
/* names may hold '/' (folders); on the disk they are kept flat, escaped */
static void doc_path(const char *name, char *out, int max) {
    int n = snprintf(out, max, "%s/", docdir);
    for (const char *p = name; *p && n < max - 4; p++) {
        u8 c = (u8)*p;
        if (c == '/' || c == '%' || c < 32) n += snprintf(out + n, max - n, "%%%02X", c);
        else out[n++] = (char)c;
    }
    out[n] = 0;
}
static void doc_unescape(const char *f, char *out, int max) {
    int n = 0;
    for (const char *p = f; *p && n < max - 1; p++) {
        if (*p == '%' && p[1] && p[2]) { unsigned v; sscanf(p + 1, "%2x", &v); out[n++] = (char)v; p += 2; }
        else out[n++] = *p;
    }
    out[n] = 0;
}
#define MAXDOC 4096
static char *dnames[MAXDOC];
static u32 dsizes[MAXDOC];
static int ndocs = -1;
static void docs_scan(void) {
    docs_init();
    for (int i = 0; i < ndocs; i++) free(dnames[i]);
    ndocs = 0;
    DIR *d = opendir(docdir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && ndocs < MAXDOC) {
        if (e->d_name[0] == '.') continue;
        char p[600], nm[300];
        snprintf(p, sizeof p, "%s/%s", docdir, e->d_name);
        struct stat st;
        if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
        doc_unescape(e->d_name, nm, sizeof nm);
        dnames[ndocs] = strdup(nm);
        dsizes[ndocs] = (u32)st.st_size;
        ndocs++;
    }
    closedir(d);
}
int docs_on_disk(void) { docs_init(); return docs_disk; }
int docs_count(void) { docs_scan(); return ndocs; }
int docs_get(int idx, const char **name, u32 *size) {
    if (ndocs < 0 || idx == 0) docs_scan();
    if (idx < 0 || idx >= ndocs) return 0;
    *name = dnames[idx];
    *size = dsizes[idx];
    return 1;
}
u8 *docs_read(const char *name, u32 *size, void *(*alloc)(u32)) {
    docs_init();
    char p[600];
    doc_path(name, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) {   /* names are not case sensitive */
        docs_scan();
        for (int i = 0; i < ndocs && !f; i++)
            if (!kstricmp(dnames[i], name)) { doc_path(dnames[i], p, sizeof p); f = fopen(p, "rb"); }
        if (!f) return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = alloc((u32)n + 512);
    if (b && fread(b, 1, n, f) != (size_t)n) b = NULL;
    fclose(f);
    if (b) *size = (u32)n;
    return b;
}
int docs_write(const char *name, const u8 *data, u32 n) {
    docs_init();
    if (!name || !*name || strlen(name) > 200) return 0;
    char p[600], tmp[620];
    docs_scan();   /* keep the name's existing spelling */
    for (int i = 0; i < ndocs; i++) if (!kstricmp(dnames[i], name)) { name = dnames[i]; break; }
    doc_path(name, p, sizeof p);
    snprintf(tmp, sizeof tmp, "%s.new", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, n, f) == n;
    ok = !fflush(f) && ok;
    fsync(fileno(f));
    fclose(f);
    if (!ok || rename(tmp, p)) { unlink(tmp); return 0; }
    return 1;
}
int docs_remove(const char *name) {
    docs_scan();
    for (int i = 0; i < ndocs; i++)
        if (!kstricmp(dnames[i], name)) {
            char p[600];
            doc_path(dnames[i], p, sizeof p);
            return !unlink(p);
        }
    return 0;
}
u32 docs_free_kb(void) {
    docs_init();
    struct statvfs s;
    if (statvfs(docdir, &s)) return 0;
    return (u32)((u64)s.f_bavail * s.f_frsize / 1024);
}

/* ---- CD drives for kernel/cdfs.c (2048-byte sectors) ---- */
static int cdfd[4];
int atapi_scan(ata_disk *out, int max) {
    int n = 0;
    for (int i = 0; i < 4 && n < max; i++) {
        char p[16];
        snprintf(p, sizeof p, "/dev/sr%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        u8 pvd[2048];
        if (pread(fd, pvd, 2048, 16 * 2048) != 2048 || memcmp(pvd + 1, "CD001", 5)) { close(fd); continue; }
        if (!memcmp(pvd + 40, "BYROTT", 6)) { close(fd); continue; }   /* our own system CD */
        memset(&out[n], 0, sizeof out[n]);
        out[n].base = n;
        snprintf(out[n].model, sizeof out[n].model, "%s", p);
        cdfd[n++] = fd;
    }
    return n;
}
int atapi_read(ata_disk *d, u32 lba, u8 *buf, u32 count) {
    if (d->base < 0 || d->base > 3) return 0;
    return pread(cdfd[d->base], buf, count * 2048, (off_t)lba * 2048) == (ssize_t)(count * 2048);
}
int ata_scan(ata_disk *out, int max) { (void)out; (void)max; return 0; }
int ata_write(ata_disk *d, u32 lba, const u8 *buf, u32 count) { (void)d; (void)lba; (void)buf; (void)count; return 0; }
int ata_read(ata_disk *d, u32 lba, u8 *buf, u32 count) { (void)d; (void)lba; (void)buf; (void)count; return 0; }

/* ================================================================ network */
static int has_carrier(char *ifname) {
    DIR *d = opendir("/sys/class/net");
    if (!d) return -1;
    struct dirent *e;
    int any = 0, up = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo")) continue;
        char p[300], v[8] = "0";
        snprintf(p, sizeof p, "/sys/class/net/%s/carrier", e->d_name);
        FILE *f = fopen(p, "r");
        if (f) { if (!fgets(v, sizeof v, f)) v[0] = '0'; fclose(f); }
        any = 1;
        if (v[0] == '1' && !up) { up = 1; if (ifname) snprintf(ifname, 16, "%s", e->d_name); }
    }
    closedir(d);
    return !any ? -1 : up ? 1 : 0;
}
static int my_ip(char *out) {   /* the address DHCP gave (written by /init) */
    FILE *f = fopen("/run/byrott/ip", "r");
    if (!f) return 0;
    int ok = fgets(out, 32, f) != NULL;
    fclose(f);
    if (ok) out[strcspn(out, "\r\n ")] = 0;
    return ok && out[0];
}
int net_init(void) {
    if (byr4_safe_mode()) return -1;
    char ifn[16], ip[32];
    int c = has_carrier(ifn);
    if (c < 0) return -1;
    if (!c) return -2;
    struct stat st;
    for (int i = 0; i < 40 && !my_ip(ip) && !stat("/run/byrott/dhcp.busy", &st); i++) plat_sleep(100);   /* DHCP still busy */
    return my_ip(ip) ? 1 : -3;
}
const char *net_status(char *b) {
    char ifn[16] = "", ip[32];
    int c = has_carrier(ifn);
    if (c < 0) return "no network card";
    if (!c) return "network cable unplugged";
    if (!my_ip(ip)) return "no address from the network (DHCP)";
    sprintf(b, "%s up, address %s", ifn, ip);
    return b;
}

/* DNS: static programs cannot use the system resolver, so ask the server */
static int dns_server(struct in_addr *a) {
    FILE *f = fopen("/etc/resolv.conf", "r");
    char line[128];
    int ok = 0;
    while (f && fgets(line, sizeof line, f))
        if (!strncmp(line, "nameserver", 10)) {
            char *p = line + 10;
            while (*p == ' ' || *p == '\t') p++;
            p[strcspn(p, " \t\r\n")] = 0;
            if (inet_aton(p, a)) { ok = 1; break; }
        }
    if (f) fclose(f);
    if (!ok) ok = inet_aton("10.0.2.3", a);   /* QEMU / VirtualBox NAT */
    return ok;
}
static int resolve(const char *host, struct in_addr *out) {
    if (inet_aton(host, out)) return 1;
    struct in_addr ns;
    if (!dns_server(&ns)) return 0;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return 0;
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(53);
    sa.sin_addr = ns;
    u8 q[300];
    int n = 0;
    u16 id = (u16)(plat_ms() * 2654435761u >> 16);
    q[n++] = id >> 8; q[n++] = id & 255;
    q[n++] = 1; q[n++] = 0;            /* recursion desired */
    q[n++] = 0; q[n++] = 1;            /* 1 question */
    memset(q + n, 0, 6); n += 6;
    for (const char *p = host; *p && n < 280;) {
        const char *e = strchr(p, '.');
        int l = e ? (int)(e - p) : (int)strlen(p);
        if (l <= 0 || l > 63) break;
        q[n++] = (u8)l;
        memcpy(q + n, p, l); n += l;
        p += l + (e ? 1 : 0);
        if (!e) break;
    }
    q[n++] = 0;
    q[n++] = 0; q[n++] = 1; q[n++] = 0; q[n++] = 1;   /* A, IN */
    int found = 0;
    for (int tries = 0; tries < 3 && !found; tries++) {
        sendto(s, q, n, 0, (struct sockaddr *)&sa, sizeof sa);
        struct pollfd pf = {s, POLLIN, 0};
        if (poll(&pf, 1, 2000) <= 0) continue;
        u8 r[1500];
        int rl = recv(s, r, sizeof r, 0);
        if (rl < 12 || r[0] != q[0] || r[1] != q[1]) continue;
        int an = (r[6] << 8) | r[7];
        int p = 12;
        while (p < rl && r[p]) { if ((r[p] & 0xC0) == 0xC0) { p++; break; } p += r[p] + 1; }
        p += 5;
        for (int i = 0; i < an && p + 12 <= rl; i++) {
            if ((r[p] & 0xC0) == 0xC0) p += 2;
            else { while (p < rl && r[p]) p += r[p] + 1; p++; }
            int type = (r[p] << 8) | r[p + 1], len = (r[p + 8] << 8) | r[p + 9];
            p += 10;
            if (type == 1 && len == 4 && p + 4 <= rl) { memcpy(&out->s_addr, r + p, 4); found = 1; break; }
            p += len;
        }
    }
    close(s);
    return found;
}

int net_ping(const char *host, u32 *ms, char *err) {
    int r = net_init();
    if (r < 0) { kstrcpy(err, r == -1 ? "no network card" : r == -2 ? "cable unplugged" : "no DHCP answer", 40); return 0; }
    struct in_addr a;
    if (!resolve(host, &a)) { kstrcpy(err, "host not found", 40); return 0; }
    int s = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (s < 0) { kstrcpy(err, "cannot ping", 40); return 0; }
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_addr = a;
    u8 pk[40] = {8, 0};
    pk[4] = 0x42; pk[7] = 1;
    for (int i = 8; i < 40; i++) pk[i] = (u8)('a' + i % 26);
    u32 sum = 0;
    for (int i = 0; i < 40; i += 2) sum += (pk[i] << 8) | pk[i + 1];
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    sum = ~sum & 0xFFFF;
    pk[2] = (u8)(sum >> 8); pk[3] = (u8)sum;
    u32 t = plat_ms();
    sendto(s, pk, 40, 0, (struct sockaddr *)&sa, sizeof sa);
    int got = 0;
    while (!got && plat_ms() - t < 3000) {
        struct pollfd pf = {s, POLLIN, 0};
        if (poll(&pf, 1, 200) <= 0) continue;
        u8 r[200];
        int n = recv(s, r, sizeof r, 0);
        if (n >= 28 && r[20] == 0 && r[24] == 0x42) got = 1;
    }
    close(s);
    if (!got) { kstrcpy(err, "no reply", 40); return 0; }
    *ms = plat_ms() - t;
    return 1;
}

static SSL_CTX *ssl_ctx;
static int split_url(const char *url, int *https, char *host, u16 *port, const char **path) {
    *https = 0;
    if (!kstrnicmp(url, "https://", 8)) { url += 8; *https = 1; }
    else if (!kstrnicmp(url, "http://", 7)) url += 7;
    int n = 0;
    while (*url && *url != '/' && *url != ':' && *url != '?' && n < 127) host[n++] = *url++;
    host[n] = 0;
    *port = *https ? 443 : 80;
    if (*url == ':') {
        u32 p = 0;
        url++;
        while (*url >= '0' && *url <= '9') p = p * 10 + (u32)(*url++ - '0');
        *port = (u16)p;
    }
    *path = *url ? url : "/";
    return n > 0;
}

static int http_once(const char *url, u8 *buf, u32 cap, u32 *outlen, char *err) {
    char host[128];
    u16 port;
    const char *path;
    int https;
    if (!split_url(url, &https, host, &port, &path)) { kstrcpy(err, "bad address", 48); return 0; }
    struct in_addr a;
    if (!resolve(host, &a)) { kstrcpy(err, "host not found", 48); return 0; }
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { kstrcpy(err, "no network", 48); return 0; }
    struct timeval tv = {15, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr = a;
    if (connect(s, (struct sockaddr *)&sa, sizeof sa)) {
        close(s);
        kstrcpy(err, errno == ECONNREFUSED ? "connection refused" : "no answer from server", 48);
        return 0;
    }
    SSL *ssl = NULL;
    if (https) {
        if (!ssl_ctx) {
            OPENSSL_init_ssl(0, NULL);
            ssl_ctx = SSL_CTX_new(TLS_client_method());
            if (ssl_ctx) {
                SSL_CTX_set_min_proto_version(ssl_ctx, TLS1_2_VERSION);
                if (SSL_CTX_load_verify_locations(ssl_ctx, ROOT "/certs.pem", NULL) == 1)
                    SSL_CTX_set_verify(ssl_ctx, SSL_VERIFY_PEER, NULL);
            }
        }
        if (ssl_ctx) ssl = SSL_new(ssl_ctx);
        if (!ssl) { close(s); kstrcpy(err, "HTTPS is not available", 48); return 0; }
        SSL_set_fd(ssl, s);
        SSL_set_tlsext_host_name(ssl, host);
        SSL_set1_host(ssl, host);
        if (SSL_connect(ssl) != 1) {
            long v = SSL_get_verify_result(ssl);
            SSL_free(ssl);
            close(s);
            kstrcpy(err, v != X509_V_OK ? "the site's certificate is not valid" : "secure connection failed", 48);
            return 0;
        }
    }
    char req[1200];
    int rl = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Mozilla/5.0 (ByroTT 4.0) Internet/4.0\r\n"
                      "Accept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n", path, host);
    int ok = https ? SSL_write(ssl, req, rl) == rl : send(s, req, rl, 0) == rl;
    u32 len = 0;
    while (ok && len < cap) {
        int n = https ? SSL_read(ssl, buf + len, (int)(cap - len)) : (int)recv(s, buf + len, cap - len, 0);
        if (n <= 0) break;
        len += (u32)n;
        int k = plat_key();
        if (k == 27) { kstrcpy(err, "cancelled", 48); ok = 0; }
    }
    if (ssl) { SSL_shutdown(ssl); SSL_free(ssl); }
    close(s);
    if (!ok) { if (!err[0]) kstrcpy(err, "the server did not answer", 48); return 0; }
    *outlen = len;
    return 1;
}

/* chunked bodies (some servers send them even to HTTP/1.0 clients) */
static u32 unchunk(u8 *b, u32 n) {
    u32 r = 0, w = 0;
    while (r < n) {
        u32 sz = 0;
        int digits = 0;
        while (r < n) {
            u8 c = b[r];
            int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0) break;
            sz = sz * 16 + (u32)v; r++; digits++;
        }
        while (r < n && b[r] != '\n') r++;
        r++;
        if (!digits || !sz) break;
        if (r + sz > n) sz = n - r;
        memmove(b + w, b + r, sz);
        w += sz; r += sz + 2;
    }
    return w;
}

int net_get(const char *url, u8 **data, u32 *len, int *status, char *err) {
    u32 cap;
    u8 *buf = plat_heap2(&cap);
    return net_get_buf(url, buf, cap, data, len, status, err);
}
int net_get_buf(const char *url, u8 *buf, u32 cap, u8 **data, u32 *len, int *status, char *err) {
    int r = net_init();
    if (r < 0) { kstrcpy(err, r == -1 ? (byr4_safe_mode() ? "no network in Safe Mode" : "no network card") : r == -2 ? "network cable unplugged" : "no DHCP answer from the network", 48); return 0; }
    if (!buf || cap < (64u << 10)) { kstrcpy(err, "not enough memory", 48); return 0; }
    static char cur[1024];
    kstrcpy(cur, url, sizeof cur);
    for (int redirect = 0; redirect < 6; redirect++) {
        u32 n = 0;
        err[0] = 0;
        if (!http_once(cur, buf, cap - 1, &n, err)) return 0;
        buf[n] = 0;
        if (n < 12 || kstrnicmp((char *)buf, "HTTP/", 5)) { kstrcpy(err, "not an HTTP answer", 48); return 0; }
        int code = 0;
        const char *s = (const char *)buf;
        while (*s && *s != ' ') s++;
        while (*s == ' ') s++;
        while (*s >= '0' && *s <= '9') code = code * 10 + (*s++ - '0');
        *status = code;
        u32 hend = 0;
        const char *loc = NULL;
        int chunked = 0;
        for (u32 i = 0; i + 3 < n; i++)
            if (buf[i] == '\r' && buf[i + 1] == '\n') {
                const char *h = (char *)buf + i + 2;
                if (!kstrnicmp(h, "Location:", 9)) loc = h + 9;
                if (!kstrnicmp(h, "Transfer-Encoding:", 18) && strstr(h, "chunked") && strstr(h, "chunked") < strstr(h, "\r\n")) chunked = 1;
                if (buf[i + 2] == '\r' && buf[i + 3] == '\n') { hend = i + 4; break; }
            }
        if (!hend) { kstrcpy(err, "bad HTTP answer", 48); return 0; }
        if (code >= 300 && code < 400 && loc) {
            while (*loc == ' ') loc++;
            char nu[1024];
            int k = 0;
            while (loc[k] && loc[k] != '\r' && k < 1000) { nu[k] = loc[k]; k++; }
            nu[k] = 0;
            if (nu[0] == '/' && nu[1] != '/') {
                char host[128];
                u16 port;
                const char *path;
                int https;
                split_url(cur, &https, host, &port, &path);
                snprintf(cur, sizeof cur, "%s://%s%s", https ? "https" : "http", host, nu);
            } else if (nu[0] == '/' && nu[1] == '/') snprintf(cur, sizeof cur, "https:%s", nu);
            else kstrcpy(cur, nu, sizeof cur);
            continue;
        }
        *data = buf + hend;
        *len = n - hend;
        if (chunked) *len = unchunk(*data, *len);
        return 1;
    }
    kstrcpy(err, "too many redirects", 48);
    return 0;
}

/* ================================================================ start */
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    signal(SIGPIPE, SIG_IGN);
    const char *root = getenv("BYR_ROOT");
    if (!root) root = ROOT;
    char p[256];
    snprintf(p, sizeof p, "%s/font.bin", root);
    FILE *f = fopen(p, "rb");
    if (!f || fread(font, 1, 4096, f) != 4096) fprintf(stderr, "byrott: %s missing\n", p);
    if (f) fclose(f);
    snprintf(p, sizeof p, "%s/flashfs.bin", root);
    u32 n = 0;
    fsdata = slurp(p, &n);
    if (!fsdata) { fprintf(stderr, "byrott: %s missing\n", p); return 1; }
    /* extra.bin (another FlashFS, e.g. private wallpapers added to a local
     * build): its files join the system files */
    snprintf(p, sizeof p, "%s/extra.bin", root);
    u32 en = 0;
    u8 *ex = slurp(p, &en);
    if (ex && en > 8 && !memcmp(ex, "FLFS", 4) && !memcmp(fsdata, "FLFS", 4)) {
        u32 c1, c2;
        memcpy(&c1, fsdata + 4, 4);
        memcpy(&c2, ex + 4, 4);
        u32 h1 = 8 + c1 * 64, h2 = 8 + c2 * 64, hd = 8 + (c1 + c2) * 64;
        u32 total = hd + (n - h1) + (en - h2);
        u8 *m = malloc(total);
        if (m) {
            memcpy(m, "FLFS", 4);
            u32 c = c1 + c2;
            memcpy(m + 4, &c, 4);
            for (u32 i = 0; i < c1 + c2; i++) {
                const u8 *e = i < c1 ? fsdata + 8 + i * 64 : ex + 8 + (i - c1) * 64;
                u32 off, sz;
                memcpy(&off, e + 56, 4);
                memcpy(&sz, e + 60, 4);
                u32 noff = i < c1 ? off - h1 + hd : off - h2 + hd + (n - h1);
                memcpy(m + 8 + i * 64, e, 56);
                memcpy(m + 8 + i * 64 + 56, &noff, 4);
                memcpy(m + 8 + i * 64 + 60, &sz, 4);
            }
            memcpy(m + hd, fsdata + h1, n - h1);
            memcpy(m + hd + (n - h1), ex + h2, en - h2);
            free(fsdata);
            fsdata = m;
            n = total;
        }
    }
    free(ex);
    bi.fs_bytes = n;
    byr4_start(root);       /* mode, installed disk, test script */
    screen_open();
    scan_inputs();
    last_scan = plat_ms();
    kmain();
    return 0;
}
