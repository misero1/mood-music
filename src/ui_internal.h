/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_internal.h - shared state and helpers for the interface modules
 * (ui.c core + main screen, ui_icons.c, ui_timer.c, ui_editor.c, ui_viz.c, ui_tour.c)
 */
#ifndef MOODMUSIC_UI_INTERNAL_H
#define MOODMUSIC_UI_INTERNAL_H

#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_FAVS   12
#define MAX_MINE   24
#define MAX_ZONES  900
#define NBARS      56
#define NSLIDERS   4
#define NCHIPS     10
#define MAX_TABS   16
#define TAB_MOODS  2048
#define MAX_MENU   28
#define MAX_FONTS  24
#define MAX_DD     2100
#define NEFFECTS   21

/* ---- icons (drawn as vector shapes, see ui_icons.c) ---- */
enum {
    ICN_NONE, ICN_PLAY, ICN_PAUSE, ICN_NEXT, ICN_PREV, ICN_HEART, ICN_HEART_FILL, ICN_LOCK, ICN_SHUFFLE, ICN_SUN, ICN_NOTE,
    ICN_GEAR, ICN_PALETTE, ICN_CLOSE, ICN_CHECK, ICN_DOWN, ICN_RIGHT, ICN_LEFT, ICN_ADD, ICN_DELETE, ICN_IMPORT, ICN_EXPORT,
    ICN_RESET, ICN_IMAGE, ICN_SAVE, ICN_TIMER, ICN_WAVE, ICN_MINI, ICN_EXPAND, ICN_FULLSCREEN, ICN_GRID, ICN_EDIT, ICN_BACK,
    ICN_HELP, ICN_SKIP, ICN_COPY, ICN_SPARKLE, ICN_MOVE, ICN_COFFEE
};

/* ---- views ---- */
enum { VIEW_MAIN, VIEW_EDITOR, VIEW_VIZ, VIEW_MINI };
enum { DR_NONE, DR_SETTINGS, DR_THEME, DR_TIMER };

/* ---- zone ids ---- */
enum {
    Z_NONE, Z_BLOCK, Z_TAB, Z_TAB_ADD, Z_TAB_MORE, Z_NEW_MOOD, Z_CARD, Z_GRID, Z_PLAY, Z_CHIP, Z_SLIDER, Z_HDR_BTN, Z_TIMER_PILL,
    Z_BACKDROP, Z_DRAWER, Z_DRAWER_CLOSE, Z_TOGGLE, Z_PRESET, Z_MINE, Z_MINE_DEL, Z_COLOR, Z_SEG,
    Z_TSLIDER, Z_DD_BOX, Z_BUTTON, Z_PICK_BACK, Z_PICK_SV, Z_PICK_HUE, Z_PICK_SWATCH, Z_FIELD,
    Z_PICK_BTN, Z_MENU_BACK, Z_MENU_ITEM, Z_DD_BACK, Z_DD_ITEM, Z_DD_LIST, Z_DLG_BACK, Z_DLG_BTN,
    /* timer */
    Z_TM_BTN, Z_TM_SLIDER, Z_TM_TOGGLE, Z_TM_SEG,
    /* editor */
    Z_ED_AREA, Z_ED_BTN, Z_ED_SLIDER, Z_ED_TOGGLE, Z_ED_SEG,
    /* visualizer */
    Z_VIZ_AREA, Z_VIZ_BTN, Z_VIZ_EFFECT, Z_VIZ_SEG, Z_VIZ_SLIDER, Z_VIZ_TOGGLE,
    /* mini player + tour */
    Z_MINI_BTN, Z_TOUR_BTN, Z_TOUR_BACK,
    Z_COUNT
};

enum { CH_SAVE, CH_NEXT, CH_LOCK, CH_SHUFFLE, CH_DAY, CH_SONGS, CH_DRUMS, CH_BASS, CH_CHORDS, CH_MELODY };
enum { SL_VOL, SL_AMB, SL_ENERGY, SL_TEMPO };
enum { TS_RADIUS, TS_FONTSIZE, TS_DIM, TS_BLUR, TS_OPACITY };
enum { SEG_BGSTYLE, SEG_ACCENT, SEG_CARD, SEG_VIZ };
enum { BTN_SAVE_THEME, BTN_IMPORT, BTN_EXPORT, BTN_RESET, BTN_IMAGE, BTN_IMAGE_REMOVE, BTN_TOUR, BTN_DONATE, BTN_SOURCE };
enum { SET_MIN_TRAY, SET_CLOSE_TRAY, SET_AUTOPLAY };
enum { HB_THEME, HB_SETTINGS, HB_TIMER, HB_VIZ, HB_MINI, HB_DONATE };
#define DONATE_URL "https://ko-fi.com/misero1"
#define SOURCE_URL "https://github.com/misero1/mood-music"

