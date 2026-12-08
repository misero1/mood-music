/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* Renders screenshots of the real UI (with the real engine) using the Cairo canvas.
 * Walks through every screen: tour, main, menus, tabs, mood creator, timer, visualizer, mini player.
 */
#include "../src/ui_internal.h"
#include "../src/canvas_cairo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- platform stubs ---- */
static char *cfg_k[256], *cfg_v[256]; static int ncfg;
static int mini_on, mini_w, mini_h, full_on, has_tray = 1;
void plat_invalidate(void) {}
void plat_capture(int on) { (void)on; }
static int cfg_find(const char *k) { int i; for (i = 0; i < ncfg; i++) if (!strcmp(cfg_k[i], k)) return i; return -1; }
int plat_cfg_get_str(const char *k, char *o, int n) { int i = cfg_find(k); if (i < 0) return 0; snprintf(o, n, "%s", cfg_v[i]); return 1; }
void plat_cfg_set_str(const char *k, const char *v) { int i = cfg_find(k); if (i < 0) { i = ncfg++; cfg_k[i] = strdup(k); cfg_v[i] = NULL; } free(cfg_v[i]); cfg_v[i] = strdup(v); }
int plat_cfg_str_len(const char *k) { int i = cfg_find(k); return i < 0 ? 0 : (int)strlen(cfg_v[i]) + 1; }
int plat_cfg_get_int(const char *k, int d) { char b[64]; return plat_cfg_get_str(k, b, 64) ? atoi(b) : d; }
void plat_cfg_set_int(const char *k, int v) { char b[32]; sprintf(b, "%d", v); plat_cfg_set_str(k, b); }
int plat_open_file(char *o, int n, int kind) { snprintf(o, n, "%s", kind == 0 ? "out/test_bg.png" : "out/test.moodtheme"); return 1; }
int plat_save_file(char *o, int n, int kind, const char *s) { (void)kind; snprintf(o, n, "out/%s", s); return 1; }
int plat_read_file(const char *p, char *b, int n) { FILE *f = fopen(p, "rb"); int r; if (!f) return -1; r = (int)fread(b, 1, n, f); fclose(f); return r; }
int plat_write_file(const char *p, const char *d) { FILE *f = fopen(p, "wb"); if (!f) return 0; fputs(d, f); fclose(f); return 1; }
int plat_clipboard_get(char *o, int n) { snprintf(o, n, "#FF8800"); return 1; }
void plat_clipboard_set(const char *s) { (void)s; }
int plat_local_hour(void) { return 20; }
int plat_today(void) { return 20000; }
int plat_font_installed(const char *f) { (void)f; return 1; }
void plat_window_style_changed(void) {}
void plat_set_mini(int on, int w, int h) { mini_on = on; mini_w = w; mini_h = h; }
void plat_set_fullscreen(int on) { full_on = on; }
int plat_has_tray(void) { return has_tray; }
static char opened_url[256];
void plat_open_url(const char *u) { snprintf(opened_url, sizeof(opened_url), "%s", u); }

static Engine *E; static Ui *UI; static double T = 0;
static float SCALE = 1.0f;
static int W = 980, H = 720;

static void pump(int ticks) { static float buf[4096]; int i; for (i = 0; i < ticks; i++) { engine_render(E, buf, 1455); T += 33; ui_tick(UI, T); } }
static void paint_only(int w, int h) { cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h); Canvas *c = cvc_begin(s); ui_paint(UI, c, w, h); cvc_end(c); cairo_surface_destroy(s); }

static cairo_surface_t *render(int w, int h)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    Canvas *c = cvc_begin(s);
    ui_paint(UI, c, w, h);
    cvc_end(c);
    return s;
}
static void shot_sz(const char *name, int w, int h)
{
    cairo_surface_t *s = render(w, h);
    char path[256];
    snprintf(path, sizeof(path), "out/ui/%s.png", name);
    cairo_surface_write_to_png(s, path);
    cairo_surface_destroy(s);
}
static void shot(const char *name) { shot_sz(name, W, H); }

