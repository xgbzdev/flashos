/* ByroTT 4.0 CLI Mode (F8 > ByroTT (CLI Mode)): a text screen to repair
 * the system, run SWF files and .byr apps, and write small programs that
 * draw on the screen and can be exported as SWF files.
 * Copyright (c) 2026 FlashOS. All rights reserved.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <sys/wait.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/klog.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "kernel.h"
#include "audio.h"
#include "swf.h"
#include "byr4.h"

#define WHITE 0xFFFFFFFFu
#define GREY 0xFFAAAAAAu
#define GREEN 0xFF5ADC5Au
#define ORANGE 0xFFFF8C1Au
#define RED 0xFFFF4040u
#define BLACK 0xFF000000u

static u32 le32_of(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }

/* ================================================================ text screen */
static int cols, rows, cr, cc;
static char *grid;
static u32 *gcol;
static u32 color = WHITE;
static int verbose;

static void redraw(void) {
    video_fill(0, 0, scr_w, scr_h, BLACK);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            char ch = grid[r * cols + c];
            if (ch && ch != ' ') {
                char s[2] = {ch, 0};
                byr4_draw_text(c * 8, r * 16, s, gcol[r * cols + c], 1);
            }
        }
    video_present(0, 0, scr_w, scr_h);
}
static void scroll(void) {
    memmove(grid, grid + cols, (size_t)(rows - 1) * cols);
    memmove(gcol, gcol + cols, (size_t)(rows - 1) * cols * 4);
    memset(grid + (rows - 1) * cols, 0, cols);
    cr = rows - 1;
}
static void putch(char ch) {
    if (ch == '\n') { cc = 0; if (++cr >= rows) scroll(); return; }
    if (cc >= cols) { cc = 0; if (++cr >= rows) scroll(); }
    grid[cr * cols + cc] = ch;
    gcol[cr * cols + cc] = color;
    cc++;
}
static void out(const char *s) { while (*s) putch(*s++); }
static void outc(const char *s, u32 col) { u32 o = color; color = col; out(s); color = o; }
static void outf(const char *fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    out(b);
}
static void status(const char *tag, u32 tc, const char *msg) {
    out("[");
    outc(tag, tc);
    out("] ");
    out(msg);
    out("\n");
}

/* one line typed by the user (Up = the last line again) */
static char last_line[512];
static void read_line(const char *prompt, char *buf, int max) {
    out(prompt);
    int n = 0, r0 = cr, c0 = cc;
    buf[0] = 0;
    plat_flush_input();
    for (;;) {
        /* the line, with a cursor */
        int save_r = cr, save_c = cc;
        cr = r0; cc = c0;
        for (int i = 0; i <= n; i++) putch(i < n ? buf[i] : ' ');
        putch(' ');
        cr = save_r; cc = save_c;
        redraw();
        int x = (c0 + n) % cols, y = r0 + (c0 + n) / cols;
        if (y < rows && (plat_ms() / 500) % 2 == 0) { video_fill(x * 8, y * 16 + 13, 8, 2, WHITE); video_present(x * 8, y * 16 + 13, 8, 2); }
        int k;
        u32 t = plat_ms();
        while ((k = plat_key()) < 0 && plat_ms() - t < 250) plat_sleep(10);
        if (k < 0) continue;
        if (k == '\n') break;
        if (k == '\b') { if (n) buf[--n] = 0; continue; }
        if (k == KEY_UP) { kstrcpy(buf, last_line, max); n = (int)strlen(buf); continue; }
        if (k == 27) { n = 0; buf[0] = 0; continue; }
        if (k >= 32 && k < 127 && n < max - 1) { buf[n++] = (char)k; buf[n] = 0; }
        if (r0 + (c0 + n) / cols >= rows - 1) { scroll(); r0--; }
    }
    cr = r0; cc = c0;
    out(buf);
    out("\n");
    if (buf[0]) kstrcpy(last_line, buf, sizeof last_line);
}
static int ask_yes(const char *q) {
    char b[8];
    read_line(q, b, sizeof b);
    return b[0] == 'y' || b[0] == 'Y';
}