/* colour picker targets: 0..10 = theme colours (8..10 = timer colours), then these */
#define PK_MOOD 20
#define PK_VIZ  21
#define NTHEME_COLORS 11

/* dropdown owners */
enum { DD_FONT = 1, DD_TABS_MORE, DD_ED_TAB, DD_ED_FROM, DD_ED_SCALE, DD_ED_PROG, DD_ED_KEYS_INST, DD_ED_KEYS_STYLE,
       DD_ED_ARP_INST, DD_ED_ARP_STYLE, DD_ED_BASS_INST, DD_ED_BASS_STYLE, DD_ED_DRUM_STYLE, DD_ED_MEL_INST, DD_ED_MEL_DOUBLE };

/* dialogs */
enum { DLG_NONE, DLG_SAVE_THEME, DLG_NEW_TAB, DLG_RENAME_TAB, DLG_DELETE_MOOD, DLG_DELETE_TAB, DLG_DISCARD_EDIT };

/* menus */
enum { MENU_CARD, MENU_FAV, MENU_TAB, MENU_MOVE };

typedef struct {
    char name[48];
    uint32_t bg, bg2, surface, hover, text, text2, accent, track;   /* 0xRRGGBB */
    int bg_style;        /* 0 solid, 1 vertical gradient, 2 diagonal gradient */
    int per_mood;        /* 1 = accent follows each mood's colour */
    float radius;        /* 0 square .. 1 round */
    int card_style;      /* 0 filled, 1 outline, 2 glass */
    char font[48];
    float font_scale;    /* 0.85 .. 1.3 */
    char image[520];
    float dim, blur;     /* background image: 0..1 */
    int viz;             /* 0 bars, 1 wave, 2 dots, 3 off (small visualizer in the player) */
    float opacity;       /* 0.7 .. 1 */
    uint32_t timer_focus, timer_short, timer_long;
} Theme;

typedef struct { int mood, blend, blend2, key, bpm, prog; } Fav;
typedef struct { float x, y, w, h; int id, p, cur; const char *tip; } Zone;
typedef struct { char buf[96]; int len, caret, all; } Field;
typedef struct { char label[120]; int icon, cmd, arg, enabled, sep, danger; } MenuItem;
typedef struct { char name[32]; int builtin; int n; int ids[TAB_MOODS]; } TabDef;
typedef struct { uint32_t bg, bg2, surf, hover, text, text2, dim, accent, on_acc, track, line, drawer; float rad; int dark; } Pal;

typedef struct { float x, y, vx, vy, life, size, hue; } Particle;

struct Ui {
    Engine *eng;
    float s;
    float W, H;
    Canvas *c;
    int view;

    /* music state */
    int mood, blend, blend2, playing, started;
    int parts, lock, shuffle, daytime, songs;
    float slider[NSLIDERS];
    Fav favs[MAX_FAVS];
    int nfavs;
    double next_shuffle;
    int last_gap;
    const char *day_label;

    /* tabs */
    TabDef tabs[MAX_TABS];
    int ntabs, tab;                 /* tab == ntabs means Favorites */
    int tab_cards[TAB_MOODS + MAX_FAVS], ncards;
    float tab_more_x;

    /* settings */
    int min_tray, close_tray, autoplay, tour_done;

    /* themes */
    Theme th;
    Theme mine[MAX_MINE];
    int nmine;
    CvImage *bgimg;
    char bgimg_path[520];
    char fonts[MAX_FONTS][48];
    int nfonts;

    /* drawers */
    int drawer, drawer_target;
    float drawer_t, drawer_scroll, drawer_scroll_target, drawer_content_h, drawer_view_h;

    /* colour picker */
    int picker;
    uint32_t pk_before;
    float pk_h, pk_s, pk_v;
    CvImage *pk_sv_img, *pk_hue_img;
    float pk_img_hue;