static int zone_xy(int id, int p, int *x, int *y)
{
    int i;
    for (i = UI->nz - 1; i >= 0; i--)
        if (UI->z[i].id == id && (p < 0 || UI->z[i].p == p)) {
            *x = (int)((UI->z[i].x + UI->z[i].w / 2) * UI->s);
            *y = (int)((UI->z[i].y + UI->z[i].h / 2) * UI->s);
            return 1;
        }
    return 0;
}
static int clickw(int id, int p, int right, int w, int h)
{
    int x, y;
    paint_only(w, h);
    if (!zone_xy(id, p, &x, &y)) { printf("  ! zone %d/%d not found\n", id, p); return 0; }
    ui_mouse_move(UI, x, y);
    ui_mouse_down(UI, x, y, right, 0);
    ui_mouse_up(UI, x, y, right);
    return 1;
}
static int click(int id, int p, int right) { return clickw(id, p, right, W, H); }
static void hover(int id, int p) { int x, y; paint_only(W, H); if (zone_xy(id, p, &x, &y)) ui_mouse_move(UI, x, y); }
static void type(const char *s) { while (*s) ui_char(UI, (unsigned char)*s++); }
static int find(const char *n) { int i; for (i = 0; i < MOOD_COUNT; i++) if (!strcmp(engine_mood_name(i), n)) return i; return 0; }
static int card_of(int mood) { int i; for (i = 0; i < UI->ncards; i++) if (UI->tab_cards[i] == mood) return i; return -1; }
static int menu_item(const char *prefix) { int i; for (i = 0; i < UI->menu_n; i++) if (!strncmp(UI->menu[i].label, prefix, strlen(prefix))) return i; printf("  ! menu item %s missing\n", prefix); return 0; }
static void hide_controls(void) { UI->last_input = T - 100000; }