/* ================================================================ boot report */
static void boot_report(void) {
    outc("Byrott " BYR4_VERSION " Cli Interface\n\n", WHITE);
    /* the kernel's own messages (verbose boot), the last ones that fit */
    static char klog[1 << 16];
    int n = klogctl(3, klog, sizeof klog - 1);
    if (n < 0) n = 0;
    klog[n] = 0;
    char *lines[512];
    int nl = 0;
    for (char *p = klog; *p && nl < 512;) {
        char *e = strchr(p, '\n');
        if (e) *e = 0;
        if (*p == '<') { char *q = strchr(p, '>'); if (q) p = q + 1; }   /* <6> priority */
        if (*p) lines[nl++] = p;
        if (!e) break;
        p = e + 1;
    }
    int room = rows - 34;
    if (room < 4) room = 4;
    for (int i = nl > room ? nl - room : 0; i < nl; i++) {
        char l[200];
        snprintf(l, sizeof l, "%.*s", cols - 1, lines[i]);
        outc(l, GREY);
        out("\n");
    }
    /* ByroTT's own steps */
    char b[160];
    if (byr4_installed_disk()) status(" OK ", GREEN, "Mounted /data (ByroTT disk)");
    else status("SKIP", ORANGE, "ByroTT is not installed (running from the CD)");
    snprintf(b, sizeof b, "Started display %dx%d", scr_w, scr_h);
    status(" OK ", GREEN, b);
    if (audio_init()) status(" OK ", GREEN, "Started sound");
    else status("FAIL", RED, "No sound card found");
    char nb[96];
    const char *ns = net_status(nb);
    int net_ok = !strncmp(ns, "eth", 3) || strstr(ns, " up, ") != NULL;
    snprintf(b, sizeof b, "Network: %s", ns);
    status(net_ok ? " OK " : "FAIL", net_ok ? GREEN : RED, b);
    kfile f;
    status(fs_find("tileset.png", &f) ? " OK " : "FAIL", fs_find("tileset.png", &f) ? GREEN : RED, "Loaded tileset and FlashOS player (SWF / .byr)");
    status("SKIP", ORANGE, "logon.byr, launcher.byr (CLI mode)");
    status(" OK ", GREEN, "Ready");
}

static const char *HELP[] = {
    "System:",
    "  play FILE.swf   run APP.byr    make APP.byr     apps",
    "  disks           check          log              net",
    "  reset ui        verbose on|off help             restart   shutdown",
    "  keyboard us|uk|it|de|fr|es      wifi (list)     wifi NAME PASSWORD",
    "Programming (shows on screen, saved into your program):",
    "  color C              fill the screen with a colour",
    "  text X Y \"MSG\" C     show text",
    "  rect X Y W H C       draw a rectangle",
    "  circle X Y R C       draw a circle",
    "  beep NOTE            play a note (C4..B6, or a frequency)",
    "  wait N               wait N seconds",
    "  key                  wait for a key",
    "  clear                clear the screen",
    "  show                 run your program now",
    "  list                 show your program",
    "  export FILE.swf      save your program as an SWF",
    "  new                  start a new program",
    0};
static void help(void) {
    for (int i = 0; HELP[i]; i++) { out(HELP[i]); out("\n"); }
}

/* ================================================================ programs */
static char prog[32768];   /* the program: one command per line */
static int prog_lines(void) { int n = 0; for (char *p = prog; *p; p++) n += *p == '\n'; return n; }

