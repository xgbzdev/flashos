/* ByroTT 4.0 "Mirage": Linux edition glue.  Copyright (c) 2026 FlashOS. */
#ifndef BYR4_H
#define BYR4_H
#include "kernel.h"

#define BYR4_NAME "ByroTT 4.0 - Mirage"
#define BYR4_VERSION "4.0.0"

/* host/linux.c */
void byr4_start(const char *root);   /* before the screen opens */
int byr4_installed_disk(void);       /* the data disk is mounted on /data */
int byr4_safe_mode(void);
int byr4_cli_mode(void);
int byr4_alt_tab(void);
int byr4_set_layout(const char *code);   /* us uk it de fr es */
const char *byr4_layout(void);
void byr4_load_layout(void);
void byr4_save_layout(void);
const char *byr4_wifi_if(void);
const char *byr4_wifi_status(char *b, int max);   /* "state|ssid|ip" */
int byr4_wifi_scan(char *out, int max);           /* "ssid\tsignal\tsecure\n"... */
const char *byr4_wifi_connect(const char *ssid, const char *pass);
void byr4_text_console(int on);
int byr4_screenshot(const char *path);
void byr4_unmount_data(void);
void byr4_script_tick(void);
void byr4_inject_key(int linux_code, int down);
void byr4_inject_mouse(int x, int y, int b);
void byr4_inject_wheel(int n);
u8 *byr4_slurp(const char *path, u32 *size);
const char *byr4_root(void);

/* kernel/byr4.c */
int byr_unpack(const u8 *d, u32 n, const char *want, const u8 **out, u32 *outn); /* .byr packages */
const u8 *byr4_find_app(const char *name, u32 *size);   /* SWF of an app (fs, disk, .byr) */
void byr4_draw_text(int x, int y, const char *s, u32 col, int scale);  /* 8x16 font */
void cli_main(void);                  /* kernel/cli4.c */
int cli_export_swf(const char *prog, const char *name);
#endif