#include <time.h>
static double ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static double time_paint(int w, int h, int n)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    double t0, worst = 0;
    int i;
    for (i = 0; i < n; i++) {
        Canvas *c;
        double a;
        pump(1);
        a = ms_now();
        c = cvc_begin(s); ui_paint(UI, c, w, h); cvc_end(c);
        a = ms_now() - a;
        worst += a / n;   /* average */
    }
    (void)t0;
    cairo_surface_destroy(s);
    return worst;
}
static void perf(void)
{
    int i;
    double t;
    E = engine_create(44100, 7);
    UI = ui_create(E, 1.0f);
    UI->tour_step = -1;
    choose_mood(find("Anime"));
    pump(60);
    {
        double a = ms_now(); int k; static float buf[4096];
        for (k = 0; k < 300; k++) engine_render(E, buf, 1024);
        printf("audio: %.2f ms per 1024-frame block (%.1f%% of real time)\n", (ms_now() - a) / 300, (ms_now() - a) / 300 / 23.2 * 100);
    }
    t = time_paint(1280, 800, 40); printf("main screen 1280x800: avg %.1f ms\n", t);
    t = time_paint(1920, 1080, 20); printf("main screen 1920x1080: avg %.1f ms\n", t);
    open_drawer(DR_THEME); pump(20);
    t = time_paint(1280, 800, 20); printf("theme drawer: avg %.1f ms\n", t);
    close_drawer(); pump(20);
    set_view(VIEW_VIZ);
    for (i = 0; i < NEFFECTS; i++) {
        UI->viz_effect = i;
        t = time_paint(1920, 1080, 20);
        printf("viz %-13s 1920x1080: avg %5.1f ms\n", viz_effect_name(i), t);
    }
    for (i = 0; i < NEFFECTS; i++) {   /* thumbnail cost */
        cairo_surface_t *sf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 300, 180);
        double a = 0; int k;
        UI->viz_effect = i; UI->viz_gallery = 0;
        for (k = 0; k < 10; k++) { Canvas *c = cvc_begin(sf); double b = ms_now(); ui_paint(UI, c, 300, 180); a += (ms_now() - b) / 10; cvc_end(c); pump(1); }
        printf("  thumb %-13s %.2f ms\n", viz_effect_name(i), a);
        cairo_surface_destroy(sf);
    }
    UI->viz_gallery = 1;
    t = time_paint(1920, 1080, 10); printf("viz gallery 1920x1080: avg %.1f ms\n", t);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 1 && !strcmp(argv[1], "perf")) { perf(); return 0; }
    if (argc > 1 && !strcmp(argv[1], "many")) {   /* 1000 custom moods across tabs survive a save and reload */
        int k, n1, n2, *ids;
        MoodDef d;
        E = engine_create(44100, 7);
        UI = ui_create(E, 1.0f);
        for (k = 0; k < 1000; k++) {
            int id;
            engine_get_def(k % MOOD_COUNT, &d);
            snprintf(d.name, sizeof(d.name), "Mood \xc3\xa9t\xc3\xa9 %d", k);
            id = engine_custom_save(-1, &d);
            tab_add_mood(k % 2, id);
        }
        save_custom_moods(); save_layout();
        ids = custom_ids(&n1); free(ids);
        for (k = n1 - 1; k >= 0; k--) { ids = custom_ids(&n2); engine_custom_delete(ids[0]); free(ids); }
        UI = ui_create(E, 1.0f);
        ids = custom_ids(&n2); free(ids);
        printf("custom moods saved %d, after reload %d; tab0 %d moods, tab1 %d moods; stored %d KB\n", n1, n2, UI->tabs[0].n, UI->tabs[1].n,
               plat_cfg_str_len("CustomMoodsV1") / 1024);
        return 0;
    }
    if (argc > 1) SCALE = (float)atof(argv[1]);
    W = (int)(980 * SCALE); H = (int)(720 * SCALE);
    E = engine_create(44100, 7);
    UI = ui_create(E, SCALE);
    {   /* a test background picture */
        cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1200, 800);
        cairo_t *cr = cairo_create(s);
        cairo_pattern_t *p = cairo_pattern_create_linear(0, 0, 1200, 800);
        cairo_pattern_add_color_stop_rgb(p, 0, 0.95, 0.55, 0.35); cairo_pattern_add_color_stop_rgb(p, 1, 0.25, 0.2, 0.55);
        cairo_set_source(cr, p); cairo_paint(cr);
        for (i = 0; i < 30; i++) { cairo_set_source_rgba(cr, 1, 1, 0.8, 0.25); cairo_arc(cr, (i * 397) % 1200, (i * 211) % 800, 20 + (i * 13) % 90, 0, 6.3); cairo_fill(cr); }
        cairo_surface_write_to_png(s, "out/test_bg.png");
        cairo_destroy(cr); cairo_surface_destroy(s); cairo_pattern_destroy(p);
    }

    /* ---------------- first-run tour ---------------- */
    pump(3);
    if (UI->tour_step != 0) printf("  ! tour did not start on first run\n");
    shot("01_tour_welcome");
    click(Z_TOUR_BTN, 2, 0); shot("02_tour_cards");
    click(Z_TOUR_BTN, 2, 0); shot("03_tour_tabs");
    click(Z_TOUR_BTN, 2, 0); shot("04_tour_new_mood");
    for (i = 0; i < 4; i++) click(Z_TOUR_BTN, 2, 0);
    shot("05_tour_timer");
    for (i = 0; i < 3; i++) click(Z_TOUR_BTN, 2, 0);
    shot("06_tour_last");
    click(Z_TOUR_BTN, 2, 0);
    if (UI->tour_step != -1 || !UI->tour_done) printf("  ! tour did not finish\n");

    /* ---------------- main screen ---------------- */
    click(Z_CARD, 0, 0);
    pump(60);
    hover(Z_CARD, 2);
    shot("10_main_playing");
    shot_sz("11_main_small", (int)(780 * SCALE), (int)(640 * SCALE));
    shot_sz("12_main_large", (int)(1440 * SCALE), (int)(900 * SCALE));
    hover(Z_HDR_BTN, HB_VIZ); T += 700; ui_tick(UI, T);
    shot("13_tooltip");

    /* card menu, move to a new tab */
    click(Z_CARD, 3, 1);
    shot("14_card_menu");
    click(Z_MENU_ITEM, menu_item("Move to tab"), 0);
    shot("15_move_menu");
    click(Z_MENU_ITEM, menu_item("New tab"), 0);
    type("Evening");
    shot("16_new_tab_dialog");
    ui_key(UI, UK_ENTER, 0, 0);
    pump(2);
    shot("17_new_tab");
    printf("  tabs: %d, current '%s' with %d moods\n", UI->ntabs, UI->tabs[UI->tab].name, UI->tabs[UI->tab].n);
    click(Z_TAB, UI->tab, 1);
    shot("18_tab_menu");
    ui_key(UI, UK_ESC, 0, 0);

    /* ---------------- mood creator ---------------- */
    click(Z_TAB, 0, 0);
    click(Z_NEW_MOOD, 0, 0);
    pump(30);
    if (UI->view != VIEW_EDITOR) printf("  ! editor did not open\n");
    shot("20_editor_top");
    shot_sz("21_editor_large", (int)(1440 * SCALE), (int)(900 * SCALE));
    UI->focus = &UI->ed_name; UI->ed_name.all = 1;
    type("Sunday Morning");
    UI->focus = NULL;
    printf("  before toggles: drums %.2f arp %.2f\n", UI->ed.drums, UI->ed.arp);
    click(Z_ED_TOGGLE, 2, 0);   /* arp off */
    UI->ed_scroll = UI->ed_scroll_target = 420; pump(2);
    click(Z_ED_TOGGLE, 4, 0);   /* drums off */
    printf("  after toggles: drums %.2f arp %.2f\n", UI->ed.drums, UI->ed.arp);
    click(Z_DD_BOX, DD_ED_PROG, 0);
    shot("22_editor_dropdown");
    click(Z_DD_ITEM, 6, 0);     /* Dreamy */
    pump(20);
    shot("23_editor_scrolled");
    UI->ed_scroll = UI->ed_scroll_target = 0; pump(2);
    click(Z_COLOR, PK_MOOD, 0);
    shot("24_editor_color");
    click(Z_PICK_SWATCH, 3, 0);
    click(Z_PICK_BTN, 1, 0);
    UI->ed_scroll = UI->ed_scroll_target = 5000;
    pump(2);
    shot("25_editor_bottom");
    click(Z_ED_BTN, 3, 0);      /* save */
    pump(20);
    if (UI->view != VIEW_MAIN) printf("  ! editor did not close\n");
    printf("  saved custom mood '%s' (id %d) in tab '%s'\n", engine_mood_name(UI->mood), UI->mood, UI->tabs[UI->tab].name);
    shot("26_custom_mood_card");
    {
        int c = card_of(UI->mood);
        click(Z_CARD, c, 1);
        shot("27_custom_card_menu");
        ui_key(UI, UK_ESC, 0, 0);
    }
    /* reload from config: custom mood + layout survive */
    {
        Ui *again = ui_create(E, SCALE);
        int ids[64], n = engine_custom_list(ids, 64);
        printf("  custom moods after reload: %d; first tab has %d moods\n", n, again->tabs[0].n);
        UI = again;
        U = again;
        UI->tour_step = -1;
    }

    /* ---------------- focus timer ---------------- */
    click(Z_CARD, 0, 0);
    pump(10);
    click(Z_HDR_BTN, HB_TIMER, 0);
    pump(15);
    shot("30_timer_ready");
    click(Z_TM_BTN, 0, 0);
    pump(200);
    shot("31_timer_running");
    UI->drawer_scroll = UI->drawer_scroll_target = 500; pump(1);
    shot("32_timer_settings");
    UI->drawer_scroll = UI->drawer_scroll_target = 3000; pump(1);
    shot("33_timer_colors");
    click(Z_DRAWER_CLOSE, 0, 0);
    pump(15);
    shot("34_player_timer_pill");
    UI->tm_end = T + 100;   /* finish the focus session */
    pump(5);
    printf("  timer phase after finishing focus: %s (running %d)\n", timer_phase_name(UI->tm_phase), UI->tm_running);
    shot("35_break_toast");

    /* ---------------- visualizer ---------------- */
    choose_mood(find("Anime"));
    pump(120);
    click(Z_HDR_BTN, HB_VIZ, 0);
    pump(40);
    shot("40_viz_controls");
    click(Z_VIZ_BTN, 4, 0);
    pump(10);
    shot("41_viz_gallery");
    click(Z_VIZ_BTN, 8, 0);
    {   /* contact sheet of all effects */
        int cw = 420, ch = 262, cols = 4, rows = (NEFFECTS + cols - 1) / cols;
        cairo_surface_t *sheet = cairo_image_surface_create(CAIRO_FORMAT_RGB24, cols * cw, rows * (ch + 22));
        cairo_t *cr = cairo_create(sheet);
        cairo_set_source_rgb(cr, 0.1, 0.1, 0.12); cairo_paint(cr);
        for (i = 0; i < NEFFECTS; i++) {
            cairo_surface_t *s;
            char lab[64];
            UI->viz_effect = i;
            pump(25);
            hide_controls();
            s = render(840, 524);
            cairo_save(cr);
            cairo_translate(cr, (i % cols) * cw, (i / cols) * (ch + 22));
            cairo_scale(cr, 0.5, 0.5);
            cairo_set_source_surface(cr, s, 0, 0);
            cairo_paint(cr);
            cairo_restore(cr);
            snprintf(lab, sizeof(lab), "%d  %s", i + 1, viz_effect_name(i));
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(cr, 13);
            cairo_move_to(cr, (i % cols) * cw + 8, (i / cols) * (ch + 22) + ch + 16);
            cairo_show_text(cr, lab);
            cairo_surface_destroy(s);
        }
        cairo_surface_write_to_png(sheet, "out/ui/42_viz_all_effects.png");
        cairo_destroy(cr); cairo_surface_destroy(sheet);
    }
    UI->viz_effect = 20; UI->viz_color_mode = 2; pump(30); hide_controls();
    shot_sz("43_viz_retro_rainbow_full", (int)(1440 * SCALE), (int)(900 * SCALE));
    UI->viz_effect = 9; UI->viz_color_mode = 1; pump(30); hide_controls();
    shot("44_viz_note_rain_mood");
    ui_key(UI, 'F', 0, 0);
    printf("  fullscreen request: %d\n", full_on);
    ui_key(UI, UK_ESC, 0, 0);
    ui_key(UI, UK_ESC, 0, 0);
    printf("  after Esc Esc: view %d, fullscreen %d\n", UI->view, full_on);

    /* ---------------- mini player ---------------- */
    click(Z_HDR_BTN, HB_MINI, 0);
    pump(20);
    printf("  mini window requested: %d (%dx%d)\n", mini_on, mini_w, mini_h);
    shot_sz("50_mini", mini_w, mini_h);
    shot_sz("51_mini_narrow", (int)(360 * SCALE), (int)(110 * SCALE));
    printf("  mini drag area at (200,100): %d, on play: %d\n", ui_drag_area(UI, (int)(200 * SCALE), (int)(100 * SCALE)), ui_drag_area(UI, (int)(40 * SCALE), (int)(46 * SCALE)));
    clickw(Z_MINI_BTN, 3, 0, mini_w, mini_h);
    printf("  after expand: view %d mini %d\n", UI->view, mini_on);

    /* ---------------- settings, themes ---------------- */
    click(Z_HDR_BTN, HB_DONATE, 0);
    printf("  donate opened: %s\n", opened_url);
    shot_sz("59_header_support", (int)(1440 * SCALE), (int)(900 * SCALE));
    click(Z_HDR_BTN, HB_SETTINGS, 0);
    pump(15);
    UI->drawer_scroll = UI->drawer_scroll_target = 420; pump(1);
    shot("60_settings");
    UI->drawer_scroll = UI->drawer_scroll_target = 0; pump(1);
    has_tray = 0; shot("61_settings_no_tray"); has_tray = 1;
    UI->drawer_scroll = UI->drawer_scroll_target = 5000; pump(1); paint_only(W, H); pump(1);
    shot("61b_settings_about");
    click(Z_DRAWER_CLOSE, 0, 0); pump(15);
    UI->toast_until = 0;
    click(Z_HDR_BTN, HB_THEME, 0); pump(15);
    shot("62_theme_presets");
    UI->drawer_scroll = UI->drawer_scroll_target = 1350; pump(1);
    shot("63_theme_timer_colors");
    click(Z_DD_BOX, DD_FONT, 0);
    shot("64_font_dropdown");
    ui_key(UI, UK_ESC, 0, 0);
    UI->drawer_scroll = UI->drawer_scroll_target = 0; pump(1);
    click(Z_PRESET, 1, 0);   /* Daylight */
    click(Z_DRAWER_CLOSE, 0, 0); pump(15);
    shot("65_daylight_main");
    click(Z_NEW_MOOD, 0, 0); pump(10);
    shot("66_daylight_editor");
    ui_key(UI, UK_ESC, 0, 0);
    pump(5);
    if (UI->view != VIEW_MAIN) { shot("66b_discard"); click(Z_DLG_BTN, 1, 0); }
    click(Z_HDR_BTN, HB_THEME, 0); pump(15);
    click(Z_PRESET, 4, 0);   /* Sakura */
    click(Z_DRAWER_CLOSE, 0, 0); pump(15);
    click(Z_HDR_BTN, HB_VIZ, 0); UI->viz_effect = 1; UI->viz_color_mode = 0; pump(30); hide_controls();
    shot("67_sakura_viz_radial");
    set_view(VIEW_MAIN);

    /* lots of tabs -> More */
    for (i = 0; i < 6; i++) {
        char nm[32];
        snprintf(nm, sizeof(nm), "Playlist %d", i + 1);
        click(Z_TAB_ADD, 0, 0);
        type(nm);
        ui_key(UI, UK_ENTER, 0, 0);
    }
    pump(2);
    shot("70_many_tabs_more");
    click(Z_TAB_MORE, -1, 0);
    shot("71_more_dropdown");
    ui_key(UI, UK_ESC, 0, 0);
    printf("done\n");
    return 0;
}