static int parse_color(const char *s, u32 *c) {
    static const struct { const char *n; u32 v; } names[] = {
        {"black", 0x000000}, {"white", 0xFFFFFF}, {"red", 0xE02020}, {"green", 0x20B040}, {"blue", 0x0046C8},
        {"yellow", 0xFFE600}, {"orange", 0xFF8C1A}, {"purple", 0x8030C0}, {"pink", 0xFF80C0}, {"cyan", 0x00E0E8},
        {"magenta", 0xE020E0}, {"gray", 0x808080}, {"grey", 0x808080}, {"brown", 0x8B5A2B}, {"sand", 0xD8BC8C}, {0, 0}};
    if (!s || !*s) return 0;
    for (int i = 0; names[i].n; i++) if (!kstricmp(s, names[i].n)) { *c = names[i].v; return 1; }
    const char *h = s[0] == '#' ? s + 1 : (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? s + 2 : NULL;
    if (h && strlen(h) == 6) { *c = (u32)strtoul(h, NULL, 16); return 1; }
    return 0;
}
static int note_freq(const char *s) {
    if (isdigit((u8)s[0])) return atoi(s);
    static const int semi[7] = {9, 11, 0, 2, 4, 5, 7};   /* A B C D E F G */
    char l = (char)toupper((u8)s[0]);
    if (l < 'A' || l > 'G') return 0;
    int k = semi[l - 'A'];
    const char *p = s + 1;
    if (*p == '#') { k++; p++; } else if (*p == 'b') { k--; p++; }
    int oct = *p ? atoi(p) : 4;
    double f = 440.0;
    int d = (oct - 4) * 12 + k - 9;
    while (d > 0) { f *= 1.0594630943592953; d--; }
    while (d < 0) { f /= 1.0594630943592953; d++; }
    return (int)(f + 0.5);
}

/* split a command line: words, and one "quoted text" */
static int split(char *s, char **w, int max) {
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        if (*s == '"') {
            w[n++] = ++s;
            while (*s && *s != '"') s++;
        } else {
            w[n++] = s;
            while (*s && *s != ' ' && *s != '\t') s++;
        }
        if (*s) *s++ = 0;
    }
    return n;
}

static u32 *canvas;
static void canvas_px(int x, int y, u32 c) { if (x >= 0 && y >= 0 && x < scr_w && y < scr_h) canvas[y * scr_w + x] = c; }
static void canvas_show(int hint) {
    memcpy(video_bb(), canvas, (size_t)scr_w * scr_h * 4);
    if (hint) byr4_draw_text(8, scr_h - 20, "press a key to go back to the CLI", 0xFF808080u, 1);
    video_present(0, 0, scr_w, scr_h);
}
static void canvas_text(int x, int y, const char *s, u32 c) {
    const u8 *font = plat_font();
    for (; *s; s++, x += 16) {
        const u8 *g = font + (u8)*s * 16;
        for (int r = 0; r < 16; r++)
            for (int b = 0; b < 8; b++)
                if (g[r] & (0x80 >> b)) { canvas_px(x + b * 2, y + r * 2, c); canvas_px(x + b * 2 + 1, y + r * 2, c); canvas_px(x + b * 2, y + r * 2 + 1, c); canvas_px(x + b * 2 + 1, y + r * 2 + 1, c); }
    }
}
static void beep(int freq, int ms) {
    if (freq <= 0 || !audio_init()) return;
    static s16 pcm[48000 * 2];
    int rate = audio_rate(), frames = rate * ms / 1000;
    if (frames > 48000) frames = 48000;
    int per = rate / freq;
    if (per < 2) per = 2;
    for (int i = 0; i < frames; i++) {
        int env = i < frames - 400 ? 6000 : 6000 * (frames - i) / 400;
        s16 v = (s16)(((i % per) < per / 2) ? env : -env);
        pcm[i * 2] = pcm[i * 2 + 1] = v;
    }
    audio_play(pcm, (u32)frames, rate, 0, 256, 7, 7);
    u32 t = plat_ms();
    while (plat_ms() - t < (u32)ms + 50) { audio_pump(); plat_sleep(5); }
}
static int wait_key(void) {
    plat_flush_input();
    for (;;) {
        int code, down, ascii;
        while (plat_kevent(&code, &down, &ascii)) if (down) return code;
        audio_pump();
        plat_sleep(10);
    }
}

