/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui.c - the Mood Music interface: core, main screen, panels, menus, dialogs.
 *
 * Immediate-mode style: every paint rebuilds the list of interactive "zones";
 * input is matched against the zones of the last paint (top-most first).
 * Layout is done in logical units (96 dpi) and scaled by U->s on output.
 * Feature modules: ui_timer.c, ui_editor.c, ui_viz.c, ui_tour.c, ui_icons.c.
 */
#include "ui_internal.h"

Ui *U;
Pal P;

/* ------------------------------------------------------------------ */
/* Presets                                                             */
/* ------------------------------------------------------------------ */
static const Theme PRESETS[] = {
    { "Midnight",   0x14161C, 0x14161C, 0x1E2129, 0x262A34, 0xF1F3F6, 0x8B93A1, 0x7C9CFF, 0x2C303A, 0, 1, 0.55f, 0, "Segoe UI", 1.0f, "", 0.45f, 0.3f, 0, 1.0f, 0, 0, 0 },
    { "Daylight",   0xF5F6F8, 0xE6EAF1, 0xFFFFFF, 0xEEF1F6, 0x1C1F26, 0x5F6775, 0x3D6BFF, 0xD9DDE5, 1, 1, 0.55f, 0, "Segoe UI", 1.0f, "", 0.35f, 0.3f, 0, 1.0f, 0, 0, 0 },
    { "OLED Black", 0x000000, 0x000000, 0x0B0B0D, 0x17171B, 0xFFFFFF, 0x8A8A93, 0xFFFFFF, 0x26262B, 0, 1, 0.40f, 1, "Segoe UI", 1.0f, "", 0.5f, 0.3f, 1, 1.0f, 0, 0, 0 },
    { "Arctic",     0x2E3440, 0x3B4252, 0x3B4252, 0x434C5E, 0xECEFF4, 0xA3ACBE, 0x88C0D0, 0x4C566A, 1, 0, 0.50f, 0, "Segoe UI", 1.0f, "", 0.45f, 0.3f, 0, 1.0f, 0, 0, 0 },
    { "Sakura",     0xFFF3F6, 0xFCE1EA, 0xFFFFFF, 0xFFE9EF, 0x3A2330, 0x8A6B78, 0xE85D8C, 0xF3CFDB, 1, 0, 0.90f, 0, "Segoe UI", 1.0f, "", 0.3f, 0.3f, 2, 1.0f, 0xE85D8C, 0x5DB6A0, 0x8A7CE0 },
    { "Forest",     0x0F1F18, 0x1C3727, 0x1B2E24, 0x24392E, 0xE8F1EA, 0x93AE9C, 0x7BCB8B, 0x2B4436, 1, 0, 0.50f, 0, "Segoe UI", 1.0f, "", 0.45f, 0.3f, 0, 1.0f, 0xE8A75A, 0x7BCB8B, 0x6FB3D6 },
    { "Ocean",      0x07172A, 0x0E4266, 0x12304A, 0x1A3D5C, 0xE6F3FF, 0x8FB3CF, 0x3FC1E8, 0x1E4767, 2, 0, 0.60f, 2, "Segoe UI", 1.0f, "", 0.45f, 0.3f, 1, 1.0f, 0xFF8A65, 0x3FC1E8, 0x7C9CFF },
    { "Neon",       0x100822, 0x31093F, 0x1F1236, 0x2A1A48, 0xF6EEFF, 0xA992C9, 0xFF4FD8, 0x33204F, 2, 0, 0.45f, 2, "Bahnschrift", 1.0f, "", 0.45f, 0.3f, 0, 1.0f, 0xFF4FD8, 0x3FE0D0, 0xA66BFF },
    { "Sunset",     0x2B1430, 0x7A2E3A, 0x3A1D3A, 0x4A2546, 0xFFF1EA, 0xD7A9A6, 0xFF9A5A, 0x55304E, 2, 0, 0.70f, 2, "Segoe UI", 1.0f, "", 0.45f, 0.3f, 1, 1.0f, 0xFF9A5A, 0xF2C46D, 0xE36A8C },
    { "Coffee",     0x1E1612, 0x1E1612, 0x2A201A, 0x342820, 0xF3E9DF, 0xB39C88, 0xD9A066, 0x3D2F25, 0, 0, 0.45f, 0, "Georgia", 1.0f, "", 0.45f, 0.3f, 0, 1.0f, 0xD9A066, 0x9CB87A, 0xC98A6B },
    { "Lavender",   0xF4F1FB, 0xE6DEF7, 0xFFFFFF, 0xF1ECFB, 0x2A2340, 0x6E6590, 0x8A63D2, 0xDED6F0, 1, 0, 0.80f, 0, "Segoe UI", 1.0f, "", 0.3f, 0.3f, 1, 1.0f, 0x8A63D2, 0x4FB6A0, 0xD26392 },
    { "Anime Pop",  0xFFF4FA, 0xE3F1FF, 0xFFFFFF, 0xFFEFF7, 0x2B2140, 0x7A6B91, 0xFF5E8A, 0xF2DDEA, 2, 0, 1.00f, 0, "Segoe UI", 1.0f, "", 0.3f, 0.3f, 2, 1.0f, 0xFF5E8A, 0x37B6E6, 0x9B6BFF },
    { "Terminal",   0x050A06, 0x050A06, 0x0B140D, 0x112014, 0x5CFF85, 0x2FA552, 0x5CFF85, 0x173A20, 0, 0, 0.00f, 1, "Consolas", 1.0f, "", 0.5f, 0.3f, 1, 1.0f, 0x5CFF85, 0x5CD6FF, 0xFFD15C },
    { "High Contrast", 0x000000, 0x000000, 0x000000, 0x1A1A1A, 0xFFFFFF, 0xFFE600, 0xFFE600, 0x8C8C8C, 0, 0, 0.20f, 1, "Segoe UI", 1.1f, "", 0.6f, 0.3f, 0, 1.0f, 0xFFE600, 0x00FFFF, 0xFF66FF },
};
#define NPRESETS ((int)(sizeof(PRESETS) / sizeof(PRESETS[0])))

static const char *FONT_CHOICES[] = {
    "Segoe UI", "Segoe UI Variable Display", "Bahnschrift", "Calibri", "Candara", "Corbel", "Trebuchet MS", "Verdana",
    "Tahoma", "Georgia", "Cambria", "Palatino Linotype", "Consolas", "Cascadia Code", "Segoe Print", "Ink Free",
    "Comic Sans MS", "Gabriola", "Franklin Gothic Medium",
    /* common on Linux */
    "Noto Sans", "DejaVu Sans", "Ubuntu", "Cantarell", "Liberation Serif", "DejaVu Sans Mono"};

static const char *COLOR_NAMES[NTHEME_COLORS] = {"Background", "Gradient end", "Cards", "Card hover", "Text", "Secondary text",
                                                 "Accent", "Slider track", "Focus color", "Short break color", "Long break color"};
static const uint32_t SWATCHES[12] = {0xFF5E8A, 0xFF9A5A, 0xF5C84C, 0x7BCB8B, 0x3FC1E8, 0x7C9CFF, 0xA67CE0,
                                      0xFFFFFF, 0xC9CED8, 0x6B7280, 0x1E2129, 0x000000};
static const char *DEFAULT_TABS[4] = {"Study", "Genres", "World", "Sounds only"};

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */
uint32_t A(uint32_t rgb, int a) { if (a < 0) a = 0; if (a > 255) a = 255; return ((uint32_t)a << 24) | (rgb & 0xFFFFFF); }
uint32_t mix(uint32_t a, uint32_t b, float t)
{
    int r, g, bl;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t + 0.5f);
    g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t + 0.5f);
    bl = (int)((a & 255) * (1 - t) + (b & 255) * t + 0.5f);
    return (uint32_t)((r << 16) | (g << 8) | bl);
}
float lum(uint32_t c) { return (0.2126f * ((c >> 16) & 255) + 0.7152f * ((c >> 8) & 255) + 0.0722f * (c & 255)) / 255.0f; }
uint32_t on_color(uint32_t bg) { return lum(bg) > 0.6f ? 0x15171D : 0xFFFFFF; }
float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
float ease(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
uint32_t readable(uint32_t c) { return fabsf(lum(c) - lum(U->th.bg)) < 0.22f ? mix(c, U->th.text, 0.45f) : c; }

void hsv_to_rgb(float h, float s, float v, uint32_t *out)
{
    float r, g, b, f, p, q, t;
    int i;
    h = fmodf(h, 1.0f) * 6.0f;
    if (h < 0) h += 6.0f;
    i = (int)h;
    f = h - i;
    p = v * (1 - s); q = v * (1 - s * f); t = v * (1 - s * (1 - f));
    switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
    *out = ((uint32_t)(r * 255 + .5f) << 16) | ((uint32_t)(g * 255 + .5f) << 8) | (uint32_t)(b * 255 + .5f);
}
void rgb_to_hsv(uint32_t c, float *h, float *s, float *v)
{
    float r = ((c >> 16) & 255) / 255.0f, g = ((c >> 8) & 255) / 255.0f, b = (c & 255) / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
    *v = mx;
    *s = mx > 0 ? d / mx : 0;
    if (d <= 0) { *h = U ? U->pk_h : 0; return; }
    if (mx == r) *h = fmodf((g - b) / d, 6.0f) / 6.0f;
    else if (mx == g) *h = ((b - r) / d + 2) / 6.0f;
    else *h = ((r - g) / d + 4) / 6.0f;
    if (*h < 0) *h += 1;
}
void hexstr(uint32_t c, char *out) { sprintf(out, "#%06X", (unsigned)(c & 0xFFFFFF)); }
static int parse_hex(const char *s, uint32_t *out)
{
    unsigned v;
    int n = 0;
    while (*s == ' ' || *s == '#') s++;
    if (sscanf(s, "%x%n", &v, &n) != 1) return 0;
    if (n == 6) { *out = v & 0xFFFFFF; return 1; }
    if (n == 3) { *out = ((v >> 8 & 15) * 17) << 16 | ((v >> 4 & 15) * 17) << 8 | ((v & 15) * 17); return 1; }
    return 0;
}

static uint32_t *theme_slot(Theme *th, int t)
{
    switch (t) {
    case 0: return &th->bg; case 1: return &th->bg2; case 2: return &th->surface; case 3: return &th->hover;
    case 4: return &th->text; case 5: return &th->text2; case 6: return &th->accent; case 7: return &th->track;
    case 8: return &th->timer_focus; case 9: return &th->timer_short; default: return &th->timer_long;
    }
}
static uint32_t *picker_ptr(int t)
{
    if (t == PK_MOOD) return &U->ed.color;
    if (t == PK_VIZ) return &U->viz_color;
    return theme_slot(&U->th, t);
}
static const char *picker_name(int t) { return t < NTHEME_COLORS ? COLOR_NAMES[t] : t == PK_MOOD ? "Mood color" : "Visualizer color"; }

void u8cpy(char *dst, int n, const char *src)
{
    int len = (int)strlen(src);
    if (n <= 0) return;
    if (len >= n) {
        len = n - 1;
        while (len > 0 && ((unsigned char)src[len] & 0xC0) == 0x80) len--;   /* don't split a character */
    }
    memmove(dst, src, len);
    dst[len] = 0;
}

char *cfg_get_alloc(const char *key)
{
    int n = plat_cfg_str_len(key);
    char *buf;
    if (n <= 0) return NULL;
    buf = (char *)malloc(n + 16);
    if (!buf) return NULL;
    if (!plat_cfg_get_str(key, buf, n + 16)) { free(buf); return NULL; }
    return buf;
}

int *custom_ids(int *n)
{
    int cnt = engine_custom_list(NULL, 0);
    int *ids = (int *)malloc(sizeof(int) * (cnt + 1));
    *n = ids ? engine_custom_list(ids, cnt) : 0;
    if (*n > cnt) *n = cnt;
    return ids;
}

void toast(const char *msg)
{
    snprintf(U->toast, sizeof(U->toast), "%s", msg);
    U->toast_until = U->now + 2400;
    plat_invalidate();
}

/* ------------------------------------------------------------------ */
/* Theme storage                                                       */
/* ------------------------------------------------------------------ */
static void fix_theme(Theme *t)
{
    if (!t->timer_focus && !t->timer_short && !t->timer_long) {
        t->timer_focus = 0xFF7A59;
        t->timer_short = 0x4FC6A8;
        t->timer_long = 0x7C9CFF;
    }
    if (t->font_scale < 0.85f) t->font_scale = 1.0f;
    if (t->opacity < 0.7f) t->opacity = 1.0f;
}

static void theme_to_text(const Theme *t, char *out, int n)
{
    char c[NTHEME_COLORS][8];
    int i;
    for (i = 0; i < NTHEME_COLORS; i++) hexstr(*theme_slot((Theme *)t, i), c[i]);
    snprintf(out, n,
             "mood-music-theme=1\nname=%s\nbackground=%s\nbackground2=%s\nbackground_style=%d\ncards=%s\ncard_hover=%s\n"
             "text=%s\ntext2=%s\naccent=%s\ntrack=%s\ntimer_focus=%s\ntimer_short=%s\ntimer_long=%s\naccent_per_mood=%d\n"
             "corner_radius=%.2f\ncard_style=%d\nfont=%s\nfont_scale=%.2f\nimage=%s\nimage_dim=%.2f\nimage_blur=%.2f\n"
             "visualizer=%d\nopacity=%.2f\n",
             t->name, c[0], c[1], t->bg_style, c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10], t->per_mood, t->radius,
             t->card_style, t->font, t->font_scale, t->image, t->dim, t->blur, t->viz, t->opacity);
}

static int theme_from_text(const char *txt, Theme *t)
{
    const char *p = txt;
    int seen = 0;
    *t = PRESETS[0];
    t->timer_focus = t->timer_short = t->timer_long = 0;
    while (*p) {
        char line[700], *eq, *val;
        int l = 0;
        while (*p && *p != '\n' && l < (int)sizeof(line) - 1) { if (*p != '\r') line[l++] = *p; p++; }
        line[l] = 0;
        if (*p == '\n') p++;
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        val = eq + 1;
#define HEX(k, f) else if (!strcmp(line, k)) { parse_hex(val, &t->f); seen++; }
        if (!strcmp(line, "name")) { snprintf(t->name, sizeof(t->name), "%s", val); seen++; }
        HEX("background", bg) HEX("background2", bg2) HEX("cards", surface) HEX("card_hover", hover)
        HEX("text", text) HEX("text2", text2) HEX("accent", accent) HEX("track", track)
        HEX("timer_focus", timer_focus) HEX("timer_short", timer_short) HEX("timer_long", timer_long)
        else if (!strcmp(line, "background_style")) t->bg_style = abs(atoi(val)) % 3;
        else if (!strcmp(line, "accent_per_mood")) t->per_mood = atoi(val) != 0;
        else if (!strcmp(line, "corner_radius")) t->radius = clampf((float)atof(val), 0, 1);
        else if (!strcmp(line, "card_style")) t->card_style = abs(atoi(val)) % 3;
        else if (!strcmp(line, "font")) snprintf(t->font, sizeof(t->font), "%s", val);
        else if (!strcmp(line, "font_scale")) t->font_scale = clampf((float)atof(val), 0.85f, 1.3f);
        else if (!strcmp(line, "image")) snprintf(t->image, sizeof(t->image), "%s", val);
        else if (!strcmp(line, "image_dim")) t->dim = clampf((float)atof(val), 0, 1);
        else if (!strcmp(line, "image_blur")) t->blur = clampf((float)atof(val), 0, 1);
        else if (!strcmp(line, "visualizer")) t->viz = atoi(val) & 3;
        else if (!strcmp(line, "opacity")) t->opacity = clampf((float)atof(val), 0.7f, 1.0f);
#undef HEX
    }
    fix_theme(t);
    return seen >= 3;
}

static void save_mine(void)
{
    static char all[MAX_MINE * 1500];
    char one[1500];
    int i;
    all[0] = 0;
    for (i = 0; i < U->nmine; i++) {
        theme_to_text(&U->mine[i], one, sizeof(one));
        strcat(all, one);
        strcat(all, "%%\n");
    }
    plat_cfg_set_str("MyThemes", all);
}

static void load_mine(void)
{
    static char all[MAX_MINE * 1500];
    char *p, *q;
    U->nmine = 0;
    if (!plat_cfg_get_str("MyThemes", all, sizeof(all))) return;
    p = all;
    while (*p && U->nmine < MAX_MINE) {
        q = strstr(p, "%%\n");
        if (q) *q = 0;
        if (theme_from_text(p, &U->mine[U->nmine])) U->nmine++;
        if (!q) break;
        p = q + 3;
    }
}

static void theme_changed(void)
{
    char txt[1500];
    if (U->drag_id) {   /* mid-drag: show it now, save once on release (no disk/registry write per mouse message) */
        plat_window_style_changed();
        plat_invalidate();
        return;
    }
    theme_to_text(&U->th, txt, sizeof(txt));
    plat_cfg_set_str("Theme", txt);
    plat_window_style_changed();
    plat_invalidate();
}

static void apply_theme(const Theme *t)
{
    char keep_image[520];
    float keep_dim = U->th.dim, keep_blur = U->th.blur;
    int had_image = U->th.image[0] != 0;
    snprintf(keep_image, sizeof(keep_image), "%s", U->th.image);
    U->th = *t;
    fix_theme(&U->th);
    if (!t->image[0] && had_image) {   /* presets don't carry a picture: keep the user's background image */
        snprintf(U->th.image, sizeof(U->th.image), "%s", keep_image);
        U->th.dim = keep_dim;
        U->th.blur = keep_blur;
    }
    theme_changed();
}

/* ------------------------------------------------------------------ */
/* Tabs layout                                                         */
/* ------------------------------------------------------------------ */
int mood_tab(int mood)
{
    int t, i;
    for (t = 0; t < U->ntabs; t++)
        for (i = 0; i < U->tabs[t].n; i++) if (U->tabs[t].ids[i] == mood) return t;
    return -1;
}
void tab_remove_mood(int mood)
{
    int t, i;
    for (t = 0; t < U->ntabs; t++)
        for (i = 0; i < U->tabs[t].n; i++)
            if (U->tabs[t].ids[i] == mood) {
                memmove(&U->tabs[t].ids[i], &U->tabs[t].ids[i + 1], sizeof(int) * (U->tabs[t].n - i - 1));
                U->tabs[t].n--;
                i--;
            }
}
void tab_add_mood(int tab, int mood)
{
    TabDef *t;
    if (tab < 0 || tab >= U->ntabs) tab = 0;
    t = &U->tabs[tab];
    if (t->n < TAB_MOODS) t->ids[t->n++] = mood;
}

