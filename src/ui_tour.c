/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_tour.c - the mini player and the first-run guided tour */
#include "ui_internal.h"

/* ------------------------------------------------------------------ */
/* Mini player                                                         */
/* ------------------------------------------------------------------ */
enum { MB_PLAY, MB_NEXT, MB_HEART, MB_EXPAND, MB_VIZ };

void mini_paint(void)
{
    EngineInfo in;
    char title[200], detail[160];
    float W = U->W, H = U->H, cy = 46, bx;
    int i;
    static const int ids[4] = {MB_HEART, MB_NEXT, MB_VIZ, MB_EXPAND};
    static const char *tips[4] = {"Save to Favorites", "Next: new chords and melody (N)", "Visualizer", "Back to the full window (Esc)"};
    engine_get_info(U->eng, &in);
    u_srect(0.5f, 0.5f, W - 1, H - 1, 0, 1, A(P.line, 255));

    u_circle(40, cy, 24, A(u_hot(Z_MINI_BTN, MB_PLAY) ? mix(P.accent, 0xFFFFFF, 0.15f) : P.accent, 255));
    draw_icon(U->playing ? ICN_PAUSE : ICN_PLAY, 40 + (U->playing ? 0 : 1.5f), cy, 18, A(P.on_acc, 255));
    u_zone_tip(16, cy - 24, 48, 48, Z_MINI_BTN, MB_PLAY, CUR_HAND, "Play / pause (Space)");

    bx = W - 12;
    for (i = 3; i >= 0; i--) {
        int ic = ids[i] == MB_HEART ? (chip_on(CH_SAVE) ? ICN_HEART_FILL : ICN_HEART) : ids[i] == MB_NEXT ? ICN_NEXT : ids[i] == MB_VIZ ? ICN_WAVE : ICN_EXPAND;
        int en = ids[i] != MB_NEXT || is_music_mix();
        bx -= 34;
        if (u_hot(Z_MINI_BTN, ids[i]) && en) u_rrect(bx, cy - 17, 34, 34, chip_r(34), A(P.hover, 255));
        draw_icon(ic, bx + 17, cy, 15, A(!en ? P.dim : (ids[i] == MB_HEART && chip_on(CH_SAVE)) ? P.accent : P.text, 255));
        if (en) u_zone_tip(bx, cy - 17, 34, 34, Z_MINI_BTN, ids[i], CUR_HAND, tips[i]);
        bx -= 2;
    }

    mix_title(U->mood, U->blend, U->blend2, title, sizeof(title));
    if (U->tm_running || U->tm_waiting) {
        char t[16];
        timer_format(t, sizeof(t));
        snprintf(detail, sizeof(detail), "%s %s%s", timer_phase_name(U->tm_phase), t, U->tm_running ? "" : " (paused)");
    } else if (!U->playing) snprintf(detail, sizeof(detail), U->started ? "Paused" : "Ready");
    else if (in.is_music) snprintf(detail, sizeof(detail), "%s %s \xc2\xb7 %d BPM", engine_key_name(in.key_pc), in.minor ? "minor" : "major", in.bpm);
    else snprintf(detail, sizeof(detail), "Background sounds");
    u_text(title, 76, cy - 22, bx - 80, 24, 15, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    u_text(detail, 76, cy + 2, bx - 80, 20, 12.5f, U->tm_running, (U->tm_running || U->tm_waiting) ? timer_color(U->tm_phase) : P.text2,
           CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    if (U->th.viz != 3 && H >= 100) paint_small_viz(16, cy + 32, W - 32, H - cy - 42);
}

int mini_click(Zone *z)
{
    switch (z->p) {
    case MB_PLAY: set_playing(!U->playing); break;
    case MB_NEXT: if (!U->playing) set_playing(1); else engine_next(U->eng); break;
    case MB_HEART: click_chip(CH_SAVE); break;
    case MB_EXPAND: set_view(U->mini_prev_view == VIEW_EDITOR ? VIEW_EDITOR : VIEW_MAIN); break;
    case MB_VIZ: set_view(VIEW_MAIN); set_view(VIEW_VIZ); break;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Guided tour                                                         */
/* ------------------------------------------------------------------ */
typedef struct { int zone, p; const char *title, *body; } Step;
static const Step STEPS[] = {
    {0, 0, "Welcome to Mood Music", "Every note you hear is composed and played live on your computer, so the music never repeats. Here's a one-minute tour of what you can do. You can skip it and replay it any time from Settings."},
    {Z_CARD, 0, "Pick a mood", "Click any card to start. Right-click a card to blend up to three moods together, move it to another tab or customize it."},
    {Z_TAB, -1, "Tabs", "Moods are grouped into tabs. Add your own with +, and right-click a tab to rename it, move it or delete it. Any mood can live in any tab."},
    {Z_NEW_MOOD, 0, "Make your own moods", "Build a mood from scratch: tempo, scale, chords, instruments, background sounds and color. You hear every change live, and you can save as many as you like."},
    {Z_PLAY, 0, "Play and pause", "Or press Space from anywhere in the app."},
    {Z_CHIP, -1, "Shape the music", "Save favorites, skip to fresh chords, lock the vibe, shuffle moods, and switch drums, bass, chords or melody on and off."},
    {Z_SLIDER, -1, "Fine-tune", "Volume, background sounds, energy and tempo. Double-click a slider to reset it."},
    {Z_HDR_BTN, HB_TIMER, "Focus timer", "Focus sessions and breaks with a gentle chime. During breaks the music can keep going, pause, or switch to something calm."},
    {Z_HDR_BTN, HB_VIZ, "Visualizer", "Switch into a full-screen light show that moves with the music. Pick from 21 effects and color styles."},
    {Z_HDR_BTN, HB_MINI, "Mini player", "Shrink to a small player that stays on top of your other windows."},
    {Z_HDR_BTN, -2, "Make it yours", "Theme lets you change every color, the font, the corners and add a background image. Settings has keyboard shortcuts, startup options and this tour."},
};
#define NSTEPS ((int)(sizeof(STEPS) / sizeof(STEPS[0])))

static int target_rect(const Step *s, float *x, float *y, float *w, float *h)
{
    int i, found = 0;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    if (!s->zone) return 0;
    for (i = 0; i < U->nz; i++) {
        Zone *z = &U->z[i];
        int match = z->id == s->zone && (s->p == -1 || z->p == s->p || (s->p == -2 && (z->p == HB_THEME || z->p == HB_SETTINGS)));
        if (s->zone == Z_TAB && (z->id == Z_TAB_ADD || z->id == Z_TAB_MORE)) match = 1;
        if (!match) continue;
        found = 1;
        if (z->x < x0) x0 = z->x;
        if (z->y < y0) y0 = z->y;
        if (z->x + z->w > x1) x1 = z->x + z->w;
        if (z->y + z->h > y1) y1 = z->y + z->h;
    }
    if (!found) return 0;
    *x = x0 - 6; *y = y0 - 6; *w = x1 - x0 + 12; *h = y1 - y0 + 12;
    return 1;
}

void tour_start(void)
{
    if (U->view != VIEW_MAIN) set_view(VIEW_MAIN);
    U->drawer = 0;
    U->drawer_target = 0;
    U->drawer_t = 0;
    U->tour_step = 0;
    plat_invalidate();
}

static void tour_end(void)
{
    U->tour_step = -1;
    U->tour_done = 1;
    save_settings();
    plat_invalidate();
}

void tour_paint(void)
{
    const Step *s = &STEPS[U->tour_step];
    float tx = 0, ty = 0, tw = 0, th = 0, cw = 440, ch, cx, cy, lines, bw;
    int has = target_rect(s, &tx, &ty, &tw, &th), last = U->tour_step == NSTEPS - 1;
    uint32_t shade = A(0x000000, 150);
    char counter[32];

    if (has) {
        u_rect(0, 0, U->W, ty, shade);
        u_rect(0, ty + th, U->W, U->H - ty - th, shade);
        u_rect(0, ty, tx, th, shade);
        u_rect(tx + tw, ty, U->W - tx - tw, th, shade);
        u_srect(tx, ty, tw, th, 10, 2.5f, A(P.accent, 255));
        u_srect(tx - 4, ty - 4, tw + 8, th + 8, 13, 2, A(P.accent, 70));
    } else u_rect(0, 0, U->W, U->H, shade);
    u_zone(0, 0, U->W, U->H, Z_TOUR_BACK, 0, CUR_ARROW);

    if (cw > U->W - 32) cw = U->W - 32;
    lines = ceilf(u_textw(s->body, 13.5f, 0) * 1.06f / (cw - 48));
    if (lines < 1) lines = 1;
    ch = 60 + lines * 20 * U->th.font_scale + 16 + 38 + 22;
    if (has) {
        cx = tx + tw / 2 - cw / 2;
        if (ty + th + 14 + ch < U->H - 12) cy = ty + th + 14;
        else if (ty - 14 - ch > 12) cy = ty - 14 - ch;
        else { cy = (U->H - ch) / 2; cx = tx + tw + 14 + cw < U->W ? tx + tw + 14 : tx - 14 - cw; }
    } else { cx = (U->W - cw) / 2; cy = (U->H - ch) / 2; }
    cx = clampf(cx, 16, U->W - 16 - cw);
    cy = clampf(cy, 12, U->H - 12 - ch);

    u_rrect(cx + 2, cy + 8, cw, ch, 16, A(0, 70));
    u_rrect(cx, cy, cw, ch, 16, A(mix(P.drawer, P.text, 0.03f), 255));
    u_srect(cx, cy, cw, ch, 16, 1, A(P.line, 255));
    u_zone(cx, cy, cw, ch, Z_BLOCK, 0, CUR_ARROW);
    snprintf(counter, sizeof(counter), "%d of %d", U->tour_step + 1, NSTEPS);
    if (U->tour_step == 0) draw_icon(ICN_SPARKLE, cx + 34, cy + 36, 20, A(P.accent, 255));
    u_text(counter, cx + 24, cy + 20, cw - 48, 20, 12, 1, P.accent, CV_RIGHT | CV_VCENTER);
    u_text(s->title, cx + 24 + (U->tour_step == 0 ? 26 : 0), cy + 22, cw - 120, 30, 18, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    u_text(s->body, cx + 24, cy + 60, cw - 48, lines * 20 + 8, 13.5f, 0, P.text2, CV_LEFT | CV_WRAP);
    {   /* progress dots */
        int i;
        float dx = cx + 26, dy = cy + ch - 41;
        for (i = 0; i < NSTEPS && cw > 420; i++) u_circle(dx + i * 11, dy, i == U->tour_step ? 3.5f : 2.5f, A(i == U->tour_step ? P.accent : P.track, 255));
    }
    bw = 92;
    button(cx + cw - 24 - bw, cy + ch - 60, bw, 38, last ? ICN_CHECK : 0, last ? "Finish" : U->tour_step == 0 ? "Start" : "Next", 1, 1, u_hot(Z_TOUR_BTN, 2), Z_TOUR_BTN, 2);
    if (U->tour_step > 0) button(cx + cw - 24 - 2 * bw - 8, cy + ch - 60, bw, 38, 0, "Back", 0, 1, u_hot(Z_TOUR_BTN, 1), Z_TOUR_BTN, 1);
    if (!last) {
        const char *sk = U->tour_step == 0 ? "Skip tour" : "Skip";
        float sw = u_textw(sk, 13, 1) + 16, sx = U->tour_step > 0 ? cx + cw - 24 - 2 * bw - 16 - sw : cx + cw - 24 - bw - 12 - sw;
        u_text(sk, sx, cy + ch - 60, sw, 38, 13, 1, u_hot(Z_TOUR_BTN, 0) ? P.text : P.text2, CV_CENTER | CV_VCENTER);
        u_zone(sx, cy + ch - 60, sw, 38, Z_TOUR_BTN, 0, CUR_HAND);
    }
}

int tour_click(Zone *z)
{
    if (z->id != Z_TOUR_BTN) return 1;
    if (z->p == 0) tour_end();
    else if (z->p == 1) { if (U->tour_step > 0) U->tour_step--; }
    else if (U->tour_step >= NSTEPS - 1) tour_end();
    else U->tour_step++;
    plat_invalidate();
    return 1;
}

int tour_key(int key)
{
    if (key == UK_ESC) tour_end();
    else if (key == UK_ENTER || key == UK_RIGHT || key == UK_SPACE) { if (U->tour_step >= NSTEPS - 1) tour_end(); else U->tour_step++; }
    else if (key == UK_LEFT || key == UK_BACK) { if (U->tour_step > 0) U->tour_step--; }
    plat_invalidate();
    return 1;
}