/* one drawing command; returns 0 if it is not one, -1 if it is wrong */
static int draw_cmd(char *line, int live) {
    char copy[512];
    kstrcpy(copy, line, sizeof copy);
    char *w[8];
    int n = split(copy, w, 8);
    if (!n) return 0;
    u32 c = 0xFFFFFF;
    const char *k = w[0];
    if (!kstricmp(k, "color")) {
        if (n < 2 || !parse_color(w[1], &c)) return -1;
        for (int i = 0; i < scr_w * scr_h; i++) canvas[i] = 0xFF000000u | c;
    } else if (!kstricmp(k, "clear")) {
        for (int i = 0; i < scr_w * scr_h; i++) canvas[i] = BLACK;
    } else if (!kstricmp(k, "text")) {
        if (n < 4 || (n > 4 && !parse_color(w[4], &c))) return -1;
        canvas_text(atoi(w[1]), atoi(w[2]), w[3], 0xFF000000u | c);
    } else if (!kstricmp(k, "rect")) {
        if (n < 5 || (n > 5 && !parse_color(w[5], &c))) return -1;
        int x = atoi(w[1]), y = atoi(w[2]), ww = atoi(w[3]), hh = atoi(w[4]);
        for (int j = y; j < y + hh; j++) for (int i = x; i < x + ww; i++) canvas_px(i, j, 0xFF000000u | c);
    } else if (!kstricmp(k, "circle")) {
        if (n < 4 || (n > 4 && !parse_color(w[4], &c))) return -1;
        int x = atoi(w[1]), y = atoi(w[2]), r = atoi(w[3]);
        for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r) canvas_px(x + i, y + j, 0xFF000000u | c);
    } else if (!kstricmp(k, "beep")) {
        if (n < 2 || note_freq(w[1]) <= 0) return -1;
        if (live) beep(note_freq(w[1]), 300);
        return 2;
    } else if (!kstricmp(k, "wait")) {
        if (n < 2) return -1;
        if (live == 2) { u32 t = plat_ms(); while (plat_ms() - t < (u32)(atof(w[1]) * 1000)) { audio_pump(); plat_sleep(10); } }
        return 2;
    } else if (!kstricmp(k, "key")) {
        if (live == 2) wait_key();
        return 2;
    } else return 0;
    return 1;
}
static void run_program(void) {
    for (int i = 0; i < scr_w * scr_h; i++) canvas[i] = BLACK;
    char line[512];
    for (char *p = prog; *p;) {
        char *e = strchr(p, '\n');
        int l = e ? (int)(e - p) : (int)strlen(p);
        snprintf(line, sizeof line, "%.*s", l, p);
        if (draw_cmd(line, 2) == 1) canvas_show(0);
        p += l + (e ? 1 : 0);
    }
    canvas_show(1);
    wait_key();
}