    /* text fields */
    Field hex, name, ed_name, ed_desc;
    Field *focus;

    /* dropdown popover */
    int dd_open, dd_owner, dd_sel, dd_n, dd_fontpreview;
    char dd_items[MAX_DD][64];
    int dd_values[MAX_DD];
    float dd_x, dd_y, dd_w, dd_scroll;

    /* dialog */
    int dlg, dlg_param, dlg_field, dlg_danger;
    char dlg_title[80], dlg_msg[200], dlg_ok[32];

    /* context menu */
    MenuItem menu[MAX_MENU];
    int menu_n, menu_open, menu_ctx, menu_target;
    float menu_x, menu_y;

    /* grid */
    float grid_scroll, grid_scroll_target, grid_max;

    /* interaction */
    Zone z[MAX_ZONES];
    int nz;
    int hot_id, hot_p;
    double hot_since;
    int drag_id, drag_p;
    float drag_x, drag_y, drag_w, drag_h;
    float mx, my;
    double last_input;

    /* animation */
    float bars[NBARS];
    float anim, caret_t;
    double now;
    char toast[160];
    double toast_until;

    /* focus timer */
    int tm_running, tm_phase, tm_waiting, tm_session;   /* phase: 0 focus, 1 short break, 2 long break */
    double tm_end, tm_left;                              /* ms */
    int tm_focus_min, tm_short_min, tm_long_min, tm_every;
    int tm_auto_break, tm_auto_focus, tm_break_mode, tm_chime;
    double tm_today_ms;
    int tm_today_day;
    int tm_saved_mood, tm_saved_blend, tm_saved_blend2, tm_saved_playing, tm_swapped;

    /* mood editor */
    MoodDef ed;
    int ed_id, ed_preview, ed_tab, ed_dirty;
    int ed_prev_mood, ed_prev_blend, ed_prev_blend2, ed_prev_playing;
    float ed_scroll, ed_scroll_target, ed_content_h;

    /* visualizer */
    int viz_effect, viz_color_mode, viz_auto, viz_info, viz_gallery, viz_full;
    uint32_t viz_color;
    float viz_sens;
    double viz_cycle_at;
    float vz_bands[64], vz_peaks[64], vz_wave[512], vz_l[512], vz_r[512];
    float vz_bass, vz_mid, vz_high, vz_energy, vz_beat, vz_avg_bass, vz_t;
    float vz_hist[32][64];
    int vz_hist_pos;
    Particle vz_p[400];
    int vz_np;
    struct { float x, y, t, life, hue, size; int midi; } vz_notes[160];
    int vz_nn;
    unsigned vz_note_seq;
    double vz_last, vz_beats[16];
    int vz_beat_n;
    float vz_flow, vz_ref, vz_rms, vz_ctl_a;
    int vz_gallery_scroll;

    /* mini player */
    int mini_prev_view;

    /* tour */
    int tour_step;   /* -1 = not running */
};

extern Ui *U;
extern Pal P;

/* colour helpers */
uint32_t A(uint32_t rgb, int a);
uint32_t mix(uint32_t a, uint32_t b, float t);
float lum(uint32_t c);
uint32_t on_color(uint32_t bg);
float clampf(float x, float a, float b);
float ease(float t);
void hsv_to_rgb(float h, float s, float v, uint32_t *out);
void rgb_to_hsv(uint32_t c, float *h, float *s, float *v);
void hexstr(uint32_t c, char *out);
uint32_t readable(uint32_t c);   /* nudges a colour so it stands out from the background */