void save_layout(void)
{
    int t, i, len = 0, cap = 64;
    char *buf;
    for (t = 0; t < U->ntabs; t++) cap += 64 + U->tabs[t].n * 12;   /* room for every id: never truncated */
    buf = (char *)malloc(cap);
    if (!buf) return;
    buf[0] = 0;
    for (t = 0; t < U->ntabs; t++) {
        len += snprintf(buf + len, cap - len, "%s\t%d\t", U->tabs[t].name, U->tabs[t].builtin);
        for (i = 0; i < U->tabs[t].n; i++) len += snprintf(buf + len, cap - len, "%d,", U->tabs[t].ids[i]);
        len += snprintf(buf + len, cap - len, "\n");
    }
    plat_cfg_set_str("LayoutV1", buf);
    free(buf);
}

static void load_layout(void)
{
    char *buf = cfg_get_alloc("LayoutV1");
    int t, i, *ids, n;
    U->ntabs = 0;
    if (buf) {
        char *p = buf;
        while (*p && U->ntabs < MAX_TABS) {
            char *nl = strchr(p, '\n'), *t1, *t2;
            TabDef *td = &U->tabs[U->ntabs];
            if (nl) *nl = 0;
            t1 = strchr(p, '\t');
            if (t1) {
                *t1 = 0;
                t2 = strchr(t1 + 1, '\t');
                u8cpy(td->name, sizeof(td->name), p);
                td->builtin = atoi(t1 + 1);
                td->n = 0;
                if (t2) {
                    char *q = t2 + 1;
                    while (*q) {
                        int id = atoi(q);
                        if (engine_mood_valid(id) && mood_tab(id) < 0 && td->n < TAB_MOODS) {
                            int dup = 0, k;
                            for (k = 0; k < td->n; k++) if (td->ids[k] == id) dup = 1;
                            if (!dup) td->ids[td->n++] = id;
                        }
                        while (*q && *q != ',') q++;
                        if (*q) q++;
                    }
                }
                U->ntabs++;
            }
            if (!nl) break;
            p = nl + 1;
        }
    }
    /* make sure the four standard tabs exist */
    if (U->ntabs == 0) {
        for (t = 0; t < 4; t++) { snprintf(U->tabs[t].name, sizeof(U->tabs[t].name), "%s", DEFAULT_TABS[t]); U->tabs[t].builtin = 1; U->tabs[t].n = 0; }
        U->ntabs = 4;
    }
    /* every mood must live somewhere: built-ins go to their usual tab, custom moods to the first tab */
    for (i = 0; i < MOOD_COUNT; i++) {
        if (mood_tab(i) >= 0) continue;
        {
            int cat = engine_mood_category(i), dst = -1;
            for (t = 0; t < U->ntabs; t++) if (U->tabs[t].builtin && !strcmp(U->tabs[t].name, DEFAULT_TABS[cat])) dst = t;
            if (dst < 0) dst = cat < U->ntabs ? cat : 0;
            tab_add_mood(dst, i);
        }
    }
    free(buf);
    ids = custom_ids(&n);
    for (i = 0; i < n; i++) if (ids[i] != U->ed_preview && mood_tab(ids[i]) < 0) tab_add_mood(0, ids[i]);
    free(ids);
}

/* ------------------------------------------------------------------ */
/* Custom moods storage                                                */
/* ------------------------------------------------------------------ */
void save_custom_moods(void)
{
    int n, *ids = custom_ids(&n), i, len = 0, cap = 1 << 16;
    char *buf = (char *)malloc(cap), one[4096];
    MoodDef d;
    if (!buf || !ids) { free(buf); free(ids); return; }   /* out of memory: keep what's already saved */
    buf[0] = 0;
    for (i = 0; i < n; i++) {
        int need;
        if (ids[i] == U->ed_preview) continue;
        if (!engine_get_def(ids[i], &d)) continue;
        engine_def_to_text(&d, one, sizeof(one));
        need = (int)strlen(one) + 32;
        if (len + need >= cap) {
            char *nb = (char *)realloc(buf, cap * 2 + need);
            if (!nb) { free(buf); free(ids); return; }
            buf = nb;
            cap = cap * 2 + need;
        }
        len += sprintf(buf + len, "id=%d\n%s%%%%\n", ids[i], one);
    }
    plat_cfg_set_str("CustomMoodsV1", buf);
    free(buf);
    free(ids);
}

static void load_custom_moods(void)
{
    char *buf = cfg_get_alloc("CustomMoodsV1"), *p, *q;
    if (!buf) return;
    p = buf;
    while (*p) {
        MoodDef d;
        int id = 0;
        q = strstr(p, "%%\n");
        if (q) *q = 0;
        if (!strncmp(p, "id=", 3)) id = atoi(p + 3);
        if (id >= CUSTOM_BASE && engine_def_from_text(p, &d)) engine_custom_save(id, &d);
        if (!q) break;
        p = q + 3;
    }
    free(buf);
}

/* ------------------------------------------------------------------ */
/* Music actions                                                       */
/* ------------------------------------------------------------------ */
int is_music_mix(void)
{
    return engine_mood_is_music(U->mood) || (U->blend >= 0 && engine_mood_is_music(U->blend)) ||
           (U->blend2 >= 0 && engine_mood_is_music(U->blend2));
}
static int has_ambience_mix(void)
{
    return engine_mood_has_ambience(U->mood) || (U->blend >= 0 && engine_mood_has_ambience(U->blend)) ||
           (U->blend2 >= 0 && engine_mood_has_ambience(U->blend2));
}
static int in_mix(int m) { return m == U->mood || m == U->blend || m == U->blend2; }
uint32_t mood_accent(int mood) { return readable(engine_mood_color(mood)); }

void mix_title(int a, int b, int c, char *out, int n)
{
    snprintf(out, n, "%s%s%s%s%s", engine_mood_name(a), b >= 0 ? " + " : "", b >= 0 ? engine_mood_name(b) : "",
             c >= 0 ? " + " : "", c >= 0 ? engine_mood_name(c) : "");
}

void save_settings(void)
{
    char fav[1024] = "", one[64];
    int i;
    plat_cfg_set_int("MoodV3", U->mood);
    plat_cfg_set_int("Volume", (int)(U->slider[SL_VOL] * 100 + .5f));
    plat_cfg_set_int("Ambience", (int)(U->slider[SL_AMB] * 100 + .5f));
    plat_cfg_set_int("Energy", (int)(U->slider[SL_ENERGY] * 100 + .5f));
    plat_cfg_set_int("Tempo", (int)(U->slider[SL_TEMPO] * 100 + .5f));
    plat_cfg_set_int("TabV2", U->tab);
    plat_cfg_set_int("Parts", U->parts);
    plat_cfg_set_int("Lock", U->lock);
    plat_cfg_set_int("Shuffle", U->shuffle);
    plat_cfg_set_int("Daytime", U->daytime);
    plat_cfg_set_int("Songs", U->songs);
    plat_cfg_set_int("MinToTray", U->min_tray);
    plat_cfg_set_int("CloseToTray", U->close_tray);
    plat_cfg_set_int("AutoPlay", U->autoplay);
    plat_cfg_set_int("TourDone", U->tour_done);
    for (i = 0; i < U->nfavs; i++) {
        Fav *f = &U->favs[i];
        snprintf(one, sizeof(one), "%d,%d,%d,%d,%d,%d;", f->mood, f->blend, f->blend2, f->key, f->bpm, f->prog);
        strcat(fav, one);
    }
    plat_cfg_set_str("FavoritesV3", fav);
}
void ui_save(Ui *u) { U = u; save_settings(); save_layout(); timer_save(); viz_save(); }

static void schedule_shuffle(void) { U->next_shuffle = U->now + 600000.0 + (rand() % 600001); }

void set_playing(int p)
{
    U->playing = p;
    if (p) U->started = 1;
    engine_set_playing(U->eng, p);
    plat_invalidate();
}

void choose_mood(int m)
{
    if (!engine_mood_valid(m)) return;
    if (m == U->mood && U->blend < 0 && U->blend2 < 0 && U->playing) return;
    U->mood = m;
    U->blend = U->blend2 = -1;
    engine_set_mood(U->eng, m);
    if (!U->playing) set_playing(1);
    if (U->shuffle) schedule_shuffle();
    save_settings();
    plat_invalidate();
}

void set_blends(int b1, int b2)
{
    if (b1 == U->mood) b1 = -1;
    if (b2 == U->mood || b2 == b1) b2 = -1;
    if (b1 < 0) { b1 = b2; b2 = -1; }
    U->blend = b1;
    U->blend2 = b2;
    engine_set_blends(U->eng, b1, b2);
    if (!U->playing) set_playing(1);
    plat_invalidate();
}

static void apply_slider(int i)
{
    float v = U->slider[i];
    switch (i) {
    case SL_VOL: engine_set_volume(U->eng, v); break;
    case SL_AMB: engine_set_ambience(U->eng, v); break;
    case SL_ENERGY: engine_set_energy(U->eng, v); break;
    default: engine_set_tempo(U->eng, 0.85f + 0.3f * v); break;
    }
}
static void set_slider(int i, float v)
{
    v = clampf(v, 0, 1);
    if ((i == SL_ENERGY || i == SL_TEMPO) && fabsf(v - 0.5f) < 0.025f) v = 0.5f;
    U->slider[i] = v;
    apply_slider(i);
    plat_invalidate();
}

static int fav_index_of_current(void)
{
    EngineInfo in;
    int i;
    if (!U->playing) return -1;
    engine_get_info(U->eng, &in);
    for (i = 0; i < U->nfavs; i++) {
        Fav *f = &U->favs[i];
        if (f->mood == U->mood && f->blend == U->blend && f->blend2 == U->blend2 &&
            (!is_music_mix() || (f->key == in.key_root && f->bpm == in.base_bpm)))
            return i;
    }
    return -1;
}
static void toggle_favorite(void)
{
    EngineInfo in;
    int i = fav_index_of_current();
    if (!U->playing) { toast("Start the music first, then save it"); return; }
    if (i >= 0) {
        memmove(&U->favs[i], &U->favs[i + 1], sizeof(Fav) * (U->nfavs - i - 1));
        U->nfavs--;
        toast("Removed from Favorites");
    } else {
        Fav f;
        engine_get_info(U->eng, &in);
        f.mood = U->mood; f.blend = U->blend; f.blend2 = U->blend2;
        f.key = in.key_root; f.bpm = in.base_bpm; f.prog = in.prog;
        if (U->nfavs == MAX_FAVS) { memmove(&U->favs[0], &U->favs[1], sizeof(Fav) * (MAX_FAVS - 1)); U->nfavs--; }
        U->favs[U->nfavs++] = f;
        toast("Saved to Favorites");
    }
    save_settings();
}
static void play_favorite(int i)
{
    Fav *f;
    if (i < 0 || i >= U->nfavs) return;
    f = &U->favs[i];
    U->mood = f->mood; U->blend = f->blend; U->blend2 = f->blend2;
    engine_play_vibe(U->eng, f->mood, f->blend, f->blend2, f->key, f->bpm, f->prog);
    if (!U->playing) set_playing(1);
    save_settings();
}
static void remove_favorite(int i)
{
    if (i < 0 || i >= U->nfavs) return;
    memmove(&U->favs[i], &U->favs[i + 1], sizeof(Fav) * (U->nfavs - i - 1));
    U->nfavs--;
    save_settings();
    plat_invalidate();
}

static void update_daytime(void)
{
    int h;
    if (!U->daytime) { engine_set_daytime(U->eng, 1, 0, 1); U->day_label = ""; return; }
    h = plat_local_hour();
    if (h >= 5 && h < 11) { engine_set_daytime(U->eng, 1.1f, 0.08f, 1.0f); U->day_label = "Morning"; }
    else if (h >= 11 && h < 17) { engine_set_daytime(U->eng, 1.0f, 0.0f, 1.0f); U->day_label = "Daytime"; }
    else if (h >= 17 && h < 21) { engine_set_daytime(U->eng, 0.85f, -0.1f, 0.96f); U->day_label = "Evening"; }
    else { engine_set_daytime(U->eng, 0.7f, -0.22f, 0.92f); U->day_label = "Night"; }
}

static void shuffle_now(void)
{
    int t = mood_tab(U->mood), i, c[TAB_MOODS], n = 0;
    if (t < 0) t = 0;
    for (i = 0; i < U->tabs[t].n; i++) if (U->tabs[t].ids[i] != U->mood) c[n++] = U->tabs[t].ids[i];
    if (n) choose_mood(c[rand() % n]);
}

static int chip_enabled(int c) { return !((c >= CH_DRUMS || c == CH_LOCK || c == CH_SONGS) && !is_music_mix()); }
int chip_on(int c)
{
    switch (c) {
    case CH_SAVE: return fav_index_of_current() >= 0;
    case CH_NEXT: return 0;
    case CH_LOCK: return U->lock;
    case CH_SHUFFLE: return U->shuffle;
    case CH_DAY: return U->daytime;
    case CH_SONGS: return U->songs;
    default: return (U->parts >> (c - CH_DRUMS)) & 1;
    }
}
void click_chip(int c)
{
    if (!chip_enabled(c)) return;
    switch (c) {
    case CH_SAVE: toggle_favorite(); break;
    case CH_NEXT: if (!U->playing) set_playing(1); else engine_next(U->eng); break;
    case CH_LOCK: U->lock = !U->lock; engine_set_lock(U->eng, U->lock); toast(U->lock ? "Vibe locked: key and chords stay" : "Vibe unlocked"); break;
    case CH_SHUFFLE: U->shuffle = !U->shuffle; if (U->shuffle) schedule_shuffle(); toast(U->shuffle ? "Shuffle on: a new mood every 10 to 20 minutes" : "Shuffle off"); break;
    case CH_DAY: U->daytime = !U->daytime; update_daytime(); break;
    case CH_SONGS: U->songs = !U->songs; engine_set_songs(U->eng, U->songs); break;
    default: U->parts ^= 1 << (c - CH_DRUMS); engine_set_parts(U->eng, U->parts); break;
    }
    save_settings();
    plat_invalidate();
}

static void fill_tab_cards(void)
{
    int i;
    U->ncards = 0;
    if (U->tab >= U->ntabs) { for (i = 0; i < U->nfavs; i++) U->tab_cards[U->ncards++] = i; return; }
    for (i = 0; i < U->tabs[U->tab].n; i++) U->tab_cards[U->ncards++] = U->tabs[U->tab].ids[i];
}

static void delete_custom_mood(int id)
{
    int i;
    if (!engine_mood_is_custom(id)) return;
    tab_remove_mood(id);
    for (i = 0; i < U->nfavs; i++)
        if (U->favs[i].mood == id || U->favs[i].blend == id || U->favs[i].blend2 == id) { remove_favorite(i); i--; }
    if (U->blend == id || U->blend2 == id) set_blends(U->blend == id ? U->blend2 : U->blend, -1);
    if (U->mood == id) { U->mood = 0; engine_set_mood(U->eng, 0); }
    engine_custom_delete(id);
    engine_refresh(U->eng);
    save_custom_moods();
    save_layout();
    save_settings();
    toast("Mood deleted");
}

/* ------------------------------------------------------------------ */
/* Text fields                                                         */
/* ------------------------------------------------------------------ */
void field_set(Field *f, const char *s)
{
    snprintf(f->buf, sizeof(f->buf), "%s", s);
    f->len = (int)strlen(f->buf);
    f->caret = f->len;
    f->all = 1;
}
static void field_insert(Field *f, const char *s)
{
    int n = (int)strlen(s);
    if (f->all) { f->len = 0; f->caret = 0; f->buf[0] = 0; f->all = 0; }
    if (f->len + n >= (int)sizeof(f->buf) - 1) return;
    memmove(f->buf + f->caret + n, f->buf + f->caret, f->len - f->caret + 1);
    memcpy(f->buf + f->caret, s, n);
    f->len += n;
    f->caret += n;
}
static int utf8_prev(const char *s, int i) { do { i--; } while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80); return i < 0 ? 0 : i; }
static int utf8_next(const char *s, int i, int len) { do { i++; } while (i < len && ((unsigned char)s[i] & 0xC0) == 0x80); return i > len ? len : i; }