/* ---- export: the program player (cliprog.swf) + the program in it ---- */
static int build_swf(const char *text, u8 **out, u32 *outn) {
    kfile t;
    if (!fs_find("cliprog.swf", &t) || t.size < 16) return 0;
    const u8 *body;
    u32 blen = le32_of(t.data + 4) - 8;
    static u8 *raw;
    if (t.data[0] == 'C') {
        raw = malloc(blen + 16);
        u32 got = 0;
        if (!raw || !inflate_raw(t.data + 10, t.size - 10, raw, blen, &got) || got != blen) return 0;
        body = raw;
    } else body = t.data + 8;
    int nbits = body[0] >> 3, rlen = (5 + 4 * nbits + 7) / 8;
    u32 hdr = (u32)rlen + 4;                          /* RECT, frame rate, frame count */
    u32 first = hdr;                                  /* after the first tag (FileAttributes) */
    u16 th = (u16)(body[first] | (body[first + 1] << 8));
    u32 tl = th & 0x3F;
    first += 2;
    if (tl == 0x3F) { tl = le32_of(body + first); first += 4; }
    first += tl;
    u32 tn = (u32)strlen(text);
    u32 alen = 1 + 2 + 1 + 5 + 1 + tn + 1 + 1 + 1;   /* push "prog" "<text>"; setVariable; end */
    u32 total = 8 + blen + 6 + alen;
    u8 *o = malloc(total);
    if (!o) return 0;
    memcpy(o, "FWS", 3);
    o[3] = t.data[3];
    u32 p = 8;
    memcpy(o + p, body, first); p += first;
    o[p++] = (u8)((12 << 6) | 0x3F); o[p++] = (u8)(((12 << 6) | 0x3F) >> 8);   /* DoAction, long form */
    o[p++] = (u8)alen; o[p++] = (u8)(alen >> 8); o[p++] = (u8)(alen >> 16); o[p++] = (u8)(alen >> 24);
    u32 plen = 1 + 5 + 1 + tn + 1;
    o[p++] = 0x96; o[p++] = (u8)plen; o[p++] = (u8)(plen >> 8);
    o[p++] = 0; memcpy(o + p, "prog", 5); p += 5;
    o[p++] = 0; memcpy(o + p, text, tn + 1); p += tn + 1;
    o[p++] = 0x1D;                                    /* SetVariable */
    o[p++] = 0x00;                                    /* end */
    memcpy(o + p, body + first, blen - first); p += blen - first;
    o[4] = (u8)p; o[5] = (u8)(p >> 8); o[6] = (u8)(p >> 16); o[7] = (u8)(p >> 24);
    *out = o;
    *outn = p;
    return 1;
}
/* FILE.swf: the SWF; FILE.byr: a package with the SWF, its program and a manifest */
int cli_export_swf(const char *text, const char *name) {
    u8 *swf;
    u32 n;
    if (!name || !*name || !build_swf(text, &swf, &n)) return 0;
    u32 l = (u32)strlen(name);
    int ok;
    if (l > 4 && !kstricmp(name + l - 4, ".byr")) {
        char man[160];
        int ml = snprintf(man, sizeof man, "name=%.*s\nmain=app.swf\nmade=ByroTT CLI\n", (int)(l - 4), name);
        struct { const char *n; const u8 *d; u32 s; } e[3] = {
            {"manifest.txt", (const u8 *)man, (u32)ml}, {"app.swf", swf, n}, {"prog.txt", (const u8 *)text, (u32)strlen(text)}};
        u32 tot = 8;
        for (int i = 0; i < 3; i++) tot += 2 + (u32)strlen(e[i].n) + 4 + e[i].s;
        u8 *b = malloc(tot), *q = b;
        if (!b) { free(swf); return 0; }
        memcpy(q, "BYR1", 4); q[4] = 3; q[5] = q[6] = q[7] = 0; q += 8;
        for (int i = 0; i < 3; i++) {
            u16 nl = (u16)strlen(e[i].n);
            *q++ = (u8)nl; *q++ = (u8)(nl >> 8);
            memcpy(q, e[i].n, nl); q += nl;
            q[0] = (u8)e[i].s; q[1] = (u8)(e[i].s >> 8); q[2] = (u8)(e[i].s >> 16); q[3] = (u8)(e[i].s >> 24); q += 4;
            memcpy(q, e[i].d, e[i].s); q += e[i].s;
        }
        ok = docs_write(name, b, tot);
        free(b);
    } else ok = docs_write(name, swf, n);
    free(swf);
    return ok;
}

