/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_timer.c - focus timer (Pomodoro style): focus sessions, short and long breaks */
#include "ui_internal.h"

static const char *PHASE[3] = {"Focus", "Short break", "Long break"};

const char *timer_phase_name(int phase) { return PHASE[phase < 0 || phase > 2 ? 0 : phase]; }
uint32_t timer_color(int phase)
{
    uint32_t c = phase == 0 ? U->th.timer_focus : phase == 1 ? U->th.timer_short : U->th.timer_long;
    return readable(c);
}
static double phase_ms(int phase)
{
    int m = phase == 0 ? U->tm_focus_min : phase == 1 ? U->tm_short_min : U->tm_long_min;
    return m * 60000.0;
}
void timer_format(char *out, int n)
{
    int s = (int)((U->tm_left + 999) / 1000);
    if (s < 0) s = 0;
    if (s >= 3600) snprintf(out, n, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
    else snprintf(out, n, "%d:%02d", s / 60, s % 60);
}

void timer_load(void)
{
    U->tm_focus_min = plat_cfg_get_int("TmFocus", 25);
    U->tm_short_min = plat_cfg_get_int("TmShort", 5);
    U->tm_long_min = plat_cfg_get_int("TmLong", 15);
    U->tm_every = plat_cfg_get_int("TmEvery", 4);
    U->tm_auto_break = plat_cfg_get_int("TmAutoBreak", 1);
    U->tm_auto_focus = plat_cfg_get_int("TmAutoFocus", 0);
    U->tm_break_mode = plat_cfg_get_int("TmBreakMode", 0);
    U->tm_chime = plat_cfg_get_int("TmChime", 1);
    U->tm_today_day = plat_cfg_get_int("TmDay", 0);
    U->tm_today_ms = plat_cfg_get_int("TmTodaySec", 0) * 1000.0;
    if (U->tm_today_day != plat_today()) { U->tm_today_day = plat_today(); U->tm_today_ms = 0; }
    if (U->tm_focus_min < 1 || U->tm_focus_min > 180) U->tm_focus_min = 25;
    if (U->tm_short_min < 1 || U->tm_short_min > 60) U->tm_short_min = 5;
    if (U->tm_long_min < 1 || U->tm_long_min > 120) U->tm_long_min = 15;
    if (U->tm_every < 2 || U->tm_every > 12) U->tm_every = 4;
    U->tm_phase = 0;
    U->tm_left = phase_ms(0);
}

void timer_save(void)
{
    plat_cfg_set_int("TmFocus", U->tm_focus_min);
    plat_cfg_set_int("TmShort", U->tm_short_min);
    plat_cfg_set_int("TmLong", U->tm_long_min);
    plat_cfg_set_int("TmEvery", U->tm_every);
    plat_cfg_set_int("TmAutoBreak", U->tm_auto_break);
    plat_cfg_set_int("TmAutoFocus", U->tm_auto_focus);
    plat_cfg_set_int("TmBreakMode", U->tm_break_mode);
    plat_cfg_set_int("TmChime", U->tm_chime);
    plat_cfg_set_int("TmDay", U->tm_today_day);
    plat_cfg_set_int("TmTodaySec", (int)(U->tm_today_ms / 1000));
}

static int calm_mood(void)
{
    int i;
    for (i = 0; i < MOOD_COUNT; i++) if (!strcmp(engine_mood_name(i), "Calm")) return i;
    return 0;
}

/* music behaviour when a break starts / ends */
static void enter_break(void)
{
    if (U->tm_break_mode == 1) {
        U->tm_saved_playing = U->playing;
        U->tm_swapped = 1;
        if (U->playing) set_playing(0);
    } else if (U->tm_break_mode == 2) {
        U->tm_saved_mood = U->mood; U->tm_saved_blend = U->blend; U->tm_saved_blend2 = U->blend2; U->tm_saved_playing = U->playing;
        U->tm_swapped = 2;
        choose_mood(calm_mood());
    }
}
static void leave_break(void)
{
    if (U->tm_swapped == 1) { if (U->tm_saved_playing && !U->playing) set_playing(1); }
    else if (U->tm_swapped == 2) {
        if (engine_mood_valid(U->tm_saved_mood)) {
            choose_mood(U->tm_saved_mood);
            if (U->tm_saved_blend >= 0) set_blends(U->tm_saved_blend, U->tm_saved_blend2);
        }
        if (!U->tm_saved_playing) set_playing(0);
    }
    U->tm_swapped = 0;
}

static void go_phase(int phase, int run)
{
    int was = U->tm_phase;
    if (was != 0 && phase == 0) leave_break();
    if (was == 0 && phase != 0) enter_break();
    U->tm_phase = phase;
    U->tm_left = phase_ms(phase);
    U->tm_running = run;
    U->tm_waiting = !run;
    if (run) U->tm_end = U->now + U->tm_left;
}

void timer_start(void)
{
    if (U->tm_running) {   /* pause */
        U->tm_left = U->tm_end - U->now;
        U->tm_running = 0;
        U->tm_waiting = 1;
        return;
    }
    if (U->tm_left <= 0) U->tm_left = phase_ms(U->tm_phase);
    U->tm_end = U->now + U->tm_left;
    U->tm_running = 1;
    U->tm_waiting = 0;
    if (U->tm_phase == 0 && !U->playing) set_playing(1);
}

static void complete_phase(int skipped)
{
    int next, run;
    char msg[120];
    if (U->tm_phase == 0) {
        if (!skipped) U->tm_today_ms += phase_ms(0);
        U->tm_session++;
        next = (U->tm_session % U->tm_every == 0) ? 2 : 1;
        run = U->tm_auto_break;
        snprintf(msg, sizeof(msg), "%s. Time for a %s.", skipped ? "Focus skipped" : "Focus session done", next == 2 ? "long break" : "short break");
    } else {
        next = 0;
        run = U->tm_auto_focus;
        snprintf(msg, sizeof(msg), "Break's over. %s", run ? "Back to focus." : "Ready when you are.");
    }
    if (U->tm_chime && !skipped) engine_chime(U->eng, next == 0 ? 0 : next == 2 ? 2 : 1);
    go_phase(next, run);
    toast(msg);
    timer_save();
}

void timer_tick(void)
{
    if (plat_today() != U->tm_today_day) { U->tm_today_day = plat_today(); U->tm_today_ms = 0; }
    if (!U->tm_running) return;
    U->tm_left = U->tm_end - U->now;
    if (U->tm_left <= 0) complete_phase(0);
}

void timer_paint_pill(float right, float y, float h, float *w_out)
{
    char t[32], lab[64];
    uint32_t c = timer_color(U->tm_phase);
    float w, x;
    int hv = u_hot(Z_TIMER_PILL, 0);
    timer_format(t, sizeof(t));
    if (U->tm_running) snprintf(lab, sizeof(lab), "%s  %s", PHASE[U->tm_phase], t);
    else snprintf(lab, sizeof(lab), "%s %s", PHASE[U->tm_phase], U->tm_left < phase_ms(U->tm_phase) - 500 ? "paused" : "ready");
    w = u_textw(lab, 13, 1) + 44;
    x = right - w;
    u_rrect(x, y, w, h, h / 2, A(mix(P.surf, c, hv ? 0.3f : 0.2f), 255));
    u_srect(x, y, w, h, h / 2, 1.5f, A(c, 255));
    {   /* tiny progress ring */
        float frac = (float)(1.0 - U->tm_left / phase_ms(U->tm_phase));
        u_ring(x + 18, y + h / 2, 7, 2.5f, A(c, 70));
        if (frac > 0.002f) u_arc(x + 18, y + h / 2, 7, -1.5708f, -1.5708f + 6.2832f * frac, 2.5f, A(c, 255));
    }
    u_text(lab, x + 32, y, w - 38, h, 13, 1, P.text, CV_LEFT | CV_VCENTER);
    u_zone_tip(x, y, w, h, Z_TIMER_PILL, 0, CUR_HAND, "Open the focus timer");
    *w_out = w;
}

void timer_paint_drawer(float x, float y, float w)
{
    static const char *phases[3] = {"Focus", "Short break", "Long break"};
    static const char *modes[3] = {"Keep music", "Pause music", "Calm mood"};
    float y0 = y, cx = x + w / 2, cy, r = 92;
    uint32_t c = timer_color(U->tm_phase);
    char t[32], buf[96];
    int i;
    segmented(x, y, w, phases, 3, U->tm_phase, Z_TM_SEG, 0);
    y += 52;
    cy = y + r + 10;
    u_ring(cx, cy, r, 12, A(P.track, 255));
    {
        float frac = (float)(1.0 - U->tm_left / phase_ms(U->tm_phase));
        if (frac > 0.002f) u_arc(cx, cy, r, -1.5708f, -1.5708f + 6.2832f * clampf(frac, 0, 1), 12, A(c, 255));
        if (U->tm_running) {   /* soft glow on the moving end */
            float a = -1.5708f + 6.2832f * clampf(frac, 0, 1);
            u_circle(cx + cosf(a) * r, cy + sinf(a) * r, 9, A(c, 255));
            u_circle(cx + cosf(a) * r, cy + sinf(a) * r, 14, A(c, 50));
        }
    }
    timer_format(t, sizeof(t));
    u_text(t, cx - r, cy - 34, 2 * r, 52, 44, 1, P.text, CV_CENTER | CV_VCENTER);
    snprintf(buf, sizeof(buf), "%s \xc2\xb7 session %d of %d", PHASE[U->tm_phase], U->tm_session % U->tm_every + (U->tm_phase == 0 ? 1 : 0) == 0 ? U->tm_every : U->tm_session % U->tm_every + (U->tm_phase == 0 ? 1 : 0), U->tm_every);
    u_text(buf, cx - r, cy + 18, 2 * r, 22, 12.5f, 0, P.text2, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
    y = cy + r + 22;
    /* session dots */
    {
        float dx = cx - (U->tm_every - 1) * 9;
        for (i = 0; i < U->tm_every; i++) {
            int done = i < U->tm_session % U->tm_every;
            u_circle(dx + i * 18, y, 5, A(done ? timer_color(0) : P.track, 255));
        }
        y += 22;
    }
    {
        float bw = (w - 16) / 3;
        const char *main_lab = U->tm_running ? "Pause" : (U->tm_left < phase_ms(U->tm_phase) - 500 ? "Resume" : "Start");
        uint32_t keep = P.accent, keep_on = P.on_acc;
        P.accent = c; P.on_acc = on_color(c);
        button(x, y, bw, 40, U->tm_running ? ICN_PAUSE : ICN_PLAY, main_lab, 1, 1, u_hot(Z_TM_BTN, 0), Z_TM_BTN, 0);
        P.accent = keep; P.on_acc = keep_on;
        button(x + bw + 8, y, bw, 40, ICN_SKIP, "Skip", 0, 1, u_hot(Z_TM_BTN, 1), Z_TM_BTN, 1);
        button(x + 2 * (bw + 8), y, bw, 40, ICN_RESET, "Reset", 0, 1, u_hot(Z_TM_BTN, 2), Z_TM_BTN, 2);
        y += 54;
    }
    {
        int mins = (int)(U->tm_today_ms / 60000);
        if (mins >= 60) snprintf(buf, sizeof(buf), "Focused today: %d h %d min", mins / 60, mins % 60);
        else snprintf(buf, sizeof(buf), "Focused today: %d min", mins);
        u_text(buf, x, y, w, 20, 12.5f, 0, P.text2, CV_CENTER | CV_VCENTER);
        y += 36;
    }

    y = section("LENGTHS", x, y, w);
    snprintf(buf, sizeof(buf), "%d min", U->tm_focus_min);
    y = labelled_slider(x, y, w, "Focus", buf, (U->tm_focus_min - 5) / 85.0f, Z_TM_SLIDER, 0, NULL, NULL);
    snprintf(buf, sizeof(buf), "%d min", U->tm_short_min);
    y = labelled_slider(x, y, w, "Short break", buf, (U->tm_short_min - 1) / 29.0f, Z_TM_SLIDER, 1, NULL, NULL);
    snprintf(buf, sizeof(buf), "%d min", U->tm_long_min);
    y = labelled_slider(x, y, w, "Long break", buf, (U->tm_long_min - 5) / 55.0f, Z_TM_SLIDER, 2, NULL, NULL);
    snprintf(buf, sizeof(buf), "%d focus sessions", U->tm_every);
    y = labelled_slider(x, y, w, "Long break after", buf, (U->tm_every - 2) / 6.0f, Z_TM_SLIDER, 3, NULL, NULL);
    y += 6;

    y = section("BEHAVIOUR", x, y, w);
    y = toggle_row(x, y, w, "Start breaks automatically", "", U->tm_auto_break, Z_TM_TOGGLE, 0);
    y = toggle_row(x, y, w, "Start focus automatically", "", U->tm_auto_focus, Z_TM_TOGGLE, 1);
    y = toggle_row(x, y, w, "Play a chime", "A soft bell when a session or break ends, even if the music is paused.", U->tm_chime, Z_TM_TOGGLE, 2);
    u_text("During breaks", x, y, w, 18, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
    segmented(x, y + 22, w, modes, 3, U->tm_break_mode, Z_TM_SEG, 1);
    y += 74;

    y = section("COLORS", x, y, w);
    y = color_row(x, y, w, "Focus", U->th.timer_focus, 8, 0);
    y = color_row(x, y, w, "Short break", U->th.timer_short, 9, 0);
    y = color_row(x, y, w, "Long break", U->th.timer_long, 10, 0);
    U->drawer_content_h = y - y0 + 12;
}

int timer_click(Zone *z, float x, float y, int dbl)
{
    (void)x; (void)y; (void)dbl;
    switch (z->id) {
    case Z_TM_BTN:
        if (z->p == 0) timer_start();
        else if (z->p == 1) complete_phase(1);
        else { go_phase(0, 0); U->tm_session = 0; U->tm_waiting = 0; leave_break(); }
        break;
    case Z_TM_SEG:
        if (z->p / 16 == 0) go_phase(z->p % 16, 0);
        else U->tm_break_mode = z->p % 16;
        timer_save();
        break;
    case Z_TM_SLIDER:
        U->drag_id = z->id; U->drag_p = z->p;
        U->drag_x = z->x + 10; U->drag_w = z->w - 20;
        plat_capture(1);
        timer_drag(z->id, z->p, clampf((x - U->drag_x) / U->drag_w, 0, 1));
        break;
    case Z_TM_TOGGLE:
        if (z->p == 0) U->tm_auto_break = !U->tm_auto_break;
        else if (z->p == 1) U->tm_auto_focus = !U->tm_auto_focus;
        else U->tm_chime = !U->tm_chime;
        timer_save();
        break;
    }
    return 1;
}

void timer_drag(int id, int p, float v)
{
    (void)id;
    switch (p) {
    case 0: U->tm_focus_min = 5 + (int)(v * 17 + 0.5f) * 5; break;
    case 1: U->tm_short_min = 1 + (int)(v * 29 + 0.5f); break;
    case 2: U->tm_long_min = 5 + (int)(v * 11 + 0.5f) * 5; break;
    case 3: U->tm_every = 2 + (int)(v * 6 + 0.5f); break;
    }
    if (!U->tm_running && (p < 3)) {
        int ph = p == 0 ? 0 : p == 1 ? 1 : 2;
        if (ph == U->tm_phase) U->tm_left = phase_ms(ph);
    }
    plat_invalidate();
}
