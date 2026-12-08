/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui.h - the Mood Music interface, platform independent.
 * The Windows shell (main_win.c), the Linux shell (main_linux.c) and the screenshot tests feed it input and a
 * Canvas to paint on. All coordinates passed in are device pixels.
 */
#ifndef MOODMUSIC_UI_H
#define MOODMUSIC_UI_H

#include "canvas.h"
#include "engine.h"

typedef struct Ui Ui;

/* special keys (letters and digits are passed as their uppercase ASCII codes) */
enum { UK_SPACE = 256, UK_ESC, UK_TAB, UK_ENTER, UK_BACK, UK_DEL, UK_LEFT, UK_RIGHT, UK_UP, UK_DOWN, UK_HOME, UK_END, UK_F11 };
enum { CUR_ARROW, CUR_HAND, CUR_IBEAM };

Ui   *ui_create(Engine *e, float scale);
void  ui_set_scale(Ui *u, float scale);
void  ui_paint(Ui *u, Canvas *c, int w, int h);
void  ui_mouse_move(Ui *u, int x, int y);
void  ui_mouse_down(Ui *u, int x, int y, int right, int dbl);
void  ui_mouse_up(Ui *u, int x, int y, int right);
void  ui_mouse_leave(Ui *u);
void  ui_wheel(Ui *u, int x, int y, float notches);       /* positive = away from the user (up) */
int   ui_key(Ui *u, int key, int ctrl, int shift);         /* returns 1 if handled */
void  ui_char(Ui *u, unsigned codepoint);
void  ui_tick(Ui *u, double now_ms);                       /* call ~30 times a second */
int   ui_cursor(Ui *u);
void  ui_min_size(Ui *u, int *w, int *h);                  /* smallest sensible client size, device px */

/* for the window shell */
int      ui_min_to_tray(Ui *u);
int      ui_close_to_tray(Ui *u);
float    ui_opacity(Ui *u);
unsigned ui_window_color(Ui *u);     /* 0xRRGGBB, for the title bar */
int      ui_is_dark(Ui *u);
int      ui_playing(Ui *u);
void     ui_toggle_play(Ui *u);
void     ui_next(Ui *u);
void     ui_now_playing(Ui *u, char *out, int n);
void     ui_save(Ui *u);
int      ui_frame_ms(Ui *u);                 /* how often to call ui_tick (16 in the visualizer, else 33) */
int      ui_drag_area(Ui *u, int x, int y);  /* 1 if the point drags the window (mini player background) */
void     ui_leave_mini(Ui *u);               /* restore the normal window from the mini player */
int      ui_view(Ui *u);                     /* 0 main, 1 editor, 2 visualizer, 3 mini */

/* ---- provided by the platform layer ---- */
void plat_invalidate(void);
void plat_capture(int on);
int  plat_cfg_get_int(const char *key, int def);
void plat_cfg_set_int(const char *key, int v);
int  plat_cfg_get_str(const char *key, char *out, int n);   /* 1 if found */
void plat_cfg_set_str(const char *key, const char *v);
int  plat_open_file(char *out, int n, int kind);            /* kind 0 = image, 1 = theme; 1 if chosen */
int  plat_save_file(char *out, int n, int kind, const char *suggested_name);
int  plat_read_file(const char *path, char *buf, int n);    /* bytes read or -1 */
int  plat_write_file(const char *path, const char *data);   /* 1 on success */
int  plat_clipboard_get(char *out, int n);
void plat_clipboard_set(const char *s);
int  plat_local_hour(void);
int  plat_font_installed(const char *family);
void plat_window_style_changed(void);
int  plat_today(void);                                      /* a number that changes once per local day */
void plat_set_mini(int on, int w, int h);                   /* borderless, always-on-top small window (device px) */
void plat_set_fullscreen(int on);
int  plat_has_tray(void);
int  plat_cfg_str_len(const char *key);                     /* bytes needed for a stored string incl. the 0 (0 = none) */
void plat_open_url(const char *url);                        /* open a web page in the default browser */

#endif