/* ================================================================ SWF / apps */
extern int swf_locked, swf_window;
static void play_file(const char *name) {
    u32 size;
    const u8 *d = byr4_find_app(name, &size);
    if (!d) {
        char alt[96];
        snprintf(alt, sizeof alt, "%s.swf", name);
        d = byr4_find_app(alt, &size);
        if (!d) { snprintf(alt, sizeof alt, "%s.byr", name); d = byr4_find_app(alt, &size); }
        if (!d) { outf("  %s: not found (type apps)\n", name); return; }
    }
    if (verbose) {
        float fps = (d[17] | (d[18] << 8)) / 256.0f;
        outf("  [swf] opening %s (%u KB)\n", name, (size + 1023) / 1024);
        outf("  [swf] header: %c%c%c version %d, %s\n", d[0], d[1], d[2], d[3], d[0] == 'C' ? "compressed" : "uncompressed");
        if (d[0] == 'F') {
            int nb = d[8] >> 3;
            (void)nb;
        }
        outf("  [swf] running...\n");
        (void)fps;
        redraw();
    }
    const char *err = NULL;
    u32 t = plat_ms();
    swf_locked = 0;
    swf_window = 0;
    swf_play(d, size, &err);
    audio_halt();
    if (verbose) outf("  [swf] played %u.%u s\n", (plat_ms() - t) / 1000, (plat_ms() - t) / 100 % 10);
    if (err) outf("  %s: %s\n", name, err);
    else outf("  %s ended\n", name);
}
static void list_apps(void) {
    int k = 0;
    for (int i = 0; i < fs_count() + docs_count(); i++) {
        const char *nm;
        u32 sz;
        kfile f;
        if (i < fs_count()) { if (!fs_get(i, &f)) continue; nm = f.name; }
        else if (!docs_get(i - fs_count(), &nm, &sz)) continue;
        u32 l = (u32)strlen(nm);
        if (l < 5 || (kstricmp(nm + l - 4, ".byr") && kstricmp(nm + l - 4, ".swf"))) continue;
        if (!kstricmp(nm, "cliprog.swf")) continue;
        outf("%s%-26s", k % 3 == 0 ? "  " : "", nm);
        if (++k % 3 == 0) out("\n");
    }
    if (k % 3) out("\n");
    if (!k) out("  no apps\n");
}
static void disks(void) {
    DIR *d = opendir("/sys/block");
    struct dirent *e;
    while (d && (e = readdir(d))) {
        const char *n = e->d_name;
        if (strncmp(n, "sd", 2) && strncmp(n, "hd", 2) && strncmp(n, "vd", 2) && strncmp(n, "sr", 2) && strncmp(n, "nvme", 4)) continue;
        char p[300], model[64] = "";
        unsigned long long s = 0;
        snprintf(p, sizeof p, "/sys/block/%s/size", n);
        FILE *f = fopen(p, "r");
        if (f) { if (fscanf(f, "%llu", &s) != 1) s = 0; fclose(f); }
        snprintf(p, sizeof p, "/sys/block/%s/device/model", n);
        f = fopen(p, "r");
        if (f) { if (!fgets(model, sizeof model, f)) model[0] = 0; fclose(f); }
        model[strcspn(model, "\r\n")] = 0;
        if (!strncmp(n, "sr", 2)) outf("  %-8s CD-ROM    %s\n", n, model);
        else outf("  %-8s %6.1f GB  %s\n", n, s / 2097152.0, model);
    }
    if (d) closedir(d);
    struct statvfs v;
    if (byr4_installed_disk() && !statvfs("/data", &v))
        outf("  ByroTT disk: %.1f GB free of %.1f GB\n", (double)v.f_bavail * v.f_frsize / 1e9, (double)v.f_blocks * v.f_frsize / 1e9);
    else out("  ByroTT is not installed (files are kept in memory)\n");
}
static void show_log(void) {
    FILE *f = fopen("/run/byrott/boot.log", "r");
    char l[256];
    int any = 0;
    while (f && fgets(l, sizeof l, f)) {
        any = 1;
        l[strcspn(l, "\r\n")] = 0;
        u32 c = strstr(l, "FAIL") ? RED : strstr(l, " OK ") ? GREEN : WHITE;
        out("  ");
        outc(l, c);
        out("\n");
    }
    if (f) fclose(f);
    if (!any) out("  no boot log\n");
    /* problems the kernel reported */
    static char klog[1 << 16];
    int n = klogctl(3, klog, sizeof klog - 1), shown = 0;
    if (n > 0) {
        klog[n] = 0;
        for (char *p = klog; *p && shown < 8;) {
            char *e = strchr(p, '\n');
            if (e) *e = 0;
            if (p[0] == '<' && p[1] >= '0' && p[1] <= '3') { outc("  [KERN] ", ORANGE); out(p + 3); out("\n"); shown++; }
            if (!e) break;
            p = e + 1;
        }
    }
}
static void check_disk(void) {
    if (!byr4_installed_disk()) { out("  ByroTT is not installed: nothing to check\n"); return; }
    char dev[64] = "";
    FILE *f = fopen("/run/byrott/datapart", "r");
    if (f) { if (!fgets(dev, sizeof dev, f)) dev[0] = 0; fclose(f); }
    dev[strcspn(dev, "\r\n")] = 0;
    if (!dev[0]) { out("  cannot find the ByroTT partition\n"); return; }
    outf("  checking %s ...\n", dev);
    redraw();
    char cmd[200];
    sync();
    snprintf(cmd, sizeof cmd, "umount /data && /sbin/e2fsck -fy %s >/tmp/fsck.txt 2>&1; r=$?; mount -t ext4 %s /data; exit $r", dev, dev);
    int r = system(cmd);
    int code = WIFEXITED(r) ? WEXITSTATUS(r) : 8;
    if (code == 0) out("  no errors found\n");
    else if (code == 1 || code == 2) out("  errors were found and fixed\n");
    else outf("  the check failed (code %d): see /tmp/fsck.txt\n", code);
}
static void net(void) {
    char b[96];
    outf("  %s\n", net_status(b));
    if (net_init() <= 0) return;
    u32 ms;
    char err[48];
    if (net_ping("1.1.1.1", &ms, err)) outf("  internet OK (ping %u ms)\n", ms);
    else outf("  internet: %s\n", err);
}