/* drawing (logical units) */
#define SC(v) ((v) * U->s)
void u_rect(float x, float y, float w, float h, uint32_t c);
void u_rrect(float x, float y, float w, float h, float r, uint32_t c);
void u_srect(float x, float y, float w, float h, float r, float lw, uint32_t c);
void u_circle(float x, float y, float r, uint32_t c);
void u_ring(float cx, float cy, float r, float lw, uint32_t c);
void u_arc(float cx, float cy, float r, float a0, float a1, float lw, uint32_t c);
void u_line(float x1, float y1, float x2, float y2, float lw, uint32_t c);
void u_text(const char *s, float x, float y, float w, float h, float px, int bold, uint32_t c, int flags);
void u_text_font(const char *s, const char *font, float x, float y, float w, float h, float px, int bold, uint32_t c, int flags);
float u_textw(const char *s, float px, int bold);
void u_icon(int icon, float x, float y, float w, float h, float px, uint32_t c);
void u_clip(float x, float y, float w, float h);
void u_unclip(void);
void u_zone(float x, float y, float w, float h, int id, int p, int cur);
void u_zone_tip(float x, float y, float w, float h, int id, int p, int cur, const char *tip);
int  u_hot(int id, int p);
int  u_find_zone(int id, int p, float *x, float *y, float *w, float *h);
void draw_icon(int icon, float cx, float cy, float size, uint32_t c);   /* ui_icons.c */

/* components */
float chip_r(float h);
void surface(float x, float y, float w, float h, float r, int hovered, int selected, uint32_t sel_col);
void button(float x, float y, float w, float h, int icon, const char *label, int primary, int enabled, int hovered, int id, int p);
void slider_draw(float x, float y, float w, float v, int centered, int enabled, int active);
void toggle_draw(float x, float y, int on, int hovered);
void segmented(float x, float y, float w, const char **opts, int n, int sel, int zid, int seg_id);
void field_draw(Field *f, float x, float y, float w, float h, int fid);
void dropdown_box(float x, float y, float w, float h, const char *value, int owner, const char *font);
float section(const char *title, float x, float y, float w);
float labelled_slider(float x, float y, float w, const char *label, const char *value, float v, int zid, int p, const char *lo, const char *hi);
float toggle_row(float x, float y, float w, const char *title, const char *sub, int on, int zid, int id);
float color_row(float x, float y, float w, const char *label, uint32_t c, int slot, int dimmed);
void toast(const char *msg);

/* actions shared between modules */
void dd_open_list(int owner, float x, float y, float w, int sel, int fontpreview);
void dd_add(const char *label, int value);
void open_picker(int target);
void open_dialog(int kind, const char *title, const char *msg, const char *ok, int has_field, const char *field_text, int danger, int param);
void set_playing(int p);
void choose_mood(int m);
void set_blends(int b1, int b2);
void save_settings(void);
void save_layout(void);
void save_custom_moods(void);
int  mood_tab(int mood);
void tab_add_mood(int tab, int mood);
void tab_remove_mood(int mood);
int  is_music_mix(void);
void mix_title(int a, int b, int c, char *out, int n);
uint32_t mood_accent(int mood);
void open_drawer(int which);
void close_drawer(void);
void set_view(int v);
void paint_small_viz(float x, float y, float w, float h);
void field_set(Field *f, const char *s);
void u8cpy(char *dst, int n, const char *src);   /* copy, truncating only at a whole UTF-8 character */
char *cfg_get_alloc(const char *key);              /* whole stored string (caller frees), or NULL */
int *custom_ids(int *n);                           /* every custom mood id (caller frees) */
void click_chip(int c);
int  chip_on(int c);

/* modules */
void timer_paint_drawer(float x, float y, float w);
void timer_paint_pill(float x, float y, float h, float *w_out);
void timer_tick(void);
int  timer_click(Zone *z, float x, float y, int dbl);
void timer_drag(int id, int p, float v);
void timer_start(void);
void timer_load(void);
void timer_save(void);
const char *timer_phase_name(int phase);
uint32_t timer_color(int phase);
void timer_format(char *out, int n);

void editor_open(int mood_id, int copy_from);
void editor_paint(void);
int  editor_click(Zone *z, float x, float y, int dbl);
void editor_drag(int id, int p, float v);
void editor_dropdown(int owner, int value);
void editor_color_changed(void);
int  editor_key(int key);
void editor_wheel(float notches);
void editor_cancel(void);
void editor_flush(void);
void editor_flush_if_due(void);
void editor_field_changed(Field *f);

void viz_paint(void);
void viz_tick(void);
int  viz_click(Zone *z, float x, float y, int dbl);
void viz_drag(int id, int p, float v);
int  viz_key(int key);
void viz_load(void);
void viz_save(void);
const char *viz_effect_name(int i);

void mini_paint(void);
int  mini_click(Zone *z);
void tour_paint(void);
int  tour_click(Zone *z);
int  tour_key(int key);
void tour_start(void);

#endif