static int field_key(Field *f, int key, int ctrl)
{
    if (ctrl && key == 'A') { f->all = 1; return 1; }
    if (ctrl && key == 'C') { plat_clipboard_set(f->buf); return 1; }
    if (ctrl && key == 'V') {
        char clip[96];
        int i, j = 0;
        if (plat_clipboard_get(clip, sizeof(clip))) {
            for (i = 0; clip[i]; i++) if ((unsigned char)clip[i] >= 32) clip[j++] = clip[i];
            clip[j] = 0;
            field_insert(f, clip);
        }
        return 1;
    }
    switch (key) {
    case UK_BACK:
        if (f->all) { f->len = f->caret = 0; f->buf[0] = 0; f->all = 0; return 1; }
        if (f->caret > 0) { int p = utf8_prev(f->buf, f->caret); memmove(f->buf + p, f->buf + f->caret, f->len - f->caret + 1); f->len -= f->caret - p; f->caret = p; }
        return 1;
    case UK_DEL:
        if (f->all) { f->len = f->caret = 0; f->buf[0] = 0; f->all = 0; return 1; }
        if (f->caret < f->len) { int q = utf8_next(f->buf, f->caret, f->len); memmove(f->buf + f->caret, f->buf + q, f->len - q + 1); f->len -= q - f->caret; }
        return 1;
    case UK_LEFT: f->all = 0; if (f->caret > 0) f->caret = utf8_prev(f->buf, f->caret); return 1;
    case UK_RIGHT: f->all = 0; if (f->caret < f->len) f->caret = utf8_next(f->buf, f->caret, f->len); return 1;
    case UK_HOME: f->all = 0; f->caret = 0; return 1;
    case UK_END: f->all = 0; f->caret = f->len; return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Drawing wrappers                                                    */
/* ------------------------------------------------------------------ */
void u_rect(float x, float y, float w, float h, uint32_t c) { cv_fill_rect(U->c, SC(x), SC(y), SC(w), SC(h), c); }
void u_rrect(float x, float y, float w, float h, float r, uint32_t c) { cv_fill_round(U->c, SC(x), SC(y), SC(w), SC(h), SC(r), c); }
void u_srect(float x, float y, float w, float h, float r, float lw, uint32_t c) { cv_stroke_round(U->c, SC(x), SC(y), SC(w), SC(h), SC(r), SC(lw), c); }
void u_circle(float x, float y, float r, uint32_t c) { cv_fill_circle(U->c, SC(x), SC(y), SC(r), c); }
static uint32_t opaque(uint32_t c) { return (c >> 24) ? c : (c | 0xFF000000u); }
void u_text(const char *s, float x, float y, float w, float h, float px, int bold, uint32_t c, int flags)
{
    cv_text(U->c, s, SC(x), SC(y), SC(w), SC(h), U->th.font, SC(px * U->th.font_scale), bold, opaque(c), flags);
}
void u_text_font(const char *s, const char *font, float x, float y, float w, float h, float px, int bold, uint32_t c, int flags)
{
    cv_text(U->c, s, SC(x), SC(y), SC(w), SC(h), font, SC(px), bold, opaque(c), flags);
}
float u_textw(const char *s, float px, int bold) { return cv_text_width(U->c, s, U->th.font, SC(px * U->th.font_scale), bold) / U->s; }
void u_icon(int icon, float x, float y, float w, float h, float px, uint32_t c) { draw_icon(icon, x + w / 2, y + h / 2, px, opaque(c)); }

static float zclip[8][4];
static int nzclip;
void u_clip(float x, float y, float w, float h)
{
    cv_clip(U->c, SC(x), SC(y), SC(w), SC(h));
    if (nzclip > 0) {
        float *p = zclip[nzclip - 1], x2 = x + w, y2 = y + h;
        if (x < p[0]) x = p[0];
        if (y < p[1]) y = p[1];
        if (x2 > p[0] + p[2]) x2 = p[0] + p[2];
        if (y2 > p[1] + p[3]) y2 = p[1] + p[3];
        w = x2 - x; h = y2 - y;
    }
    if (nzclip < 8) { zclip[nzclip][0] = x; zclip[nzclip][1] = y; zclip[nzclip][2] = w; zclip[nzclip][3] = h; nzclip++; }
}
void u_unclip(void) { cv_unclip(U->c); if (nzclip > 0) nzclip--; }

void u_zone_tip(float x, float y, float w, float h, int id, int p, int cur, const char *tip)
{
    Zone *z;
    if (U->nz >= MAX_ZONES) return;
    if (nzclip > 0) {
        float *c = zclip[nzclip - 1], x2 = x + w, y2 = y + h;
        if (x < c[0]) x = c[0];
        if (y < c[1]) y = c[1];
        if (x2 > c[0] + c[2]) x2 = c[0] + c[2];
        if (y2 > c[1] + c[3]) y2 = c[1] + c[3];
        w = x2 - x; h = y2 - y;
        if (w <= 0 || h <= 0) return;
    }
    z = &U->z[U->nz++];
    z->x = x; z->y = y; z->w = w; z->h = h; z->id = id; z->p = p; z->cur = cur; z->tip = tip;
}
void u_zone(float x, float y, float w, float h, int id, int p, int cur) { u_zone_tip(x, y, w, h, id, p, cur, NULL); }
int u_hot(int id, int p) { return U->hot_id == id && U->hot_p == p; }
int u_find_zone(int id, int p, float *x, float *y, float *w, float *h)
{
    int i;
    for (i = U->nz - 1; i >= 0; i--)
        if (U->z[i].id == id && (p < 0 || U->z[i].p == p)) { *x = U->z[i].x; *y = U->z[i].y; *w = U->z[i].w; *h = U->z[i].h; return 1; }
    return 0;
}

static void make_palette(void)
{
    Theme *t = &U->th;
    uint32_t acc = t->per_mood ? engine_mood_color(U->mood) : t->accent;
    P.bg = t->bg;
    P.bg2 = t->bg_style ? t->bg2 : t->bg;
    P.surf = t->surface;
    P.hover = t->hover;
    P.text = t->text;
    P.text2 = t->text2;
    P.dim = mix(t->text2, t->bg, 0.45f);
    P.track = t->track;
    P.dark = lum(t->bg) < 0.5f;
    if (fabsf(lum(acc) - lum(t->bg)) < 0.22f) acc = mix(acc, t->text, 0.45f);
    P.accent = acc;
    P.on_acc = on_color(acc);
    P.line = mix(t->bg, t->text, P.dark ? 0.10f : 0.12f);
    P.drawer = t->card_style == 2 ? mix(t->surface, t->bg, 0.25f) : mix(t->surface, t->bg, P.dark ? 0.15f : 0.0f);
    P.rad = 3 + 19 * t->radius;
}

/* ------------------------------------------------------------------ */
/* Components                                                          */
/* ------------------------------------------------------------------ */
float chip_r(float h) { float r = 3 + 26 * U->th.radius; return r > h / 2 ? h / 2 : r; }

void surface(float x, float y, float w, float h, float r, int hovered, int selected, uint32_t sel_col)
{
    switch (U->th.card_style) {
    case 1:
        if (selected) u_rrect(x, y, w, h, r, A(sel_col, 34));
        else if (hovered) u_rrect(x, y, w, h, r, A(P.hover, 170));
        u_srect(x, y, w, h, r, selected ? 2.0f : 1.0f, selected ? A(sel_col, 255) : A(P.line, 255));
        break;
    case 2:
        u_rrect(x, y, w, h, r, A(selected ? mix(P.surf, sel_col, 0.22f) : hovered ? P.hover : P.surf, selected ? 190 : 150));
        u_srect(x, y, w, h, r, selected ? 2.0f : 1.0f, selected ? A(sel_col, 255) : A(P.text, 24));
        break;
    default:
        u_rrect(x, y, w, h, r, A(selected ? mix(P.surf, sel_col, 0.16f) : hovered ? P.hover : P.surf, 255));
        if (selected) u_srect(x, y, w, h, r, 2.0f, A(sel_col, 255));
        break;
    }
}

void button(float x, float y, float w, float h, int ic, const char *label, int primary, int enabled, int hovered, int id, int p)
{
    uint32_t bgc = primary ? P.accent : (hovered && enabled ? P.hover : P.surf);
    uint32_t fg = primary ? P.on_acc : (enabled ? P.text : P.dim);
    float r = chip_r(h), tw = label && label[0] ? u_textw(label, 13, 1) : 0, iw = ic ? (tw > 0 ? 22 : 16) : 0, cx;
    if (primary && !enabled) { bgc = mix(P.accent, P.surf, 0.6f); fg = mix(P.on_acc, P.surf, 0.4f); }
    if (primary && hovered && enabled) bgc = mix(bgc, 0xFFFFFF, 0.12f);
    if (U->th.card_style == 1 && !primary) { if (hovered && enabled) u_rrect(x, y, w, h, r, A(P.hover, 200)); u_srect(x, y, w, h, r, 1, A(P.line, 255)); }
    else if (U->th.card_style == 2 && !primary) { u_rrect(x, y, w, h, r, A(bgc, 170)); u_srect(x, y, w, h, r, 1, A(P.text, 24)); }
    else u_rrect(x, y, w, h, r, A(bgc, 255));
    cx = x + (w - tw - iw) / 2;
    if (ic) draw_icon(ic, cx + 8, y + h / 2, 14, A(fg, 255));
    if (tw > 0) u_text(label, cx + iw, y, tw + 4, h, 13, 1, fg, CV_LEFT | CV_VCENTER);
    if (enabled) u_zone(x, y, w, h, id, p, CUR_HAND);
}

void slider_draw(float x, float y, float w, float v, int centered, int enabled, int active)
{
    float cy = y + 12, kx = x + v * w;
    u_rrect(x, cy - 3, w, 6, 3, A(P.track, 255));
    if (!enabled) return;
    if (centered) {
        float mx = x + w / 2;
        u_rrect(mx - 1, cy - 6, 2, 12, 1, A(P.dim, 255));
        if (fabsf(kx - mx) > 2) u_rrect(kx < mx ? kx : mx, cy - 3, fabsf(kx - mx), 6, 3, A(P.accent, 255));
    } else if (kx - x > 4) u_rrect(x, cy - 3, kx - x, 6, 3, A(P.accent, 255));
    u_circle(kx, cy, active ? 10 : 8, A(0xFFFFFF, 255));
    if (!P.dark) u_srect(kx - (active ? 10 : 8), cy - (active ? 10 : 8), active ? 20 : 16, active ? 20 : 16, 10, 1, A(P.line, 255));
}

void toggle_draw(float x, float y, int on, int hovered)
{
    u_rrect(x, y, 44, 24, 12, A(on ? P.accent : (hovered ? mix(P.track, P.text, 0.1f) : P.track), 255));
    u_circle(on ? x + 32 : x + 12, y + 12, 8, A(on ? P.on_acc : (P.dark ? 0xDADDE3 : 0xFFFFFF), 255));
}

void segmented(float x, float y, float w, const char **opts, int n, int sel, int zid, int seg_id)
{
    float h = 34, ow = (w - 6) / n, r = chip_r(h);
    int i;
    u_rrect(x, y, w, h, r, A(P.track, P.dark ? 150 : 255));
    for (i = 0; i < n; i++) {
        float ox = x + 3 + i * ow;
        int hv = u_hot(zid, seg_id * 16 + i);
        if (i == sel) u_rrect(ox, y + 3, ow, h - 6, r - 2 > 2 ? r - 2 : 2, A(P.accent, 255));
        else if (hv) u_rrect(ox, y + 3, ow, h - 6, r - 2 > 2 ? r - 2 : 2, A(P.hover, 200));
        u_text(opts[i], ox + 2, y, ow - 4, h, 12.5f, i == sel, i == sel ? P.on_acc : P.text, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
        u_zone(ox, y, ow, h, zid, seg_id * 16 + i, CUR_HAND);
    }
}

void field_draw(Field *f, float x, float y, float w, float h, int fid)
{
    int focused = U->focus == f;
    float tx = x + 12, cw, r = chip_r(h) > 8 ? 8 : chip_r(h);
    char pre[96];
    u_rrect(x, y, w, h, r, A(P.dark ? mix(P.bg, P.surf, 0.5f) : 0xFFFFFF, 255));
    u_srect(x, y, w, h, r, focused ? 2 : 1, A(focused ? P.accent : P.line, 255));
    u_clip(x + 4, y, w - 8, h);
    if (focused && f->all && f->len) u_rrect(tx - 2, y + 7, u_textw(f->buf, 14, 0) + 4, h - 14, 3, A(P.accent, 90));
    u_text(f->buf, tx, y, w - 24, h, 14, 0, P.text, CV_LEFT | CV_VCENTER);
    if (focused && fmodf(U->caret_t, 1.0f) < 0.6f) {
        memcpy(pre, f->buf, f->caret);
        pre[f->caret] = 0;
        cw = u_textw(pre, 14, 0);
        u_rect(tx + cw, y + 8, 1.5f, h - 16, A(P.text, 255));
    }
    u_unclip();
    u_zone(x, y, w, h, Z_FIELD, fid, CUR_IBEAM);
}

void dropdown_box(float x, float y, float w, float h, const char *value, int owner, const char *font)
{
    int hv = u_hot(Z_DD_BOX, owner);
    surface(x, y, w, h, chip_r(h) > 10 ? 10 : chip_r(h), hv, 0, P.accent);
    if (font) u_text_font(value, font, x + 14, y, w - 50, h, 15, 0, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    else u_text(value, x + 14, y, w - 50, h, 13.5f, 0, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    draw_icon(ICN_DOWN, x + w - 20, y + h / 2, 12, A(P.text2, 255));
    u_zone(x, y, w, h, Z_DD_BOX, owner, CUR_HAND);
    if (U->dd_open && U->dd_owner == owner) { U->dd_x = x; U->dd_y = y + h + 4; U->dd_w = w; }
}

float section(const char *title, float x, float y, float w)
{
    u_text(title, x, y, w, 20, 11.5f, 1, P.text2, CV_LEFT | CV_VCENTER);
    return y + 28;
}

float labelled_slider(float x, float y, float w, const char *label, const char *value, float v, int zid, int p, const char *lo, const char *hi)
{
    int active = U->drag_id == zid && U->drag_p == p;
    u_text(label, x, y, w * 0.6f, 20, 13, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    if (value) u_text(value, x + w * 0.6f, y, w * 0.4f, 20, 12.5f, 0, P.text2, CV_RIGHT | CV_VCENTER);
    slider_draw(x, y + 24, w, clampf(v, 0, 1), 0, 1, active);
    if (lo) { u_text(lo, x, y + 50, w / 2, 14, 11, 0, P.dim, CV_LEFT); u_text(hi, x + w / 2, y + 50, w / 2, 14, 11, 0, P.dim, CV_RIGHT); }
    u_zone(x - 10, y + 20, w + 20, 32, zid, p, CUR_HAND);
    return y + (lo ? 72 : 58);
}

float toggle_row(float x, float y, float w, const char *title, const char *sub, int on, int zid, int id)
{
    int hv = u_hot(zid, id);
    u_text(title, x, y, w - 60, 22, 14, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    if (sub && sub[0]) u_text(sub, x, y + 22, w - 64, 36, 12, 0, P.text2, CV_LEFT | CV_WRAP);
    toggle_draw(x + w - 44, y + 6, on, hv);
    u_zone(x - 8, y - 4, w + 16, sub && sub[0] ? 60 : 34, zid, id, CUR_HAND);
    return y + (sub && sub[0] ? 66 : 40);
}

float color_row(float x, float y, float w, const char *label, uint32_t c, int slot, int dimmed)
{
    char buf[16];
    int hv = u_hot(Z_COLOR, slot);
    if (hv) u_rrect(x - 8, y - 2, w + 16, 42, 8, A(P.hover, 200));
    u_circle(x + 15, y + 19, 14, A(c, 255));
    u_srect(x + 1, y + 5, 28, 28, 14, 1, A(P.text, 50));
    u_text(label, x + 42, y, w - 150, 38, 13.5f, 0, dimmed ? P.text2 : P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    hexstr(c, buf);
    u_text(buf, x + w - 110, y, 86, 38, 12.5f, 0, P.text2, CV_RIGHT | CV_VCENTER);
    draw_icon(ICN_RIGHT, x + w - 10, y + 19, 10, A(P.text2, 255));
    u_zone(x - 8, y - 2, w + 16, 42, Z_COLOR, slot, CUR_HAND);
    return y + 44;
}

/* ------------------------------------------------------------------ */
/* Background, header, tabs, grid, player                              */
/* ------------------------------------------------------------------ */
static void paint_background(void)
{
    Theme *t = &U->th;
    if (t->image[0] && strcmp(t->image, U->bgimg_path)) {
        if (U->bgimg) cv_image_free(U->bgimg);
        U->bgimg = cv_image_load(t->image);
        snprintf(U->bgimg_path, sizeof(U->bgimg_path), "%s", t->image);
    } else if (!t->image[0] && U->bgimg) {
        cv_image_free(U->bgimg);
        U->bgimg = NULL;
        U->bgimg_path[0] = 0;
    }
    if (U->bgimg) {
        cv_draw_image_cover(U->c, U->bgimg, 0, 0, SC(U->W), SC(U->H), t->blur);
        cv_fill_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(t->bg, (int)(t->dim * 255)));
    } else if (t->bg_style) cv_gradient_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(t->bg, 255), A(t->bg2, 255), t->bg_style == 2);
    else cv_fill_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(t->bg, 255));
}

static float margin(void) { return U->W >= 900 ? 28 : 20; }

static void paint_header(void)
{
    static const int icons[6] = {ICN_COFFEE, ICN_TIMER, ICN_WAVE, ICN_MINI, ICN_PALETTE, ICN_GEAR};
    static const char *labels[6] = {"Support", "Timer", "Visualizer", "Mini", "Theme", "Settings"};
    static const char *tips[6] = {"Support Mood Music on Ko-fi", "Focus timer", "Visualizer mode", "Mini player (always on top)", "Customize the theme", "Settings"};
    static const int ids[6] = {HB_DONATE, HB_TIMER, HB_VIZ, HB_MINI, HB_THEME, HB_SETTINGS};
    float M = margin(), x = U->W - M, wl[6];
    int i, labels_for = U->W >= 1380 ? 6 : U->W >= 1000 ? 2 : 0;
    for (i = 5; i >= 0; i--) {
        int show = i >= 6 - labels_for;
        wl[i] = show ? u_textw(labels[i], 13, 1) + 50 : 40;
        x -= wl[i];
        {
            int hv = u_hot(Z_HDR_BTN, ids[i]), active = (ids[i] == HB_TIMER && (U->tm_running || U->tm_waiting));
            uint32_t fg = active ? timer_color(U->tm_phase) : ids[i] == HB_DONATE ? readable(0xFF5E5B) : P.text;
            surface(x, 20, wl[i], 40, chip_r(40), hv, 0, P.accent);
            if (show) {
                draw_icon(icons[i], x + 22, 40, 15, A(fg, 255));
                u_text(labels[i], x + 36, 20, wl[i] - 40, 40, 13, 1, P.text, CV_LEFT | CV_VCENTER);
            } else draw_icon(icons[i], x + 20, 40, 16, A(fg, 255));
            u_zone_tip(x, 20, wl[i], 40, Z_HDR_BTN, ids[i], CUR_HAND, tips[i]);
        }
        x -= 8;
    }
    u_text("Mood Music", M, 16, x - M - 10, 36, 26, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    u_text("Pick a mood. Right-click a card to blend, move or customize it.", M, 50, x - M - 10, 22, 13.5f, 0, P.text2,
           CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
}

static void paint_tabs(void)
{
    float M = margin(), x = M, right, nmw, plus_w = 34, more_w = 0;
    int i, n = U->ntabs + 1, last_visible = n - 1;
    float widths[MAX_TABS + 1];
    const char *name;
    /* new mood button on the right */
    nmw = u_textw("New mood", 13, 1) + 50;
    right = U->W - M - nmw - 12;
    {
        int hv = u_hot(Z_NEW_MOOD, 0);
        surface(U->W - M - nmw, 86, nmw, 36, chip_r(36), hv, 0, P.accent);
        draw_icon(ICN_SPARKLE, U->W - M - nmw + 22, 104, 14, A(P.accent, 255));
        u_text("New mood", U->W - M - nmw + 36, 86, nmw - 40, 36, 13, 1, P.text, CV_LEFT | CV_VCENTER);
        u_zone_tip(U->W - M - nmw, 86, nmw, 36, Z_NEW_MOOD, 0, CUR_HAND, "Create your own mood");
    }
    for (i = 0; i < n; i++) {
        name = i < U->ntabs ? U->tabs[i].name : "Favorites";
        widths[i] = u_textw(name, 15, 1) + 8;
    }
    /* how many fit? leave room for "+" and possibly "More" */
    {
        float total = 0;
        for (i = 0; i < n; i++) total += widths[i] + 26;
        if (x + total + plus_w > right) {
            more_w = u_textw("More", 15, 1) + 34;
            total = 0;
            for (i = 0; i < n; i++) {
                if (x + total + widths[i] + 26 + more_w + plus_w > right) break;
                total += widths[i] + 26;
            }
            last_visible = i - 1;
        }
    }
    for (i = 0; i <= last_visible; i++) {
        int sel = i == U->tab;
        name = i < U->ntabs ? U->tabs[i].name : "Favorites";
        u_text(name, x + 4, 88, widths[i], 32, 15, 1, sel ? P.text : (u_hot(Z_TAB, i) ? mix(P.text2, P.text, 0.5f) : P.text2), CV_LEFT | CV_VCENTER);
        if (sel) u_rrect(x + 4, 120, widths[i] - 8, 3, 1.5f, A(P.accent, 255));
        u_zone(x, 88, widths[i] + 8, 36, Z_TAB, i, CUR_HAND);
        x += widths[i] + 26;
    }
    if (last_visible < n - 1) {
        int sel = U->tab > last_visible;
        char lab[48];
        snprintf(lab, sizeof(lab), "%s", sel ? (U->tab < U->ntabs ? U->tabs[U->tab].name : "Favorites") : "More");
        more_w = u_textw(lab, 15, 1) + 30;
        u_text(lab, x + 4, 88, more_w, 32, 15, 1, sel ? P.text : P.text2, CV_LEFT | CV_VCENTER);
        draw_icon(ICN_DOWN, x + more_w - 4, 104, 10, A(P.text2, 255));
        if (sel) u_rrect(x + 4, 120, more_w - 16, 3, 1.5f, A(P.accent, 255));
        u_zone(x, 88, more_w + 8, 36, Z_TAB_MORE, last_visible + 1, CUR_HAND);
        U->tab_more_x = x;
        x += more_w + 18;
    }
    {
        int hv = u_hot(Z_TAB_ADD, 0);
        if (hv) u_rrect(x, 91, 30, 30, 15, A(P.hover, 255));
        draw_icon(ICN_ADD, x + 15, 106, 12, A(P.text2, 255));
        u_zone_tip(x, 91, 30, 30, Z_TAB_ADD, 0, CUR_HAND, "Add a tab");
    }
}

static void paint_card(int i, float x, float y, float w, float h)
{
    char name[160], desc[160];
    int m, sel, partner, hv = u_hot(Z_CARD, i), k, dots[3], nd = 0, fav = U->tab >= U->ntabs;
    float r = P.rad;
    if (fav) {
        Fav *f = &U->favs[U->tab_cards[i]];
        m = f->mood;
        mix_title(f->mood, f->blend, f->blend2, name, sizeof(name));
        dots[nd++] = f->mood;
        if (f->blend >= 0) dots[nd++] = f->blend;
        if (f->blend2 >= 0) dots[nd++] = f->blend2;
        if (engine_mood_is_music(f->mood) || (f->blend >= 0 && engine_mood_is_music(f->blend)))
            snprintf(desc, sizeof(desc), "%s \xc2\xb7 %d BPM", engine_key_name(f->key % 12), f->bpm);
        else snprintf(desc, sizeof(desc), "Background sounds");
        sel = 0; partner = 0;
    } else {
        m = U->tab_cards[i];
        snprintf(name, sizeof(name), "%s", engine_mood_name(m));
        snprintf(desc, sizeof(desc), "%s", engine_mood_desc(m));
        dots[nd++] = m;
        sel = m == U->mood;
        partner = m == U->blend || m == U->blend2;
    }
    {
        uint32_t mc = mood_accent(m);
        surface(x, y, w, h, r, hv, sel, U->th.per_mood ? mc : P.accent);
        if (partner) u_srect(x, y, w, h, r, 1.5f, A(mc, 220));
    }
    for (k = 0; k < nd; k++) u_circle(x + 20 + k * 12, y + 20, 5, A(engine_mood_color(dots[k]), 255));
    if (!fav && engine_mood_is_custom(m)) draw_icon(ICN_SPARKLE, x + 20 + nd * 12 + 4, y + 20, 10, A(P.text2, 255));
    if (partner) {
        u_rrect(x + w - 30, y + 10, 20, 20, 10, A(engine_mood_color(m), 255));
        draw_icon(ICN_ADD, x + w - 20, y + 20, 10, A(on_color(engine_mood_color(m)), 255));
    } else if (i < 10) {
        char num[4];
        snprintf(num, sizeof(num), "%d", (i + 1) % 10);
        u_text(num, x + w - 34, y + 10, 22, 20, 12, 0, P.dim, CV_RIGHT | CV_VCENTER);
    }
    u_text(name, x + 14, y + 30, w - 24, 24, 16, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    u_text(desc, x + 14, y + 55, w - 24, h - 58, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP | CV_ELLIPSIS);
    u_zone(x, y, w, h, Z_CARD, i, CUR_HAND);
}

static void paint_grid(float top, float bottom)
{
    float M = margin(), gw = U->W - 2 * M, gap = 12, ch = clampf(92 + (U->W - 980) * 0.03f, 92, 108), cw;
    float minw = clampf(170 + (U->W - 980) * 0.08f, 170, 220), content, view = bottom - top;
    int cols = (int)((gw + gap) / (minw + gap)), i, rows;
    if (cols < 1) cols = 1;
    cw = (gw - (cols - 1) * gap) / cols;
    fill_tab_cards();
    rows = (U->ncards + cols - 1) / cols;
    content = rows * (ch + gap) - gap + 4;
    U->grid_max = content > view ? content - view : 0;
    U->grid_scroll_target = clampf(U->grid_scroll_target, 0, U->grid_max);
    U->grid_scroll = clampf(U->grid_scroll, 0, U->grid_max);
    u_zone(M - 8, top, gw + 16, view, Z_GRID, 0, CUR_ARROW);
    u_clip(M - 6, top - 4, gw + 12, view + 8);
    for (i = 0; i < U->ncards; i++) {
        float x = M + (i % cols) * (cw + gap), y = top + 2 + (i / cols) * (ch + gap) - U->grid_scroll;
        if (y + ch < top - 4 || y > bottom + 4) continue;
        paint_card(i, x, y, cw, ch);
    }
    u_unclip();
    if (U->ncards == 0) {
        const char *msg = U->tab >= U->ntabs ? "No favorites yet. While something you like is playing, press Save and it will appear here."
                                            : "This tab is empty. Right-click any mood and choose Move to tab, or create a new mood.";
        u_text(msg, M, top + 10, gw, 44, 14, 0, P.text2, CV_LEFT | CV_WRAP);
        if (U->tab < U->ntabs) button(M, top + 60, 150, 38, ICN_SPARKLE, "New mood", 1, 1, u_hot(Z_NEW_MOOD, 1), Z_NEW_MOOD, 1);
    }
    if (U->grid_max > 0) {
        float th = view * view / content, ty = top + (view - th) * (U->grid_scroll / U->grid_max);
        u_rrect(U->W - M / 2 - 3, ty, 4, th, 2, A(P.text2, 90));
        if (U->grid_scroll > 1) cv_gradient_rect(U->c, SC(M - 6), SC(top - 4), SC(gw + 12), SC(14), A(P.bg, 200), A(P.bg, 0), 0);
        if (U->grid_scroll < U->grid_max - 1) cv_gradient_rect(U->c, SC(M - 6), SC(bottom - 10), SC(gw + 12), SC(14), A(P.bg2, 0), A(P.bg2, 200), 0);
    }
}

static const char *CHIP_LABEL[NCHIPS] = {"Save", "Next", "Lock vibe", "Shuffle", "Time of day", "Songs", "Drums", "Bass", "Chords", "Melody"};
static int chip_icon(int c)
{
    switch (c) {
    case CH_SAVE: return chip_on(CH_SAVE) ? ICN_HEART_FILL : ICN_HEART;
    case CH_NEXT: return ICN_NEXT;
    case CH_LOCK: return ICN_LOCK;
    case CH_SHUFFLE: return ICN_SHUFFLE;
    case CH_DAY: return ICN_SUN;
    case CH_SONGS: return ICN_NOTE;
    default: return ICN_NONE;
    }
}
static float chip_w(int c) { return u_textw(c == CH_SAVE && chip_on(c) ? "Saved" : CHIP_LABEL[c], 13, 1) + (chip_icon(c) ? 22 : 0) + 28; }

static float layout_chips(float x0, float w, float y0, float *cx, float *cy)
{
    float x = x0, y = y0, h = 34, gap = 8, parts_w = 0;
    int c;
    for (c = 0; c < CH_DRUMS; c++) {
        float cw = chip_w(c);
        if (x + cw > x0 + w && x > x0) { x = x0; y += h + gap; }
        cx[c] = x; cy[c] = y;
        x += cw + gap;
    }
    for (c = CH_DRUMS; c < NCHIPS; c++) parts_w += chip_w(c) + gap;
    parts_w -= gap;
    if (x + 16 + parts_w <= x0 + w) x = x0 + w - parts_w;
    else { x = x0; y += h + gap; }
    for (c = CH_DRUMS; c < NCHIPS; c++) {
        float cw = chip_w(c);
        if (x + cw > x0 + w && x > x0) { x = x0; y += h + gap; }
        cx[c] = x; cy[c] = y;
        x += cw + gap;
    }
    return y + h - y0;
}

void paint_small_viz(float x, float y, float w, float h)
{
    int i, n = NBARS;
    float bw = w / n, mid = y + h / 2;
    switch (U->th.viz) {
    case 0:
        for (i = 0; i < n; i++) {
            float v = U->bars[i], bh = 3 + v * (h - 3);
            u_rrect(x + i * bw + bw * 0.2f, mid - bh / 2, bw * 0.6f, bh, bw * 0.3f, A(P.accent, U->playing ? 90 + (int)(165 * v) : 60));
        }
        break;
    case 1: {
        float pts[2 * NBARS], pts2[2 * NBARS];
        for (i = 0; i < n; i++) {
            float v = U->bars[i], ph = i * 0.42f + U->anim * 2.6f;
            pts[2 * i] = SC(x + i * w / (n - 1));
            pts[2 * i + 1] = SC(mid + sinf(ph) * (2 + v * (h / 2 - 3)));
            pts2[2 * i] = pts[2 * i];
            pts2[2 * i + 1] = SC(mid + sinf(ph * 0.7f + 1.3f) * (1 + v * (h / 3)));
        }
        cv_polyline(U->c, pts2, n, SC(2), A(P.accent, 90));
        cv_polyline(U->c, pts, n, SC(2.5f), A(P.accent, 255));
        break;
    }
    case 2:
        for (i = 0; i < n; i += 2) {
            float v = U->bars[i];
            u_circle(x + i * bw + bw, mid, 1.5f + v * 5.5f, A(P.accent, U->playing ? 110 + (int)(145 * v) : 60));
        }
        break;
    default: break;
    }
}

static void paint_player(float px, float py, float pw, float chips_h, int twocol)
{
    EngineInfo in;
    float pad = 18, x0 = px + pad, w = pw - 2 * pad, cxs[NCHIPS], cys[NCHIPS];
    float y = py + pad, bx, by, r;
    char title[200], detail[256];
    int i, music = is_music_mix(), amb = has_ambience_mix();
    engine_get_info(U->eng, &in);

    bx = x0 + 30; by = y + 30; r = 30;
    if (U->playing) u_circle(bx, by, r + 4 * (0.4f + 4 * in.level), A(P.accent, 50));
    u_circle(bx, by, r, A(u_hot(Z_PLAY, 0) ? mix(P.accent, 0xFFFFFF, 0.15f) : P.accent, 255));
    draw_icon(U->playing ? ICN_PAUSE : ICN_PLAY, bx + (U->playing ? 0 : 2), by, 22, A(P.on_acc, 255));
    u_zone_tip(bx - r, by - r, 2 * r, 2 * r, Z_PLAY, 0, CUR_HAND, "Play / pause (Space)");

    mix_title(U->mood, U->blend, U->blend2, title, sizeof(title));
    if (U->playing) {
        if (in.in_gap) snprintf(detail, sizeof(detail), "Next song starting\xe2\x80\xa6");
        else if (!in.is_music) snprintf(detail, sizeof(detail), "Background sounds");
        else {
            snprintf(detail, sizeof(detail), "%s %s  \xc2\xb7  %d BPM", engine_key_name(in.key_pc), in.minor ? "minor" : "major", in.bpm);
            if (U->songs) {
                int a = (int)in.song_pos, b = (int)in.song_len;
                char more[80];
                snprintf(more, sizeof(more), "  \xc2\xb7  Song %d  %d:%02d / %d:%02d", in.song_num, a / 60, a % 60, b / 60, b % 60);
                strncat(detail, more, sizeof(detail) - strlen(detail) - 1);
            }
        }
        if (U->daytime && U->day_label[0]) { strncat(detail, "  \xc2\xb7  ", sizeof(detail) - strlen(detail) - 1); strncat(detail, U->day_label, sizeof(detail) - strlen(detail) - 1); }
        if (U->shuffle) strncat(detail, "  \xc2\xb7  Shuffle", sizeof(detail) - strlen(detail) - 1);
    } else if (U->started) snprintf(detail, sizeof(detail), "Paused \xc2\xb7 press Space or the play button to resume");
    else snprintf(detail, sizeof(detail), "Ready \xc2\xb7 click a mood or press play");
    {
        float vizw = w * 0.32f, tw, pillw = 0;
        if (vizw > 300) vizw = 300;
        if (U->th.viz == 3 || w < 560) vizw = 0;
        if (U->tm_running || U->tm_waiting) {
            float pr = x0 + w - (vizw > 0 ? vizw + 16 : 0);
            timer_paint_pill(pr, y + 12, 36, &pillw);
            pillw += 16;
        }
        tw = w - 76 - (vizw > 0 ? vizw + 20 : 0) - pillw;
        u_text(title, x0 + 76, y + 6, tw, 26, 17, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        u_text(detail, x0 + 76, y + 33, tw, 20, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        if (vizw > 0) paint_small_viz(x0 + w - vizw, y + 6, vizw, 48);
    }
    y += 60 + 14;

    layout_chips(x0, w, y, cxs, cys);
    for (i = 0; i < NCHIPS; i++) {
        int on = chip_on(i), en = chip_enabled(i), hv = u_hot(Z_CHIP, i) && en, ic = chip_icon(i);
        float cw = chip_w(i), h = 34, rr = chip_r(34), tx;
        const char *lab = (i == CH_SAVE && on) ? "Saved" : CHIP_LABEL[i];
        uint32_t fill, fg;
        if (on && en) { fill = P.accent; fg = on_color(fill); u_rrect(cxs[i], cys[i], cw, h, rr, A(hv ? mix(fill, 0xFFFFFF, 0.12f) : fill, 255)); }
        else {
            fill = hv ? P.hover : P.surf;
            fg = en ? P.text : P.dim;
            if (U->th.card_style == 1) { if (hv) u_rrect(cxs[i], cys[i], cw, h, rr, A(P.hover, 200)); u_srect(cxs[i], cys[i], cw, h, rr, 1, A(P.line, 255)); }
            else u_rrect(cxs[i], cys[i], cw, h, rr, A(mix(fill, P.text, U->th.card_style == 2 ? 0.0f : 0.03f), U->th.card_style == 2 ? 170 : 255));
        }
        tx = cxs[i] + 14;
        if (ic) { draw_icon(ic, tx + 7, cys[i] + h / 2, 14, A(fg, 255)); tx += 22; }
        u_text(lab, tx, cys[i], cw - (tx - cxs[i]) - 10, h, 13, 1, fg, CV_LEFT | CV_VCENTER);
        if (en) u_zone(cxs[i], cys[i], cw, h, Z_CHIP, i, CUR_HAND);
    }
    y += chips_h + 18;
    {
        static const char *L1[NSLIDERS] = {"Volume", "Sounds", "Energy", "Tempo"};
        static const char *LO[NSLIDERS] = {NULL, "Off", "Chill", "Slower"};
        static const char *HI[NSLIDERS] = {NULL, "More", "Lively", "Faster"};
        float colw = twocol ? (w - 36) / 2 : w;
        for (i = 0; i < NSLIDERS; i++) {
            int col = twocol ? i / 2 : 0, row = twocol ? i % 2 : i;
            float sx = x0 + col * (colw + 36), sy = y + row * 50, lw = 74;
            int en = i == SL_AMB ? amb : (i >= SL_ENERGY ? music : 1);
            int active = U->drag_id == Z_SLIDER && U->drag_p == i;
            u_text(L1[i], sx, sy, lw, 24, 13, 0, en ? P.text2 : P.dim, CV_LEFT | CV_VCENTER);
            slider_draw(sx + lw, sy, colw - lw - 10, U->slider[i], i >= SL_ENERGY, en, active);
            if (en) u_zone(sx + lw - 10, sy - 4, colw - lw + 10, 32, Z_SLIDER, i, CUR_HAND);
            if (!en && i == SL_AMB) u_text("None in this mix. Right-click a Sounds only card to add some.", sx + lw, sy + 25, colw - lw - 10, 16, 11, 0, P.dim, CV_LEFT | CV_ELLIPSIS);
            else if (LO[i] && en) {
                u_text(LO[i], sx + lw, sy + 25, 80, 16, 11, 0, P.dim, CV_LEFT);
                u_text(HI[i], sx + colw - 10 - 80, sy + 25, 80, 16, 11, 0, P.dim, CV_RIGHT);
            }
        }
    }
}

static void paint_main(void)
{
    float M = margin(), pw = U->W - 2 * M, inner = pw - 36, cxs[NCHIPS], cys[NCHIPS], chips_h, panel_h, panel_y;
    int twocol = inner >= 560;
    paint_header();
    paint_tabs();
    chips_h = layout_chips(0, inner, 0, cxs, cys);
    panel_h = 18 + 60 + 14 + chips_h + 18 + (twocol ? 2 : 4) * 50 - 8 + 18;
    panel_y = U->H - 16 - panel_h;
    paint_grid(136, panel_y - 14);
    surface(M, panel_y, pw, panel_h, P.rad + 2, 0, 0, P.accent);
    paint_player(M, panel_y, pw, chips_h, twocol);
}

/* ------------------------------------------------------------------ */
/* Drawers                                                             */
/* ------------------------------------------------------------------ */
static float drawer_x(float *D)
{
    float d = U->W - 60 < 430 ? U->W - 60 : 430;
    *D = d;
    return U->W - d * ease(U->drawer_t);
}

static void paint_settings_content(float x, float y, float w)
{
    static const char *keys[][2] = {{"Space", "Play / pause"}, {"N", "Next: new chords and melody"}, {"Tab", "Next tab (Shift+Tab: previous)"},
                                    {"1 - 9, 0", "Pick a card on the current tab"}, {"\xe2\x86\x91 \xe2\x86\x93", "Volume"},
                                    {"V", "Visualizer mode"}, {"M", "Mini player"}, {"Esc", "Close panels and menus"}};
    float y0 = y;
    int i;
    y = section("WINDOW", x, y, w);
    if (plat_has_tray()) {
        y = toggle_row(x, y, w, "Minimize to system tray", "When you minimize, Mood Music hides in the tray next to the clock and keeps playing.", U->min_tray, Z_TOGGLE, SET_MIN_TRAY);
        y = toggle_row(x, y, w, "Close to system tray", "The X button hides the window instead of quitting. Quit from the tray icon.", U->close_tray, Z_TOGGLE, SET_CLOSE_TRAY);
    } else {
        u_text("Tray options aren't available on this system. Use the Mini player to keep music controls on top.", x, y - 2, w, 40, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP);
        y += 46;
    }
    y += 8;
    y = section("STARTUP", x, y, w);
    y = toggle_row(x, y, w, "Start playing when opened", "Resume your last mood as soon as the app starts.", U->autoplay, Z_TOGGLE, SET_AUTOPLAY);
    button(x, y, w, 40, ICN_HELP, "Replay the guided tour", 0, 1, u_hot(Z_BUTTON, BTN_TOUR), Z_BUTTON, BTN_TOUR);
    y += 56;
    y = section("KEYBOARD SHORTCUTS", x, y, w);
    for (i = 0; i < 8; i++) {
        float kw = u_textw(keys[i][0], 12, 1) + 18;
        u_rrect(x, y + 2, kw, 24, 6, A(P.track, 255));
        u_text(keys[i][0], x, y + 2, kw, 24, 12, 1, P.text, CV_CENTER | CV_VCENTER);
        u_text(keys[i][1], x + kw + 12, y + 2, w - kw - 12, 24, 13, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        y += 32;
    }
    y += 12;
    y = section("SUPPORT MOOD MUSIC", x, y, w);
    u_text("Mood Music is made by one person. If it helps you focus, you can buy me a coffee on Ko-fi. Totally optional, and always appreciated.",
           x, y - 2, w, 54, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP);
    y += 56;
    {
        uint32_t keep = P.accent, keep_on = P.on_acc;
        P.accent = 0xFF5E5B; P.on_acc = 0xFFFFFF;
        button(x, y, w, 42, ICN_COFFEE, "Support on Ko-fi", 1, 1, u_hot(Z_BUTTON, BTN_DONATE), Z_BUTTON, BTN_DONATE);
        P.accent = keep; P.on_acc = keep_on;
    }
    u_text("ko-fi.com/misero1", x, y + 46, w, 18, 11.5f, 0, P.dim, CV_CENTER | CV_VCENTER);
    y += 76;
    y = section("ABOUT", x, y, w);
    u_text("Mood Music 3.0", x, y, w, 22, 14, 1, P.text, CV_LEFT | CV_VCENTER);
    u_text("Every note is composed and synthesized live on your PC. Nothing is streamed or recorded, so the music never repeats.",
           x, y + 24, w, 54, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP);
    y += 84;
    u_text("Mood Music is free software under the GNU GPL version 3. You can use, study, share and change it; it comes with no warranty.",
           x, y - 4, w, 54, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP);
    y += 52;
    button(x, y, w, 40, ICN_EXPORT, "Source code on GitHub", 0, 1, u_hot(Z_BUTTON, BTN_SOURCE), Z_BUTTON, BTN_SOURCE);
    y += 56;
    U->drawer_content_h = y - y0;
}

static void preset_tile(const Theme *t, float x, float y, float w, float h, int sel, int hv, int id, int p, int deletable)
{
    float ph = h - 24, r = 4 + 8 * t->radius;
    uint32_t a = t->per_mood ? 0xF2A65A : t->accent;
    if (t->bg_style) cv_gradient_rect(U->c, SC(x), SC(y), SC(w), SC(ph), A(t->bg, 255), A(t->bg2, 255), t->bg_style == 2);
    else u_rect(x, y, w, ph, A(t->bg, 255));
    u_rrect(x + 8, y + 8, w * 0.42f, 6, 3, A(t->text, 255));
    u_rrect(x + 8, y + 18, w * 0.28f, 4, 2, A(t->text2, 255));
    u_rrect(x + 8, y + 28, (w - 22) / 2, ph - 36, r * 0.6f, A(t->surface, t->card_style == 2 ? 170 : t->card_style == 1 ? 0 : 255));
    if (t->card_style == 1) u_srect(x + 8, y + 28, (w - 22) / 2, ph - 36, r * 0.6f, 1, A(mix(t->bg, t->text, 0.15f), 255));
    u_rrect(x + 14 + (w - 22) / 2, y + 28, (w - 22) / 2, ph - 36, r * 0.6f, A(mix(t->surface, a, 0.18f), 255));
    u_srect(x + 14 + (w - 22) / 2, y + 28, (w - 22) / 2, ph - 36, r * 0.6f, 1.5f, A(a, 255));
    u_circle(x + 15, y + 35, 2.5f, A(a, 255));
    u_srect(x - 1, y - 1, w + 2, ph + 2, 8, sel ? 2.5f : 1, A(sel ? P.accent : P.line, 255));
    u_text(t->name, x, y + ph + 2, w, 20, 12, sel, sel ? P.text : P.text2, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
    u_zone(x, y, w, h, id, p, CUR_HAND);
    if (deletable && hv) {
        u_circle(x + w - 10, y + 10, 10, A(0xE5484D, 255));
        draw_icon(ICN_CLOSE, x + w - 10, y + 10, 8, A(0xFFFFFF, 255));
        u_zone_tip(x + w - 20, y, 20, 20, Z_MINE_DEL, p, CUR_HAND, "Delete this theme");
    }
}

static void paint_theme_content(float x, float y, float w)
{
    Theme *t = &U->th;
    float y0 = y, tw = (w - 20) / 3, th_ = tw * 0.72f + 24;
    int i;
    char buf[160];
    static const char *bgopts[3] = {"Solid", "Gradient", "Diagonal"};
    static const char *accopts[2] = {"Each mood", "One color"};
    static const char *cardopts[3] = {"Filled", "Outline", "Glass"};
    static const char *vizopts[4] = {"Bars", "Wave", "Dots", "Off"};

    y = section("PRESETS", x, y, w);
    for (i = 0; i < NPRESETS; i++) {
        float px = x + (i % 3) * (tw + 10), py = y + (i / 3) * (th_ + 12);
        preset_tile(&PRESETS[i], px, py, tw, th_, !strcmp(PRESETS[i].name, t->name), u_hot(Z_PRESET, i), Z_PRESET, i, 0);
    }
    y += ((NPRESETS + 2) / 3) * (th_ + 12) + 8;

    y = section("MY THEMES", x, y, w);
    if (U->nmine == 0) {
        u_text("Themes you save or import show up here.", x, y - 4, w, 22, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
        y += 30;
    } else {
        for (i = 0; i < U->nmine; i++) {
            float px = x + (i % 3) * (tw + 10), py = y + (i / 3) * (th_ + 12);
            preset_tile(&U->mine[i], px, py, tw, th_, !strcmp(U->mine[i].name, t->name), u_hot(Z_MINE, i) || u_hot(Z_MINE_DEL, i), Z_MINE, i, 1);
        }
        y += ((U->nmine + 2) / 3) * (th_ + 12) + 8;
    }

    y = section("COLORS", x, y, w);
    u_text("Background", x, y, w, 18, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
    segmented(x, y + 22, w, bgopts, 3, t->bg_style, Z_SEG, SEG_BGSTYLE);
    y += 66;
    for (i = 0; i < 8; i++) {
        if (i == 1 && !t->bg_style) continue;
        if (i == 6) {
            u_text("Accent color", x, y, w, 18, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
            segmented(x, y + 22, w, accopts, 2, t->per_mood ? 0 : 1, Z_SEG, SEG_ACCENT);
            y += 66;
        }
        snprintf(buf, sizeof(buf), "%s%s", COLOR_NAMES[i], i == 6 && t->per_mood ? "  (used with One color)" : "");
        y = color_row(x, y, w, buf, *picker_ptr(i), i, i == 6 && t->per_mood);
    }
    y += 12;

    y = section("FOCUS TIMER", x, y, w);
    for (i = 8; i < 11; i++) y = color_row(x, y, w, COLOR_NAMES[i], *picker_ptr(i), i, 0);
    y += 12;

    y = section("SHAPE & STYLE", x, y, w);
    snprintf(buf, sizeof(buf), "%d px", (int)(3 + 19 * t->radius + 0.5f));
    y = labelled_slider(x, y, w, "Corner roundness", buf, t->radius, Z_TSLIDER, TS_RADIUS, "Square", "Round");
    u_text("Card style", x, y, w, 18, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
    segmented(x, y + 22, w, cardopts, 3, t->card_style, Z_SEG, SEG_CARD);
    y += 76;

    y = section("TEXT", x, y, w);
    u_text("Font", x, y, w, 18, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
    dropdown_box(x, y + 22, w, 40, t->font, DD_FONT, t->font);
    y += 78;
    snprintf(buf, sizeof(buf), "%d%%", (int)(t->font_scale * 100 + 0.5f));
    y = labelled_slider(x, y, w, "Text size", buf, (t->font_scale - 0.85f) / 0.45f, Z_TSLIDER, TS_FONTSIZE, "Smaller", "Larger");

    y = section("BACKGROUND IMAGE", x, y, w);
    if (!t->image[0]) {
        button(x, y, w, 40, ICN_IMAGE, "Choose an image\xe2\x80\xa6", 0, 1, u_hot(Z_BUTTON, BTN_IMAGE), Z_BUTTON, BTN_IMAGE);
        u_text("PNG, JPG, BMP or GIF. It fills the window behind everything.", x, y + 46, w, 20, 11.5f, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        y += 78;
    } else {
        const char *fn = strrchr(t->image, '\\');
        if (!fn) fn = strrchr(t->image, '/');
        fn = fn ? fn + 1 : t->image;
        u_text(fn, x, y, w, 20, 13, 1, U->bgimg ? P.text : 0xE5484D, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        if (!U->bgimg) u_text("Could not open this image.", x, y + 20, w, 18, 12, 0, 0xE5484D, CV_LEFT | CV_VCENTER);
        y += 26 + (U->bgimg ? 0 : 18);
        button(x, y, (w - 10) / 2, 36, ICN_IMAGE, "Change", 0, 1, u_hot(Z_BUTTON, BTN_IMAGE), Z_BUTTON, BTN_IMAGE);
        button(x + (w + 10) / 2, y, (w - 10) / 2, 36, ICN_DELETE, "Remove", 0, 1, u_hot(Z_BUTTON, BTN_IMAGE_REMOVE), Z_BUTTON, BTN_IMAGE_REMOVE);
        y += 50;
        snprintf(buf, sizeof(buf), "%d%%", (int)(t->dim * 100 + .5f));
        y = labelled_slider(x, y, w, "Dim", buf, t->dim, Z_TSLIDER, TS_DIM, "Bright", "Dark");
        snprintf(buf, sizeof(buf), "%d%%", (int)(t->blur * 100 + .5f));
        y = labelled_slider(x, y, w, "Blur", buf, t->blur, Z_TSLIDER, TS_BLUR, "Sharp", "Soft");
    }

    y = section("PLAYER VISUALIZER", x, y, w);
    segmented(x, y, w, vizopts, 4, t->viz, Z_SEG, SEG_VIZ);
    y += 54;

    y = section("WINDOW", x, y, w);
    snprintf(buf, sizeof(buf), "%d%%", (int)(t->opacity * 100 + .5f));
    y = labelled_slider(x, y, w, "Opacity", buf, (t->opacity - 0.7f) / 0.3f, Z_TSLIDER, TS_OPACITY, "See-through", "Solid");
    U->drawer_content_h = y - y0 + 8;
}

static void paint_drawer(void)
{
    float D, x0 = drawer_x(&D), pad = 24, top = 72, footer = U->drawer == DR_THEME ? 128 : 0, view;
    float alpha = ease(U->drawer_t);
    const char *title = U->drawer == DR_THEME ? "Theme" : U->drawer == DR_TIMER ? "Focus timer" : "Settings";
    cv_fill_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(0x000000, (int)(110 * alpha)));
    u_zone(0, 0, U->W, U->H, Z_BACKDROP, 0, CUR_ARROW);
    cv_gradient_rect(U->c, SC(x0 - 24), 0, SC(24), SC(U->H), A(0, 0), A(0, (int)(70 * alpha)), 2);
    u_rect(x0, 0, D, U->H, A(P.drawer, 255));
    u_rect(x0, 0, 1, U->H, A(P.line, 255));
    u_zone(x0, 0, D, U->H, Z_DRAWER, 0, CUR_ARROW);
    u_text(title, x0 + pad, 18, D - 100, 36, 22, 1, P.text, CV_LEFT | CV_VCENTER);
    {
        int hv = u_hot(Z_DRAWER_CLOSE, 0);
        if (hv) u_rrect(x0 + D - pad - 36, 18, 36, 36, 18, A(P.hover, 255));
        draw_icon(ICN_CLOSE, x0 + D - pad - 18, 36, 12, A(P.text, 255));
        u_zone_tip(x0 + D - pad - 36, 18, 36, 36, Z_DRAWER_CLOSE, 0, CUR_HAND, "Close (Esc)");
    }
    view = U->H - top - footer;
    U->drawer_view_h = view;
    if (U->drawer_content_h > 0) {
        float maxs0 = U->drawer_content_h - view + 12;
        if (maxs0 < 0) maxs0 = 0;
        U->drawer_scroll_target = clampf(U->drawer_scroll_target, 0, maxs0);
        U->drawer_scroll = clampf(U->drawer_scroll, 0, maxs0);
    }
    u_clip(x0, top, D, view);
    if (U->drawer == DR_THEME) paint_theme_content(x0 + pad, top + 4 - U->drawer_scroll, D - 2 * pad);
    else if (U->drawer == DR_TIMER) timer_paint_drawer(x0 + pad, top + 4 - U->drawer_scroll, D - 2 * pad);
    else paint_settings_content(x0 + pad, top + 4 - U->drawer_scroll, D - 2 * pad);
    u_unclip();
    {
        float maxs = U->drawer_content_h - view + 12;
        if (maxs < 0) maxs = 0;
        U->drawer_scroll_target = clampf(U->drawer_scroll_target, 0, maxs);
        U->drawer_scroll = clampf(U->drawer_scroll, 0, maxs);
        if (maxs > 0) {
            float th = view * view / (U->drawer_content_h + 12), ty = top + (view - th) * (U->drawer_scroll / maxs);
            u_rrect(x0 + D - 8, ty, 4, th, 2, A(P.text2, 90));
            if (U->drawer_scroll > 1) cv_gradient_rect(U->c, SC(x0), SC(top), SC(D - 10), SC(16), A(P.drawer, 255), A(P.drawer, 0), 0);
            if (U->drawer_scroll < maxs - 1) cv_gradient_rect(U->c, SC(x0), SC(top + view - 16), SC(D - 10), SC(16), A(P.drawer, 0), A(P.drawer, 255), 0);
        }
    }
    if (footer > 0) {
        float fy = U->H - footer + 16, w = D - 2 * pad, bw = (w - 16) / 3;
        u_rect(x0 + 1, U->H - footer, D - 1, 1, A(P.line, 255));
        button(x0 + pad, fy, w, 42, ICN_SAVE, "Save as my theme", 1, 1, u_hot(Z_BUTTON, BTN_SAVE_THEME), Z_BUTTON, BTN_SAVE_THEME);
        button(x0 + pad, fy + 52, bw, 38, ICN_IMPORT, "Import", 0, 1, u_hot(Z_BUTTON, BTN_IMPORT), Z_BUTTON, BTN_IMPORT);
        button(x0 + pad + bw + 8, fy + 52, bw, 38, ICN_EXPORT, "Export", 0, 1, u_hot(Z_BUTTON, BTN_EXPORT), Z_BUTTON, BTN_EXPORT);
        button(x0 + pad + 2 * (bw + 8), fy + 52, bw, 38, ICN_RESET, "Reset", 0, 1, u_hot(Z_BUTTON, BTN_RESET), Z_BUTTON, BTN_RESET);
    }
}

void open_drawer(int which)
{
    U->drawer = which;
    U->drawer_target = 1;
    U->drawer_scroll = U->drawer_scroll_target = 0;
    U->drawer_content_h = 0;
    plat_invalidate();
}
void close_drawer(void) { U->drawer_target = 0; U->dd_open = 0; plat_invalidate(); }

/* ------------------------------------------------------------------ */
/* Colour picker                                                       */
/* ------------------------------------------------------------------ */
static void picker_rect(float *x, float *y, float *w, float *h)
{
    float D, dx = U->drawer ? drawer_x(&D) : 0;
    *w = 324; *h = 406;
    if (U->drawer && U->view == VIEW_MAIN) *x = dx + (D - *w) / 2;
    else *x = (U->W - *w) / 2;
    *y = (U->H - *h) / 2;
    if (*x < 10) *x = 10;
}

static void picker_changed(void)
{
    if (U->picker < NTHEME_COLORS) { plat_window_style_changed(); }
    else if (U->picker == PK_MOOD) editor_color_changed();
    plat_invalidate();
}

static void picker_set_color(void)
{
    uint32_t c;
    char hx[8];
    hsv_to_rgb(U->pk_h, U->pk_s, U->pk_v, &c);
    *picker_ptr(U->picker) = c;
    hexstr(c, hx);
    if (U->focus != &U->hex) field_set(&U->hex, hx);
    picker_changed();
}

static void picker_from_hex(void)
{
    uint32_t c;
    if (parse_hex(U->hex.buf, &c)) {
        rgb_to_hsv(c, &U->pk_h, &U->pk_s, &U->pk_v);
        *picker_ptr(U->picker) = c;
        picker_changed();
    }
}

void open_picker(int target)
{
    uint32_t c = *picker_ptr(target);
    char hx[8];
    U->pk_before = c;
    U->picker = target;
    rgb_to_hsv(c, &U->pk_h, &U->pk_s, &U->pk_v);
    hexstr(c, hx);
    field_set(&U->hex, hx);
    U->focus = NULL;
    plat_invalidate();
}

static void close_picker(int keep)
{
    int t = U->picker;
    if (!keep) *picker_ptr(t) = U->pk_before;
    U->picker = -1;
    U->focus = NULL;
    if (t < NTHEME_COLORS) theme_changed();
    else if (t == PK_MOOD) editor_color_changed();
    else viz_save();
    plat_invalidate();
}

static void ensure_picker_images(void)
{
    if (!U->pk_hue_img) {
        static uint32_t px[256 * 4];
        int i, j;
        for (i = 0; i < 256; i++) {
            uint32_t c;
            hsv_to_rgb(i / 255.0f, 1, 1, &c);
            for (j = 0; j < 4; j++) px[j * 256 + i] = 0xFF000000 | c;
        }
        U->pk_hue_img = cv_image_from_pixels(256, 4, px);
    }
    if (!U->pk_sv_img || fabsf(U->pk_img_hue - U->pk_h) > 0.0005f) {
        static uint32_t px[128 * 96];
        int i, j;
        for (j = 0; j < 96; j++)
            for (i = 0; i < 128; i++) {
                uint32_t c;
                hsv_to_rgb(U->pk_h, i / 127.0f, 1 - j / 95.0f, &c);
                px[j * 128 + i] = 0xFF000000 | c;
            }
        if (U->pk_sv_img) cv_image_free(U->pk_sv_img);
        U->pk_sv_img = cv_image_from_pixels(128, 96, px);
        U->pk_img_hue = U->pk_h;
    }
}

static void paint_picker(void)
{
    float x, y, w, h, sx, sy, sw = 292, sh = 176, hy;
    uint32_t cur;
    int i;
    picker_rect(&x, &y, &w, &h);
    hsv_to_rgb(U->pk_h, U->pk_s, U->pk_v, &cur);
    ensure_picker_images();
    cv_fill_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(0, 90));
    u_zone(0, 0, U->W, U->H, Z_PICK_BACK, 0, CUR_ARROW);
    u_rrect(x + 2, y + 6, w, h, 14, A(0, 60));
    u_rrect(x, y, w, h, 14, A(mix(P.drawer, P.text, 0.04f), 255));
    u_srect(x, y, w, h, 14, 1, A(P.line, 255));
    u_zone(x, y, w, h, Z_BLOCK, 0, CUR_ARROW);
    u_text(picker_name(U->picker), x + 16, y + 12, w - 60, 28, 16, 1, P.text, CV_LEFT | CV_VCENTER);
    sx = x + 16; sy = y + 50;
    cv_draw_image(U->c, U->pk_sv_img, SC(sx), SC(sy), SC(sw), SC(sh));
    u_srect(sx, sy, sw, sh, 0, 1, A(P.line, 255));
    {
        float kx = sx + U->pk_s * sw, ky = sy + (1 - U->pk_v) * sh;
        u_circle(kx, ky, 9, A(0x000000, 120));
        u_circle(kx, ky, 8, A(0xFFFFFF, 255));
        u_circle(kx, ky, 6, A(cur, 255));
    }
    u_zone(sx - 6, sy - 6, sw + 12, sh + 12, Z_PICK_SV, 0, CUR_HAND);
    hy = sy + sh + 16;
    u_clip(sx, hy, sw, 14);
    cv_draw_image(U->c, U->pk_hue_img, SC(sx), SC(hy), SC(sw), SC(14));
    u_unclip();
    {
        uint32_t hc;
        float kx = sx + U->pk_h * sw;
        hsv_to_rgb(U->pk_h, 1, 1, &hc);
        u_rrect(kx - 5, hy - 4, 10, 22, 5, A(0xFFFFFF, 255));
        u_rrect(kx - 3, hy - 2, 6, 18, 3, A(hc, 255));
    }
    u_zone(sx - 6, hy - 6, sw + 12, 26, Z_PICK_HUE, 0, CUR_HAND);
    {
        float ry = hy + 30;
        u_rrect(sx, ry, 36, 36, 8, A(U->pk_before, 255));
        u_rrect(sx + 40, ry, 36, 36, 8, A(cur, 255));
        u_srect(sx, ry, 76, 36, 8, 1, A(P.text, 40));
        u_text("Hex", sx + 92, ry, 40, 36, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER);
        field_draw(&U->hex, sx + 128, ry, sw - 128, 36, 0);
    }
    {
        float wy = hy + 82, step = sw / 12.0f;
        for (i = 0; i < 12; i++) {
            float cx = sx + step * i + step / 2;
            int hv = u_hot(Z_PICK_SWATCH, i);
            u_circle(cx, wy + 11, hv ? 11 : 10, A(SWATCHES[i], 255));
            u_srect(cx - 10, wy + 1, 20, 20, 10, 1, A(P.text, 50));
            u_zone(cx - 11, wy, 22, 22, Z_PICK_SWATCH, i, CUR_HAND);
        }
    }
    button(x + w - 16 - 96, y + h - 52, 96, 36, 0, "Done", 1, 1, u_hot(Z_PICK_BTN, 1), Z_PICK_BTN, 1);
    button(x + w - 16 - 96 - 104, y + h - 52, 96, 36, 0, "Cancel", 0, 1, u_hot(Z_PICK_BTN, 0), Z_PICK_BTN, 0);
}

/* ------------------------------------------------------------------ */
/* Dropdown popover                                                    */
/* ------------------------------------------------------------------ */
void dd_open_list(int owner, float x, float y, float w, int sel, int fontpreview)
{
    U->dd_open = 1;
    U->dd_owner = owner;
    U->dd_n = 0;
    U->dd_sel = sel;
    U->dd_x = x; U->dd_y = y; U->dd_w = w;
    U->dd_scroll = 0;
    U->dd_fontpreview = fontpreview;
}
void dd_add(const char *label, int value)
{
    if (U->dd_n >= MAX_DD) return;
    snprintf(U->dd_items[U->dd_n], 64, "%s", label);
    U->dd_values[U->dd_n++] = value;
}

static void dd_rect(float *x, float *y, float *w, float *h)
{
    *x = U->dd_x; *w = U->dd_w;
    if (*w < 160) *w = 160;
    *h = U->dd_n * 36 + 12;
    if (*h > 340) *h = 340;
    if (*h > U->H - 24) *h = U->H - 24;
    *y = U->dd_y;
    if (*y + *h > U->H - 12) *y = U->H - 12 - *h;
    if (*y < 12) *y = 12;
    if (*x + *w > U->W - 8) *x = U->W - 8 - *w;
}

static void paint_dropdown(void)
{
    float x, y, w, h, maxs;
    int i;
    dd_rect(&x, &y, &w, &h);
    u_zone(0, 0, U->W, U->H, Z_DD_BACK, 0, CUR_ARROW);
    u_rrect(x + 2, y + 6, w, h, 12, A(0, 60));
    u_rrect(x, y, w, h, 12, A(mix(P.drawer, P.text, 0.05f), 255));
    u_srect(x, y, w, h, 12, 1, A(P.line, 255));
    u_zone(x, y, w, h, Z_DD_LIST, 0, CUR_ARROW);
    maxs = U->dd_n * 36 + 12 - h;
    if (maxs < 0) maxs = 0;
    U->dd_scroll = clampf(U->dd_scroll, 0, maxs);
    u_clip(x, y + 4, w, h - 8);
    for (i = 0; i < U->dd_n; i++) {
        float iy = y + 6 + i * 36 - U->dd_scroll;
        int sel = U->dd_values[i] == U->dd_sel, hv = u_hot(Z_DD_ITEM, i);
        if (iy + 36 < y || iy > y + h) continue;
        if (hv || sel) u_rrect(x + 6, iy, w - 12, 34, 8, A(sel ? mix(P.drawer, P.accent, 0.2f) : P.hover, 255));
        if (U->dd_fontpreview) u_text_font(U->dd_items[i], U->dd_items[i], x + 18, iy, w - 60, 34, 15, 0, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        else u_text(U->dd_items[i], x + 18, iy, w - 60, 34, 13.5f, 0, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        if (sel) draw_icon(ICN_CHECK, x + w - 26, iy + 17, 12, A(P.accent, 255));
        u_zone(x + 6, iy, w - 12, 34, Z_DD_ITEM, i, CUR_HAND);
    }
    u_unclip();
    if (maxs > 0) {
        float th = h * h / (U->dd_n * 36 + 12), ty = y + (h - th) * (U->dd_scroll / maxs);
        u_rrect(x + w - 7, ty + 4, 3, th - 8, 1.5f, A(P.text2, 90));
    }
}

static void dd_select(int idx)
{
    int owner = U->dd_owner, value = U->dd_values[idx];
    U->dd_open = 0;
    if (owner == DD_FONT) {
        snprintf(U->th.font, sizeof(U->th.font), "%s", U->dd_items[idx]);
        theme_changed();
    } else if (owner == DD_TABS_MORE) {
        U->tab = value;
        U->grid_scroll = U->grid_scroll_target = 0;
        save_settings();
    } else editor_dropdown(owner, value);
    plat_invalidate();
}

/* ------------------------------------------------------------------ */
/* Dialog                                                              */
/* ------------------------------------------------------------------ */
void open_dialog(int kind, const char *title, const char *msg, const char *ok, int has_field, const char *field_text, int danger, int param)
{
    U->dlg = kind;
    snprintf(U->dlg_title, sizeof(U->dlg_title), "%s", title);
    snprintf(U->dlg_msg, sizeof(U->dlg_msg), "%s", msg);
    snprintf(U->dlg_ok, sizeof(U->dlg_ok), "%s", ok);
    U->dlg_field = has_field;
    U->dlg_danger = danger;
    U->dlg_param = param;
    if (has_field) { field_set(&U->name, field_text ? field_text : ""); U->focus = &U->name; }
    plat_invalidate();
}

static void dialog_ok(void)
{
    int kind = U->dlg, p = U->dlg_param, i;
    if (U->dlg_field && U->name.len == 0) return;
    U->dlg = DLG_NONE;
    U->focus = NULL;
    switch (kind) {
    case DLG_SAVE_THEME: {
        Theme t = U->th;
        u8cpy(t.name, sizeof(t.name), U->name.buf);
        for (i = 0; i < U->nmine; i++) if (!strcmp(U->mine[i].name, t.name)) break;
        if (i == U->nmine) {
            if (U->nmine == MAX_MINE) { memmove(&U->mine[0], &U->mine[1], sizeof(Theme) * (MAX_MINE - 1)); U->nmine--; i = U->nmine; }
            U->nmine++;
        }
        U->mine[i] = t;
        U->th = t;
        save_mine();
        theme_changed();
        toast("Theme saved");
        break;
    }
    case DLG_NEW_TAB:
        if (U->ntabs >= MAX_TABS) { toast("You've reached the tab limit"); break; }
        memset(&U->tabs[U->ntabs], 0, sizeof(TabDef));
        u8cpy(U->tabs[U->ntabs].name, sizeof(U->tabs[0].name), U->name.buf);
        U->ntabs++;
        if (p >= 0 && engine_mood_valid(p)) { tab_remove_mood(p); tab_add_mood(U->ntabs - 1, p); }
        U->tab = U->ntabs - 1;
        U->grid_scroll = U->grid_scroll_target = 0;
        save_layout();
        save_settings();
        break;
    case DLG_RENAME_TAB:
        if (p >= 0 && p < U->ntabs) { u8cpy(U->tabs[p].name, sizeof(U->tabs[0].name), U->name.buf); save_layout(); }
        break;
    case DLG_DELETE_MOOD: delete_custom_mood(p); break;
    case DLG_DELETE_TAB:
        if (p >= 0 && p < U->ntabs && !U->tabs[p].builtin) {
            TabDef old = U->tabs[p];
            memmove(&U->tabs[p], &U->tabs[p + 1], sizeof(TabDef) * (U->ntabs - p - 1));
            U->ntabs--;
            for (i = 0; i < old.n; i++) {   /* moods go back to their usual place */
                int m = old.ids[i], dst = 0, t;
                if (m < MOOD_COUNT) {
                    const char *want = DEFAULT_TABS[engine_mood_category(m)];
                    for (t = 0; t < U->ntabs; t++) if (!strcmp(U->tabs[t].name, want)) dst = t;
                }
                tab_add_mood(dst, m);
            }
            if (U->tab >= U->ntabs) U->tab = U->ntabs;
            save_layout();
            toast("Tab deleted");
        }
        break;
    case DLG_DISCARD_EDIT: editor_cancel(); break;
    }
    plat_invalidate();
}

static void paint_dialog(void)
{
    float w = 400, h = U->dlg_field ? 200 : 176, x = (U->W - w) / 2, y = (U->H - h) / 2;
    cv_fill_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(0, 90));
    u_zone(0, 0, U->W, U->H, Z_DLG_BACK, 0, CUR_ARROW);
    u_rrect(x + 2, y + 6, w, h, 14, A(0, 60));
    u_rrect(x, y, w, h, 14, A(mix(P.drawer, P.text, 0.04f), 255));
    u_srect(x, y, w, h, 14, 1, A(P.line, 255));
    u_zone(x, y, w, h, Z_BLOCK, 0, CUR_ARROW);
    u_text(U->dlg_title, x + 20, y + 16, w - 40, 28, 17, 1, P.text, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    u_text(U->dlg_msg, x + 20, y + 46, w - 40, 40, 12.5f, 0, P.text2, CV_LEFT | CV_WRAP);
    if (U->dlg_field) field_draw(&U->name, x + 20, y + 86, w - 40, 40, 1);
    {
        uint32_t keep = P.accent, keep_on = P.on_acc;
        if (U->dlg_danger) { P.accent = 0xE5484D; P.on_acc = 0xFFFFFF; }
        button(x + w - 20 - 110, y + h - 56, 110, 38, 0, U->dlg_ok, 1, !U->dlg_field || U->name.len > 0, u_hot(Z_DLG_BTN, 1), Z_DLG_BTN, 1);
        P.accent = keep; P.on_acc = keep_on;
    }
    button(x + w - 20 - 110 - 118, y + h - 56, 110, 38, 0, "Cancel", 0, 1, u_hot(Z_DLG_BTN, 0), Z_DLG_BTN, 0);
}

/* ------------------------------------------------------------------ */
/* Context menus                                                       */
/* ------------------------------------------------------------------ */
enum { MC_PLAY = 1, MC_BLEND, MC_BLEND_REPLACE, MC_REMOVE, MC_CLEAR, MC_FAV_PLAY, MC_FAV_REMOVE, MC_EDIT, MC_CUSTOMIZE,
       MC_DUPLICATE, MC_EARLIER, MC_LATER, MC_MOVE_MENU, MC_MOVE_TO, MC_MOVE_NEW, MC_DELETE, MC_TAB_RENAME, MC_TAB_LEFT,
       MC_TAB_RIGHT, MC_TAB_DELETE, MC_TAB_NEW };

static MenuItem *menu_add(const char *label, int icon, int cmd, int arg, int enabled)
{
    MenuItem *m;
    if (U->menu_n >= MAX_MENU) return NULL;
    m = &U->menu[U->menu_n++];
    snprintf(m->label, sizeof(m->label), "%s", label);
    m->icon = icon; m->cmd = cmd; m->arg = arg; m->enabled = enabled; m->sep = 0; m->danger = 0;
    return m;
}
static void menu_sep(void) { if (U->menu_n < MAX_MENU) { memset(&U->menu[U->menu_n], 0, sizeof(MenuItem)); U->menu[U->menu_n++].sep = 1; } }

static void open_card_menu(int card, float x, float y)
{
    char cur[200], lab[240];
    U->menu_n = 0;
    U->menu_target = card;
    if (U->tab >= U->ntabs) {
        U->menu_ctx = MENU_FAV;
        menu_add("Play", ICN_PLAY, MC_FAV_PLAY, 0, 1);
        menu_add("Remove from Favorites", ICN_DELETE, MC_FAV_REMOVE, 0, 1);
    } else {
        int mood = U->tab_cards[card], pos = card, custom = engine_mood_is_custom(mood);
        const char *nm = engine_mood_name(mood);
        U->menu_ctx = MENU_CARD;
        mix_title(U->mood, U->blend, U->blend2, cur, sizeof(cur));
        snprintf(lab, sizeof(lab), "Play %s", nm);
        menu_add(lab, ICN_PLAY, MC_PLAY, 0, 1);
        if (!in_mix(mood)) {
            if (U->blend2 < 0) { snprintf(lab, sizeof(lab), "Blend into %s", cur); menu_add(lab, ICN_ADD, MC_BLEND, 0, U->playing); }
            else { snprintf(lab, sizeof(lab), "Blend in, replacing %s", engine_mood_name(U->blend2)); menu_add(lab, ICN_ADD, MC_BLEND_REPLACE, 0, U->playing); }
        } else if (mood != U->mood) {
            snprintf(lab, sizeof(lab), "Remove %s from the mix", nm);
            menu_add(lab, ICN_CLOSE, MC_REMOVE, 0, 1);
        }
        if (U->blend >= 0) menu_add("Clear the blend", ICN_RESET, MC_CLEAR, 0, 1);
        menu_sep();
        if (custom) { menu_add("Edit mood", ICN_EDIT, MC_EDIT, 0, 1); menu_add("Duplicate", ICN_COPY, MC_DUPLICATE, 0, 1); }
        else menu_add("Customize a copy", ICN_EDIT, MC_CUSTOMIZE, 0, 1);
        menu_add("Move earlier", ICN_LEFT, MC_EARLIER, 0, pos > 0);
        menu_add("Move later", ICN_RIGHT, MC_LATER, 0, pos < U->ncards - 1);
        menu_add("Move to tab\xe2\x80\xa6", ICN_MOVE, MC_MOVE_MENU, 0, 1);
        if (custom) { MenuItem *d; menu_sep(); d = menu_add("Delete mood", ICN_DELETE, MC_DELETE, 0, 1); if (d) d->danger = 1; }
    }
    U->menu_open = 1;
    U->menu_x = x;
    U->menu_y = y;
    plat_invalidate();
}

static void open_move_menu(void)
{
    int t, mood = U->tab_cards[U->menu_target];
    U->menu_n = 0;
    U->menu_ctx = MENU_MOVE;
    for (t = 0; t < U->ntabs; t++) menu_add(U->tabs[t].name, ICN_MOVE, MC_MOVE_TO, t, t != mood_tab(mood));
    menu_sep();
    menu_add("New tab\xe2\x80\xa6", ICN_ADD, MC_MOVE_NEW, 0, U->ntabs < MAX_TABS);
    U->menu_open = 1;
}

static void open_tab_menu(int tab, float x, float y)
{
    MenuItem *d;
    U->menu_n = 0;
    U->menu_ctx = MENU_TAB;
    U->menu_target = tab;
    if (tab >= U->ntabs) return;
    menu_add("Rename tab", ICN_EDIT, MC_TAB_RENAME, 0, 1);
    menu_add("Move left", ICN_LEFT, MC_TAB_LEFT, 0, tab > 0);
    menu_add("Move right", ICN_RIGHT, MC_TAB_RIGHT, 0, tab < U->ntabs - 1);
    menu_add("New tab\xe2\x80\xa6", ICN_ADD, MC_TAB_NEW, 0, U->ntabs < MAX_TABS);
    if (!U->tabs[tab].builtin) { menu_sep(); d = menu_add("Delete tab", ICN_DELETE, MC_TAB_DELETE, 0, 1); if (d) d->danger = 1; }
    U->menu_open = 1;
    U->menu_x = x;
    U->menu_y = y;
    plat_invalidate();
}

static void move_card(int from, int to)
{
    TabDef *t = &U->tabs[U->tab];
    int v;
    if (from < 0 || to < 0 || from >= t->n || to >= t->n) return;
    v = t->ids[from];
    t->ids[from] = t->ids[to];
    t->ids[to] = v;
    save_layout();
}

static void menu_command(MenuItem *mi)
{
    int card = U->menu_target, cmd = mi->cmd, mood = (U->menu_ctx == MENU_CARD || U->menu_ctx == MENU_MOVE) ? U->tab_cards[card] : -1;
    U->menu_open = 0;
    switch (cmd) {
    case MC_PLAY: choose_mood(mood); break;
    case MC_BLEND: if (U->blend < 0) set_blends(mood, -1); else set_blends(U->blend, mood); break;
    case MC_BLEND_REPLACE: set_blends(U->blend, mood); break;
    case MC_REMOVE: if (mood == U->blend) set_blends(U->blend2, -1); else if (mood == U->blend2) set_blends(U->blend, -1); break;
    case MC_CLEAR: set_blends(-1, -1); break;
    case MC_FAV_PLAY: play_favorite(U->tab_cards[card]); break;
    case MC_FAV_REMOVE: remove_favorite(U->tab_cards[card]); break;
    case MC_EDIT: editor_open(mood, -1); break;
    case MC_CUSTOMIZE: editor_open(-1, mood); break;
    case MC_DUPLICATE: {
        MoodDef d;
        if (engine_get_def(mood, &d)) {
            int id, t = mood_tab(mood);
            char nm[48];
            snprintf(nm, sizeof(nm), "%.40s copy", d.name);
            snprintf(d.name, sizeof(d.name), "%s", nm);
            id = engine_custom_save(-1, &d);
            if (id >= 0) { tab_add_mood(t, id); save_custom_moods(); save_layout(); toast("Mood duplicated"); }
        }
        break;
    }
    case MC_EARLIER: move_card(card, card - 1); break;
    case MC_LATER: move_card(card, card + 1); break;
    case MC_MOVE_MENU: open_move_menu(); return;
    case MC_MOVE_TO: tab_remove_mood(mood); tab_add_mood(mi->arg, mood); save_layout(); toast("Moved"); break;
    case MC_MOVE_NEW: open_dialog(DLG_NEW_TAB, "New tab", "Name the new tab. The mood will be moved into it.", "Create", 1, "", 0, mood); break;
    case MC_DELETE: {
        char msg[200];
        snprintf(msg, sizeof(msg), "Delete \"%s\"? This can't be undone.", engine_mood_name(mood));
        open_dialog(DLG_DELETE_MOOD, "Delete mood", msg, "Delete", 0, NULL, 1, mood);
        break;
    }
    case MC_TAB_RENAME: open_dialog(DLG_RENAME_TAB, "Rename tab", "Choose a new name for this tab.", "Rename", 1, U->tabs[card].name, 0, card); break;
    case MC_TAB_LEFT: case MC_TAB_RIGHT: {
        int to = cmd == MC_TAB_LEFT ? card - 1 : card + 1;
        TabDef tmp;
        if (to >= 0 && to < U->ntabs) {
            tmp = U->tabs[card]; U->tabs[card] = U->tabs[to]; U->tabs[to] = tmp;
            if (U->tab == card) U->tab = to; else if (U->tab == to) U->tab = card;
            save_layout();
            save_settings();
        }
        break;
    }
    case MC_TAB_NEW: open_dialog(DLG_NEW_TAB, "New tab", "Name the new tab. You can move any mood into it from its right-click menu.", "Create", 1, "", 0, -1); break;
    case MC_TAB_DELETE: {
        char msg[200];
        snprintf(msg, sizeof(msg), "Delete the tab \"%s\"? Its moods move back to their usual tabs.", U->tabs[card].name);
        open_dialog(DLG_DELETE_TAB, "Delete tab", msg, "Delete", 0, NULL, 1, card);
        break;
    }
    }
    plat_invalidate();
}

static void paint_menu(void)
{
    float w = 260, h = 12, x = U->menu_x, y = U->menu_y;
    int i;
    for (i = 0; i < U->menu_n; i++) {
        float tw = U->menu[i].sep ? 0 : u_textw(U->menu[i].label, 13.5f, 0) + 64;
        if (tw > w) w = tw;
        h += U->menu[i].sep ? 9 : 36;
    }
    if (w > U->W - 20) w = U->W - 20;
    if (x + w > U->W - 8) x = U->W - 8 - w;
    if (y + h > U->H - 8) y = y - h;
    if (y < 8) y = 8;
    u_zone(0, 0, U->W, U->H, Z_MENU_BACK, 0, CUR_ARROW);
    u_rrect(x + 2, y + 5, w, h, 10, A(0, 70));
    u_rrect(x, y, w, h, 10, A(mix(P.surf, P.text, P.dark ? 0.04f : 0.0f), 255));
    u_srect(x, y, w, h, 10, 1, A(P.line, 255));
    u_zone(x, y, w, h, Z_BLOCK, 0, CUR_ARROW);
    y += 6;
    for (i = 0; i < U->menu_n; i++) {
        MenuItem *m = &U->menu[i];
        uint32_t fg = !m->enabled ? P.dim : m->danger ? 0xE5484D : P.text;
        if (m->sep) { u_rect(x + 10, y + 4, w - 20, 1, A(P.line, 255)); y += 9; continue; }
        if (u_hot(Z_MENU_ITEM, i) && m->enabled) u_rrect(x + 5, y, w - 10, 34, 7, A(m->danger ? mix(P.surf, 0xE5484D, 0.18f) : P.hover, 255));
        if (m->icon) draw_icon(m->icon, x + 23, y + 17, 13, A(m->enabled ? (m->danger ? 0xE5484D : P.text2) : P.dim, 255));
        u_text(m->label, x + 42, y, w - 54, 34, 13.5f, 0, fg, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        if (m->enabled) u_zone(x + 5, y, w - 10, 34, Z_MENU_ITEM, i, CUR_HAND);
        y += 36;
    }
}

static void paint_toast(void)
{
    float a, w, x, y;
    if (U->now >= U->toast_until || !U->toast[0]) return;
    a = (float)((U->toast_until - U->now) / 300.0);
    if (a > 1) a = 1;
    if (a < 0.03f) return;
    w = u_textw(U->toast, 13.5f, 0) + 40;
    x = (U->W - w) / 2;
    y = U->H - 64;
    u_rrect(x, y, w, 40, 20, A(P.dark ? 0xF1F3F6 : 0x1C1F26, (int)(235 * a)));
    u_text(U->toast, x, y, w, 40, 13.5f, 0, A(P.dark ? 0x15171D : 0xFFFFFF, (int)(255 * a)), CV_CENTER | CV_VCENTER);
}

static void paint_tooltip(void)
{
    int i;
    const char *tip = NULL;
    float w, x, y;
    if (!U->hot_id || U->now - U->hot_since < 500 || U->drag_id) return;
    for (i = U->nz - 1; i >= 0; i--) if (U->z[i].id == U->hot_id && U->z[i].p == U->hot_p) { tip = U->z[i].tip; break; }
    if (!tip) return;
    w = u_textw(tip, 12.5f, 0) + 24;
    x = U->mx + 12;
    y = U->my + 22;
    if (x + w > U->W - 8) x = U->W - 8 - w;
    if (y + 30 > U->H - 8) y = U->my - 38;
    u_rrect(x, y, w, 30, 8, A(P.dark ? 0xF1F3F6 : 0x1C1F26, 240));
    u_text(tip, x, y, w, 30, 12.5f, 0, P.dark ? 0x15171D : 0xFFFFFF, CV_CENTER | CV_VCENTER);
}

/* ------------------------------------------------------------------ */
/* Paint                                                               */
/* ------------------------------------------------------------------ */
void set_view(int v)
{
    int old = U->view;
    if (v == old) return;
    if (old == VIEW_VIZ && U->viz_full) { U->viz_full = 0; plat_set_fullscreen(0); }
    U->view = v;   /* switch first: the shell asks ui_min_size() for the new view's limits */
    if (v == VIEW_MINI) { U->mini_prev_view = old; plat_set_mini(1, (int)(460 * U->s), (int)(124 * U->s)); }
    else if (old == VIEW_MINI) plat_set_mini(0, 0, 0);
    U->menu_open = U->dd_open = 0;
    if (v != VIEW_MAIN) U->drawer = 0;
    plat_invalidate();
}

void ui_paint(Ui *u, Canvas *c, int w, int h)
{
    U = u;
    u->c = c;
    u->W = w / u->s;
    u->H = h / u->s;
    u->nz = 0;
    nzclip = 0;
    make_palette();
    switch (u->view) {
    case VIEW_VIZ: viz_paint(); break;
    case VIEW_MINI: paint_background(); mini_paint(); break;
    case VIEW_EDITOR: paint_background(); editor_paint(); break;
    default:
        paint_background();
        paint_main();
        if (u->drawer) paint_drawer();
        break;
    }
    if (u->view == VIEW_MAIN && u->tour_step >= 0) tour_paint();
    if (u->dd_open) paint_dropdown();
    if (u->picker >= 0) paint_picker();
    if (u->dlg) paint_dialog();
    if (u->menu_open) paint_menu();
    paint_tooltip();
    paint_toast();
}

void ui_min_size(Ui *u, int *w, int *h)
{
    if (u->view == VIEW_MINI) { *w = (int)(360 * u->s); *h = (int)(110 * u->s); return; }
    *w = (int)(780 * u->s);
    *h = (int)(640 * u->s);
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */
static Zone *zone_at(float x, float y)
{
    int i;
    for (i = U->nz - 1; i >= 0; i--) {
        Zone *z = &U->z[i];
        if (x >= z->x && x < z->x + z->w && y >= z->y && y < z->y + z->h) return z;
    }
    return NULL;
}

int ui_drag_area(Ui *u, int px, int py)
{
    U = u;
    if (u->view != VIEW_MINI) return 0;
    return zone_at(px / u->s, py / u->s) == NULL;
}

static void theme_slider_set(int id, float v)
{
    Theme *t = &U->th;
    v = clampf(v, 0, 1);
    switch (id) {
    case TS_RADIUS: t->radius = v; break;
    case TS_FONTSIZE: t->font_scale = 0.85f + 0.45f * v; break;
    case TS_DIM: t->dim = v; break;
    case TS_BLUR: t->blur = v; break;
    case TS_OPACITY: t->opacity = 0.7f + 0.3f * v; break;
    }
    theme_changed();
}

static void drag_update(float x, float y)
{
    float v = clampf((x - U->drag_x) / U->drag_w, 0, 1);
    switch (U->drag_id) {
    case Z_SLIDER: set_slider(U->drag_p, v); break;
    case Z_TSLIDER: theme_slider_set(U->drag_p, v); break;
    case Z_TM_SLIDER: timer_drag(U->drag_id, U->drag_p, v); break;
    case Z_ED_SLIDER: editor_drag(U->drag_id, U->drag_p, v); break;
    case Z_VIZ_SLIDER: viz_drag(U->drag_id, U->drag_p, v); break;
    case Z_PICK_SV:
        U->pk_s = v;
        U->pk_v = 1 - clampf((y - U->drag_y) / U->drag_h, 0, 1);
        picker_set_color();
        break;
    case Z_PICK_HUE:
        U->pk_h = clampf(v, 0, 0.9999f);
        picker_set_color();
        break;
    }
}

static void begin_drag(Zone *z, float x, float y)
{
    U->drag_id = z->id;
    U->drag_p = z->p;
    U->drag_x = z->x; U->drag_y = z->y; U->drag_w = z->w; U->drag_h = z->h;
    if (z->id == Z_PICK_SV || z->id == Z_PICK_HUE) { U->drag_x += 6; U->drag_y += 6; U->drag_w -= 12; U->drag_h -= 12; }
    else { U->drag_x += 10; U->drag_w -= 20; }
    plat_capture(1);
    drag_update(x, y);
}

static void do_button(int b)
{
    char path[1024];
    switch (b) {
    case BTN_SAVE_THEME:
        open_dialog(DLG_SAVE_THEME, "Save as my theme", "Give it a name. Saving with an existing name replaces it.", "Save", 1,
                    strcmp(U->th.name, "Custom") ? U->th.name : "My theme", 0, 0);
        break;
    case BTN_IMPORT:
        if (plat_open_file(path, sizeof(path), 1)) {
            static char buf[8192];
            Theme t;
            int n = plat_read_file(path, buf, sizeof(buf) - 1);
            if (n > 0) {
                buf[n] = 0;
                if (theme_from_text(buf, &t)) {
                    int i;
                    for (i = 0; i < U->nmine; i++) if (!strcmp(U->mine[i].name, t.name)) break;
                    if (i == U->nmine && U->nmine < MAX_MINE) U->nmine++;
                    if (i < MAX_MINE) U->mine[i] = t;
                    save_mine();
                    U->th = t;
                    theme_changed();
                    toast("Theme imported");
                } else toast("That file isn't a Mood Music theme");
            }
        }
        break;
    case BTN_EXPORT: {
        char name[80];
        snprintf(name, sizeof(name), "%s.moodtheme", U->th.name);
        if (plat_save_file(path, sizeof(path), 1, name)) {
            char txt[1500];
            theme_to_text(&U->th, txt, sizeof(txt));
            toast(plat_write_file(path, txt) ? "Theme exported" : "Couldn't save the file");
        }
        break;
    }
    case BTN_RESET: apply_theme(&PRESETS[0]); U->th.image[0] = 0; theme_changed(); toast("Theme reset to Midnight"); break;
    case BTN_IMAGE:
        if (plat_open_file(path, sizeof(path), 0)) {
            if (strlen(path) >= sizeof(U->th.image)) { toast("That file's location is too long. Move the image to a shorter folder path."); break; }
            snprintf(U->th.image, sizeof(U->th.image), "%s", path);
            U->bgimg_path[0] = 0;
            theme_changed();
        }
        break;
    case BTN_IMAGE_REMOVE: U->th.image[0] = 0; theme_changed(); break;
    case BTN_TOUR: close_drawer(); U->drawer = 0; tour_start(); break;
    case BTN_SOURCE: plat_open_url(SOURCE_URL); break;
    case BTN_DONATE: plat_open_url(DONATE_URL); toast("Opening Ko-fi in your browser. Thank you!"); break;
    }
    plat_invalidate();
}

static Field *field_by_id(int id) { return id == 0 ? &U->hex : id == 1 ? &U->name : id == 2 ? &U->ed_name : &U->ed_desc; }

static void open_tabs_more(int first_hidden)
{
    int i;
    dd_open_list(DD_TABS_MORE, U->tab_more_x, 128, 220, U->tab, 0);
    for (i = first_hidden; i <= U->ntabs; i++) dd_add(i < U->ntabs ? U->tabs[i].name : "Favorites", i);
}

void ui_mouse_down(Ui *u, int px, int py, int right, int dbl)
{
    float x, y;
    Zone *z;
    U = u;
    x = px / u->s; y = py / u->s;
    u->last_input = u->now;
    u->hot_since = u->now + 1e12;   /* no tooltip after a click until the pointer moves to something else */
    z = zone_at(x, y);
    if (!z) { if (u->focus) { u->focus = NULL; plat_invalidate(); } return; }
    if (u->focus && z->id != Z_FIELD) {
        if (u->focus == &u->hex) picker_from_hex();
        u->focus = NULL;
    }
    if (right) {
        if (z->id == Z_CARD) open_card_menu(z->p, x, y);
        else if (z->id == Z_TAB && z->p < u->ntabs) open_tab_menu(z->p, x, y);
        else if (z->id == Z_MENU_BACK) { u->menu_open = 0; plat_invalidate(); }
        return;
    }
    if (z->id >= Z_TM_BTN && z->id <= Z_TM_SEG) { timer_click(z, x, y, dbl); plat_invalidate(); return; }
    if (z->id >= Z_ED_AREA && z->id <= Z_ED_SEG) { editor_click(z, x, y, dbl); plat_invalidate(); return; }
    if (z->id >= Z_VIZ_AREA && z->id <= Z_VIZ_TOGGLE) { viz_click(z, x, y, dbl); plat_invalidate(); return; }
    if (z->id == Z_MINI_BTN) { mini_click(z); plat_invalidate(); return; }
    if (z->id == Z_TOUR_BTN || z->id == Z_TOUR_BACK) { tour_click(z); plat_invalidate(); return; }
    switch (z->id) {
    case Z_TAB: u->tab = z->p; u->grid_scroll = u->grid_scroll_target = 0; save_settings(); break;
    case Z_TAB_MORE: open_tabs_more(z->p); break;
    case Z_TAB_ADD: open_dialog(DLG_NEW_TAB, "New tab", "Name the new tab. You can move any mood into it from its right-click menu.", "Create", 1, "", 0, -1); break;
    case Z_NEW_MOOD: editor_open(-1, u->mood); break;
    case Z_CARD:
        if (u->tab >= u->ntabs) play_favorite(u->tab_cards[z->p]);
        else choose_mood(u->tab_cards[z->p]);
        break;
    case Z_PLAY: set_playing(!u->playing); break;
    case Z_CHIP: click_chip(z->p); break;
    case Z_TIMER_PILL: open_drawer(DR_TIMER); break;
    case Z_SLIDER:
        if (dbl) { static const float DEF[NSLIDERS] = {0.7f, 0.5f, 0.5f, 0.5f}; set_slider(z->p, DEF[z->p]); save_settings(); }
        else begin_drag(z, x, y);
        break;
    case Z_HDR_BTN:
        switch (z->p) {
        case HB_THEME: open_drawer(DR_THEME); break;
        case HB_SETTINGS: open_drawer(DR_SETTINGS); break;
        case HB_TIMER: open_drawer(DR_TIMER); break;
        case HB_VIZ: set_view(VIEW_VIZ); break;
        case HB_MINI: set_view(VIEW_MINI); break;
        case HB_DONATE: plat_open_url(DONATE_URL); toast("Opening Ko-fi in your browser. Thank you!"); break;
        }
        break;
    case Z_BACKDROP: case Z_DRAWER_CLOSE: close_drawer(); break;
    case Z_TOGGLE:
        if (z->p == SET_MIN_TRAY) u->min_tray = !u->min_tray;
        else if (z->p == SET_CLOSE_TRAY) u->close_tray = !u->close_tray;
        else u->autoplay = !u->autoplay;
        save_settings();
        break;
    case Z_PRESET: apply_theme(&PRESETS[z->p]); break;
    case Z_MINE: apply_theme(&u->mine[z->p]); break;
    case Z_MINE_DEL:
        memmove(&u->mine[z->p], &u->mine[z->p + 1], sizeof(Theme) * (u->nmine - z->p - 1));
        u->nmine--;
        save_mine();
        toast("Theme deleted");
        break;
    case Z_COLOR: open_picker(z->p); break;
    case Z_SEG: {
        int seg = z->p / 16, opt = z->p % 16;
        if (seg == SEG_BGSTYLE) u->th.bg_style = opt;
        else if (seg == SEG_ACCENT) u->th.per_mood = opt == 0;
        else if (seg == SEG_CARD) u->th.card_style = opt;
        else u->th.viz = opt;
        theme_changed();
        break;
    }
    case Z_TSLIDER: begin_drag(z, x, y); break;
    case Z_DD_BOX:
        if (z->p == DD_FONT) {
            int i;
            if (u->dd_open && u->dd_owner == DD_FONT) { u->dd_open = 0; break; }
            dd_open_list(DD_FONT, z->x, z->y + z->h + 4, z->w, -1, 1);
            for (i = 0; i < u->nfonts; i++) { dd_add(u->fonts[i], i); if (!strcmp(u->fonts[i], u->th.font)) u->dd_sel = i; }
        } else editor_click(z, x, y, dbl);
        break;
    case Z_DD_BACK: u->dd_open = 0; break;
    case Z_DD_ITEM: dd_select(z->p); break;
    case Z_BUTTON: do_button(z->p); break;
    case Z_PICK_BACK: close_picker(1); break;
    case Z_PICK_SV: case Z_PICK_HUE: u->focus = NULL; begin_drag(z, x, y); break;
    case Z_PICK_SWATCH: rgb_to_hsv(SWATCHES[z->p], &u->pk_h, &u->pk_s, &u->pk_v); picker_set_color(); break;
    case Z_PICK_BTN: close_picker(z->p == 1); break;
    case Z_FIELD: {
        Field *f = field_by_id(z->p);
        if (u->focus == f) { f->all = 0; f->caret = f->len; }
        else { u->focus = f; f->all = 1; }
        u->caret_t = 0;
        break;
    }
    case Z_DLG_BACK: u->dlg = DLG_NONE; u->focus = NULL; break;
    case Z_DLG_BTN: if (z->p == 1) dialog_ok(); else { u->dlg = DLG_NONE; u->focus = NULL; } break;
    case Z_MENU_BACK: u->menu_open = 0; break;
    case Z_MENU_ITEM: menu_command(&u->menu[z->p]); break;
    default: break;
    }
    plat_invalidate();
}

void ui_mouse_move(Ui *u, int px, int py)
{
    float x, y;
    Zone *z;
    int id = Z_NONE, p = 0;
    U = u;
    x = px / u->s; y = py / u->s;
    if (fabsf(x - u->mx) > 0.5f || fabsf(y - u->my) > 0.5f) u->last_input = u->now;
    u->mx = x; u->my = y;
    if (u->drag_id) { drag_update(x, y); return; }
    z = zone_at(x, y);
    if (z) { id = z->id; p = z->p; }
    if (id != u->hot_id || p != u->hot_p) { u->hot_id = id; u->hot_p = p; u->hot_since = u->now; plat_invalidate(); }
}

void ui_mouse_up(Ui *u, int x, int y, int right)
{
    (void)x; (void)y; (void)right;
    U = u;
    if (u->drag_id) {
        int was = u->drag_id;
        u->drag_id = 0;
        plat_capture(0);
        if (was == Z_SLIDER) save_settings();
        else if (was == Z_TSLIDER) theme_changed();
        else if (was == Z_ED_SLIDER) editor_flush();
        else if (was == Z_TM_SLIDER) timer_save();
        else if (was == Z_VIZ_SLIDER) viz_save();
        plat_invalidate();
    }
}

void ui_mouse_leave(Ui *u)
{
    U = u;
    if (u->hot_id) { u->hot_id = 0; u->hot_p = 0; plat_invalidate(); }
}

void ui_wheel(Ui *u, int px, int py, float notches)
{
    float x = px / u->s, y = py / u->s;
    int i;
    U = u;
    u->last_input = u->now;
    for (i = u->nz - 1; i >= 0; i--) {
        Zone *z = &u->z[i];
        if (!(x >= z->x && x < z->x + z->w && y >= z->y && y < z->y + z->h)) continue;
        switch (z->id) {
        case Z_GRID: u->grid_scroll_target = clampf(u->grid_scroll_target - notches * 90, 0, u->grid_max); plat_invalidate(); return;
        case Z_DRAWER: u->drawer_scroll_target -= notches * 90; if (u->drawer_scroll_target < 0) u->drawer_scroll_target = 0; plat_invalidate(); return;
        case Z_DD_LIST: u->dd_scroll -= notches * 72; plat_invalidate(); return;
        case Z_ED_AREA: editor_wheel(notches); return;
        case Z_SLIDER: set_slider(z->p, u->slider[z->p] + notches * 0.05f); save_settings(); return;
        case Z_BACKDROP: case Z_MENU_BACK: case Z_PICK_BACK: case Z_DLG_BACK: case Z_DD_BACK: case Z_BLOCK: case Z_TOUR_BACK: return;
        }
    }
    if (u->view == VIEW_MINI) { set_slider(SL_VOL, u->slider[SL_VOL] + notches * 0.05f); save_settings(); }
}

int ui_key(Ui *u, int key, int ctrl, int shift)
{
    U = u;
    u->last_input = u->now;
    if (u->focus) {
        Field *f = u->focus;
        if (key == UK_ENTER) {
            if (f == &u->hex) { picker_from_hex(); u->focus = NULL; }
            else if (f == &u->name) dialog_ok();
            else u->focus = NULL;
            plat_invalidate();
            return 1;
        }
        if (key == UK_ESC) { u->focus = NULL; if (u->dlg) u->dlg = DLG_NONE; plat_invalidate(); return 1; }
        if (key == UK_TAB && (f == &u->ed_name || f == &u->ed_desc)) { u->focus = f == &u->ed_name ? &u->ed_desc : &u->ed_name; u->focus->all = 1; plat_invalidate(); return 1; }
        if (field_key(f, key, ctrl)) {
            if (f == &u->hex) picker_from_hex();
            else if (f == &u->ed_name || f == &u->ed_desc) editor_field_changed(f);
            u->caret_t = 0;
            plat_invalidate();
        }
        return 1;
    }
    if (key == UK_ESC && (u->menu_open || u->dd_open || u->dlg || u->picker >= 0)) {
        if (u->menu_open) u->menu_open = 0;
        else if (u->dd_open) u->dd_open = 0;
        else if (u->dlg) u->dlg = DLG_NONE;
        else close_picker(0);
        plat_invalidate();
        return 1;
    }
    if (key == UK_ENTER && u->picker >= 0) { close_picker(1); return 1; }
    if (key == UK_ENTER && u->dlg) { dialog_ok(); return 1; }
    if (u->menu_open || u->picker >= 0 || u->dlg || u->dd_open) return 0;
    if (u->view == VIEW_MAIN && u->tour_step >= 0) return tour_key(key);
    if (u->view == VIEW_EDITOR) return editor_key(key);
    if (u->view == VIEW_VIZ && viz_key(key)) return 1;
    if (key == UK_ESC) {
        if (u->view == VIEW_MINI) set_view(VIEW_MAIN);
        else if (u->drawer) close_drawer();
        plat_invalidate();
        return 1;
    }
    switch (key) {
    case UK_SPACE: set_playing(!u->playing); return 1;
    case 'N': click_chip(CH_NEXT); return 1;
    case 'V': if (u->view == VIEW_MAIN) set_view(VIEW_VIZ); return 1;
    case 'M': set_view(u->view == VIEW_MINI ? VIEW_MAIN : VIEW_MINI); return 1;
    case UK_UP: set_slider(SL_VOL, u->slider[SL_VOL] + 0.05f); save_settings(); return 1;
    case UK_DOWN: set_slider(SL_VOL, u->slider[SL_VOL] - 0.05f); save_settings(); return 1;
    }
    if (u->view != VIEW_MAIN) return 0;
    if (key == UK_TAB) { u->tab = (u->tab + (shift ? u->ntabs : 1)) % (u->ntabs + 1); u->grid_scroll = u->grid_scroll_target = 0; save_settings(); plat_invalidate(); return 1; }
    if (key >= '0' && key <= '9' && !u->drawer) {
        int idx = key == '0' ? 9 : key - '1';
        fill_tab_cards();
        if (idx < u->ncards) { if (u->tab >= u->ntabs) play_favorite(u->tab_cards[idx]); else choose_mood(u->tab_cards[idx]); }
        return 1;
    }
    return 0;
}

void ui_char(Ui *u, unsigned cp)
{
    char s[5];
    U = u;
    if (!u->focus || cp < 32 || cp == 127) return;
    if (u->focus == &u->hex && !((cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'f') || (cp >= 'A' && cp <= 'F') || cp == '#')) return;
    if (cp < 0x80) { s[0] = (char)cp; s[1] = 0; }
    else if (cp < 0x800) { s[0] = (char)(0xC0 | (cp >> 6)); s[1] = (char)(0x80 | (cp & 63)); s[2] = 0; }
    else if (cp < 0x10000) { s[0] = (char)(0xE0 | (cp >> 12)); s[1] = (char)(0x80 | ((cp >> 6) & 63)); s[2] = (char)(0x80 | (cp & 63)); s[3] = 0; }
    else { s[0] = (char)(0xF0 | (cp >> 18)); s[1] = (char)(0x80 | ((cp >> 12) & 63)); s[2] = (char)(0x80 | ((cp >> 6) & 63)); s[3] = (char)(0x80 | (cp & 63)); s[4] = 0; }
    if (u->focus == &u->hex && u->hex.len >= 7 && !u->hex.all) return;
    {   /* keep typed text within what will be stored (tab names are shorter) */
        int lim = u->focus == &u->ed_desc ? 90 : (u->focus == &u->name && (u->dlg == DLG_NEW_TAB || u->dlg == DLG_RENAME_TAB)) ? 28 : 44;
        if (u->focus != &u->hex && u->focus->len + (int)strlen(s) > lim && !u->focus->all) return;
    }
    field_insert(u->focus, s);
    if (u->focus == &u->hex) picker_from_hex();
    else if (u->focus == &u->ed_name || u->focus == &u->ed_desc) editor_field_changed(u->focus);
    u->caret_t = 0;
    plat_invalidate();
}

int ui_cursor(Ui *u)
{
    Zone *z;
    U = u;
    if (u->drag_id) return CUR_HAND;
    z = zone_at(u->mx, u->my);
    return z ? z->cur : CUR_ARROW;
}

/* ------------------------------------------------------------------ */
/* Tick                                                                */
/* ------------------------------------------------------------------ */
void ui_tick(Ui *u, double now)
{
    EngineInfo in;
    int i, dirty = 0;
    float lv;
    static double last_day = 0;
    U = u;
    u->now = now;
    engine_get_info(u->eng, &in);

    if (u->daytime && now - last_day > 30000) { last_day = now; update_daytime(); }
    if (u->shuffle && u->playing && u->view != VIEW_EDITOR) {
        if (u->songs && is_music_mix()) { if (in.in_gap && !u->last_gap) shuffle_now(); }
        else if (now >= u->next_shuffle) { shuffle_now(); schedule_shuffle(); }
    }
    u->last_gap = in.in_gap;
    timer_tick();
    if (u->view == VIEW_EDITOR) editor_flush_if_due();
    if (u->view == VIEW_VIZ) { viz_tick(); dirty = 1; }

    if (u->drawer) {
        float target = (float)u->drawer_target;
        if (fabsf(u->drawer_t - target) > 0.001f) {
            u->drawer_t += (target - u->drawer_t) * 0.35f + (target > u->drawer_t ? 0.02f : -0.02f);
            u->drawer_t = clampf(u->drawer_t, 0, 1);
            dirty = 1;
        }
        if (target == 0 && u->drawer_t <= 0.001f) { u->drawer = 0; u->drawer_t = 0; dirty = 1; }
        if (u->drawer == DR_TIMER && (u->tm_running || u->tm_waiting)) dirty = 1;
    }
    if (fabsf(u->grid_scroll - u->grid_scroll_target) > 0.3f) { u->grid_scroll += (u->grid_scroll_target - u->grid_scroll) * 0.35f; dirty = 1; }
    else u->grid_scroll = u->grid_scroll_target;
    if (fabsf(u->drawer_scroll - u->drawer_scroll_target) > 0.3f) { u->drawer_scroll += (u->drawer_scroll_target - u->drawer_scroll) * 0.35f; dirty = 1; }
    else u->drawer_scroll = u->drawer_scroll_target;
    if (fabsf(u->ed_scroll - u->ed_scroll_target) > 0.3f) { u->ed_scroll += (u->ed_scroll_target - u->ed_scroll) * 0.35f; dirty = 1; }
    else u->ed_scroll = u->ed_scroll_target;
    if (u->focus) { u->caret_t += 1.0f / 30.0f; dirty = 1; }
    if (u->toast[0] && now < u->toast_until + 50) dirty = 1;
    if (u->hot_id && now - u->hot_since > 480 && now - u->hot_since < 560) dirty = 1;
    if (u->tm_running) dirty = 1;

    lv = in.level * 5.0f;
    if (lv > 1) lv = 1;
    u->anim += 0.09f;
    for (i = 0; i < NBARS - 1; i++) u->bars[i] = u->bars[i + 1];
    {
        float wob = 0.75f + 0.25f * sinf(u->anim * 2.3f) * sinf(u->anim * 0.7f + 1.0f);
        u->bars[NBARS - 1] = u->bars[NBARS - 2] * 0.35f + (u->playing ? lv * wob : 0.0f) * 0.65f;
    }
    for (i = 0; i < NBARS; i++) if (u->bars[i] > 0.002f) break;
    if (u->playing || i < NBARS) dirty = 1;
    if (dirty) plat_invalidate();
}

int ui_frame_ms(Ui *u) { return u->view == VIEW_VIZ && !u->viz_gallery ? 16 : 33; }   /* gallery draws 21 effects: 30 fps */

/* ------------------------------------------------------------------ */
/* Create & shell queries                                              */
/* ------------------------------------------------------------------ */
Ui *ui_create(Engine *e, float scale)
{
    Ui *u = (Ui *)calloc(1, sizeof(Ui));
    static char buf[4096];
    int i, v;
    U = u;
    u->eng = e;
    u->s = scale;
    u->blend = u->blend2 = -1;
    u->picker = -1;
    u->tour_step = -1;
    u->ed_preview = -1;
    u->parts = PART_ALL;
    u->slider[SL_VOL] = 0.7f; u->slider[SL_AMB] = 0.5f; u->slider[SL_ENERGY] = 0.5f; u->slider[SL_TEMPO] = 0.5f;
    u->day_label = "";
    u->th = PRESETS[0];
    fix_theme(&u->th);

    load_custom_moods();

    v = plat_cfg_get_int("MoodV3", -1);
    if (v < 0) {   /* older versions numbered moods differently once Anime was added */
        v = plat_cfg_get_int("MoodV2", 0);
        if (v >= 14 && v < MOOD_COUNT - 1) v++;
    }
    u->mood = engine_mood_valid(v) ? v : 0;
    v = plat_cfg_get_int("Volume", 70); if (v >= 0 && v <= 100) u->slider[SL_VOL] = v / 100.0f;
    v = plat_cfg_get_int("Ambience", 50); if (v >= 0 && v <= 100) u->slider[SL_AMB] = v / 100.0f;
    v = plat_cfg_get_int("Energy", 50); if (v >= 0 && v <= 100) u->slider[SL_ENERGY] = v / 100.0f;
    v = plat_cfg_get_int("Tempo", 50); if (v >= 0 && v <= 100) u->slider[SL_TEMPO] = v / 100.0f;
    u->parts = plat_cfg_get_int("Parts", PART_ALL) & PART_ALL;
    u->lock = plat_cfg_get_int("Lock", 0) != 0;
    u->shuffle = plat_cfg_get_int("Shuffle", 0) != 0;
    u->daytime = plat_cfg_get_int("Daytime", 0) != 0;
    u->songs = plat_cfg_get_int("Songs", 0) != 0;
    u->min_tray = plat_cfg_get_int("MinToTray", 0) != 0;
    u->close_tray = plat_cfg_get_int("CloseToTray", 0) != 0;
    u->autoplay = plat_cfg_get_int("AutoPlay", 0) != 0;
    u->tour_done = plat_cfg_get_int("TourDone", 0) != 0;

    if (plat_cfg_get_str("FavoritesV3", buf, sizeof(buf))) {
        char *p = buf;
        while (*p && u->nfavs < MAX_FAVS) {
            Fav f;
            if (sscanf(p, "%d,%d,%d,%d,%d,%d", &f.mood, &f.blend, &f.blend2, &f.key, &f.bpm, &f.prog) == 6 && engine_mood_valid(f.mood) &&
                (f.blend == -1 || engine_mood_valid(f.blend)) && (f.blend2 == -1 || engine_mood_valid(f.blend2)))
                u->favs[u->nfavs++] = f;
            p = strchr(p, ';');
            if (!p) break;
            p++;
        }
    }

    if (plat_cfg_get_str("Theme", buf, sizeof(buf))) theme_from_text(buf, &u->th);
    load_mine();
    load_layout();
    v = plat_cfg_get_int("TabV2", -1);
    if (v < 0) v = plat_cfg_get_int("Tab", 0);
    u->tab = v >= 0 && v <= u->ntabs ? v : 0;
    for (i = 0; i < (int)(sizeof(FONT_CHOICES) / sizeof(FONT_CHOICES[0])) && u->nfonts < MAX_FONTS; i++)
        if (plat_font_installed(FONT_CHOICES[i])) snprintf(u->fonts[u->nfonts++], 48, "%s", FONT_CHOICES[i]);
    if (u->nfonts == 0) snprintf(u->fonts[u->nfonts++], 48, "Segoe UI");
    timer_load();
    viz_load();

    engine_set_mood(e, u->mood);
    for (i = 0; i < NSLIDERS; i++) apply_slider(i);
    engine_set_parts(e, u->parts);
    engine_set_lock(e, u->lock);
    engine_set_songs(e, u->songs);
    update_daytime();
    if (u->shuffle) schedule_shuffle();
    if (u->autoplay) set_playing(1);
    if (!u->tour_done) tour_start();
    return u;
}

void ui_set_scale(Ui *u, float s) { u->s = s; }
int ui_min_to_tray(Ui *u) { return u->min_tray; }
int ui_close_to_tray(Ui *u) { return u->close_tray; }
float ui_opacity(Ui *u) { return u->view == VIEW_VIZ ? 1.0f : u->th.opacity; }
unsigned ui_window_color(Ui *u) { return u->th.bg; }
int ui_is_dark(Ui *u) { return lum(u->th.bg) < 0.5f; }
int ui_playing(Ui *u) { return u->playing; }
void ui_toggle_play(Ui *u) { U = u; set_playing(!u->playing); }
void ui_next(Ui *u) { U = u; click_chip(CH_NEXT); }
void ui_now_playing(Ui *u, char *out, int n)
{
    char t[200], tm[32] = "";
    U = u;
    mix_title(u->mood, u->blend, u->blend2, t, sizeof(t));
    if (u->tm_running) { char f[16]; timer_format(f, sizeof(f)); snprintf(tm, sizeof(tm), " \xc2\xb7 %s %s", timer_phase_name(u->tm_phase), f); }
    snprintf(out, n, "Mood Music \xe2\x80\x94 %s%s%s", t, u->playing ? "" : " (paused)", tm);
}
void ui_leave_mini(Ui *u) { U = u; if (u->view == VIEW_MINI) set_view(u->mini_prev_view); }
int ui_view(Ui *u) { return u->view; }