/* ================================================================ make (editor) */
static void make(const char *name) {
    char file[80];
    snprintf(file, sizeof file, "%s", name);
    if (!strchr(file, '.')) strncat(file, ".byr", sizeof file - strlen(file) - 1);
    char *lines[400];
    int n = 0;
    /* open an existing program */
    u32 size;
    u8 *d = docs_read(file, &size, (void *(*)(u32))malloc);
    const u8 *pt;
    u32 pn;
    if (d && byr_unpack(d, size, "prog.txt", &pt, &pn)) {
        for (u32 i = 0; i < pn && n < 400;) {
            u32 j = i;
            while (j < pn && pt[j] != '\n') j++;
            lines[n++] = strndup((const char *)pt + i, j - i);
            i = j + 1;
        }
    }
    free(d);
    outc("  ByroTT Maker - type your program, line by line\n", ORANGE);
    out("  .save  .run  .list  .edit N  .del N  .quit   (the commands are the Programming ones)\n");
    for (int i = 0; i < n; i++) outf("  %d| %s\n", i + 1, lines[i]);
    char buf[300], pr[16];
    for (;;) {
        snprintf(pr, sizeof pr, "  %d| ", n + 1);
        read_line(pr, buf, sizeof buf);
        if (!kstricmp(buf, ".quit")) break;
        if (!kstricmp(buf, ".list")) { for (int i = 0; i < n; i++) outf("  %d| %s\n", i + 1, lines[i]); continue; }
        if (!kstricmp(buf, ".save") || !kstricmp(buf, ".run")) {
            prog[0] = 0;
            for (int i = 0; i < n; i++) { strncat(prog, lines[i], sizeof prog - strlen(prog) - 2); strcat(prog, "\n"); }
            if (!kstricmp(buf, ".run")) { run_program(); redraw(); continue; }
            if (cli_export_swf(prog, file)) outf("  %s saved (compiled to SWF, %d lines)\n", file, n);
            else outf("  %s: could not save\n", file);
            continue;
        }
        if (!kstrnicmp(buf, ".edit ", 6)) {
            int k = atoi(buf + 6);
            if (k < 1 || k > n) { out("  no such line\n"); continue; }
            outf("  was: %s\n", lines[k - 1]);
            char nb[300];
            snprintf(pr, sizeof pr, "  %d| ", k);
            read_line(pr, nb, sizeof nb);
            free(lines[k - 1]);
            lines[k - 1] = strdup(nb);
            continue;
        }
        if (!kstrnicmp(buf, ".del ", 5)) {
            int k = atoi(buf + 5);
            if (k < 1 || k > n) { out("  no such line\n"); continue; }
            free(lines[k - 1]);
            memmove(lines + k - 1, lines + k, (n - k) * sizeof lines[0]);
            n--;
            continue;
        }
        if (!buf[0]) continue;
        char w0[16] = "";
        sscanf(buf, "%15s", w0);
        static const char *ok[] = {"color", "text", "rect", "circle", "beep", "wait", "key", "clear", 0};
        int good = 0;
        for (int i = 0; ok[i]; i++) if (!kstricmp(w0, ok[i])) good = 1;
        if (!good || !buf[0]) { out("  not a program command (color text rect circle beep wait key clear)\n"); continue; }
        if (n < 400) lines[n++] = strdup(buf);
    }
    for (int i = 0; i < n; i++) free(lines[i]);
}

/* ================================================================ main */
static void handle(char *line) {
    char copy[512];
    kstrcpy(copy, line, sizeof copy);
    char *w[8];
    int n = split(copy, w, 8);
    if (!n) return;
    const char *c = w[0];
    if (!kstricmp(c, "help")) help();
    else if (!kstricmp(c, "play") || !kstricmp(c, "run")) { if (n < 2) out("  which file?\n"); else play_file(w[1]); }
    else if (!kstricmp(c, "make")) { if (n < 2) out("  make NAME.byr\n"); else make(w[1]); }
    else if (!kstricmp(c, "apps")) list_apps();
    else if (!kstricmp(c, "disks")) disks();
    else if (!kstricmp(c, "check")) check_disk();
    else if (!kstricmp(c, "log")) show_log();
    else if (!kstricmp(c, "net")) net();
    else if (!kstricmp(c, "reset") && n > 1 && !kstricmp(w[1], "ui")) {
        int r = docs_remove("byrott.cfg") + docs_remove("byrott.desk") + docs_remove("byrott.dock");
        outf("  settings, desktop and dock reset (%d files)\n", r);
    } else if (!kstricmp(c, "verbose")) {
        verbose = n > 1 && !kstricmp(w[1], "on");
        outf("  verbose messages %s\n", verbose ? "on" : "off");
    } else if (!kstricmp(c, "keyboard")) {
        if (n < 2) { outf("  keyboard layout: %s (us uk it de fr es)\n", byr4_layout()); return; }
        if (!byr4_set_layout(w[1])) { out("  layouts: us uk it de fr es\n"); return; }
        byr4_save_layout();
        outf("  keyboard layout: %s\n", byr4_layout());
    } else if (!kstricmp(c, "restart")) { if (ask_yes("  Restart now? (y/n) ")) plat_reboot(); }
    else if (!kstricmp(c, "shutdown")) { if (ask_yes("  Turn off the computer? (y/n) ")) plat_poweroff(); }
    else if (!kstricmp(c, "new")) { prog[0] = 0; out("  new program started\n"); }
    else if (!kstricmp(c, "list")) {
        int k = 1;
        for (char *p = prog; *p; k++) {
            char *e = strchr(p, '\n');
            int l = e ? (int)(e - p) : (int)strlen(p);
            outf(" %2d  %.*s\n", k, l, p);
            p += l + (e ? 1 : 0);
        }
        if (k == 1) out("  the program is empty\n");
    } else if (!kstricmp(c, "show")) { run_program(); }
    else if (!kstricmp(c, "export")) {
        if (n < 2) { out("  export NAME.swf\n"); return; }
        u32 sz = 0;
        if (cli_export_swf(prog, w[1])) {
            u8 *d = docs_read(w[1], &sz, (void *(*)(u32))malloc);
            free(d);
            outf("  compiling %d lines ... %s saved (%u KB)\n", prog_lines(), w[1], (sz + 1023) / 1024);
        } else outf("  %s: could not save\n", w[1]);
    } else {
        int r = draw_cmd(line, 1);
        if (r == 0) { outf("  unknown command: %s (type help)\n", c); return; }
        if (r < 0) { out("  wrong values (type help)\n"); return; }
        if (strlen(prog) + strlen(line) + 2 < sizeof prog) { strcat(prog, line); strcat(prog, "\n"); }
        if (r == 1) { canvas_show(1); wait_key(); }
    }
}

void cli_main(void) {
    byr4_load_layout();
    cols = scr_w / 8;
    rows = scr_h / 16;
    grid = calloc((size_t)cols * rows, 1);
    gcol = calloc((size_t)cols * rows, 4);
    canvas = calloc((size_t)scr_w * scr_h, 4);
    for (int i = 0; i < scr_w * scr_h; i++) canvas[i] = BLACK;
    boot_report();
    out("\nCommands:\n");
    help();
    out("\n");
    char line[512];
    for (;;) {
        read_line(">", line, sizeof line);
        handle(line);
    }
}
