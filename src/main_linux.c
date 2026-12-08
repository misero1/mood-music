/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* main_linux.c - Mood Music for Linux: SDL2 window, input and audio; Cairo drawing.
 *
 * Settings live in ~/.config/moodmusic/settings.ini (XDG_CONFIG_HOME is respected).
 * File dialogs use zenity or kdialog when they are installed.
 */
#include <SDL2/SDL.h>
#include <cairo.h>
#include <fontconfig/fontconfig.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "engine.h"
#include "ui.h"
#include "canvas_cairo.h"

#define SAMPLE_RATE 44100

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int tex_w, tex_h;
static cairo_surface_t *surf;
static Engine *eng;
static Ui *ui;
static int dirty = 1, quit;
static float scale = 1, px_ratio = 1;   /* px_ratio: drawable pixels per window coordinate (Wayland / macOS style hi-dpi) */
static SDL_Cursor *cursors[3];
static int cur_cursor = -1;
static int mini, fullscreen;
static int normal_x, normal_y, normal_w, normal_h, normal_max;
static int sdl_precise_wheel;   /* runtime SDL >= 2.0.18 */
static void (*p_SetWindowAlwaysOnTop)(SDL_Window *, SDL_bool);   /* SDL >= 2.0.16, looked up at runtime */

static void set_topmost(int on)
{
    if (p_SetWindowAlwaysOnTop) p_SetWindowAlwaysOnTop(win, on ? SDL_TRUE : SDL_FALSE);
}

/* ------------------------------------------------------------------ */
/* settings file                                                       */
/* ------------------------------------------------------------------ */
typedef struct { char *key, *val; } Kv;
static Kv *kv;
static int nkv, cap_kv, cfg_dirty;
static Uint32 cfg_dirty_since;
static char cfg_dir[1024], cfg_path[1100];

static void cfg_init_paths(void)
{
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && x[0]) snprintf(cfg_dir, sizeof(cfg_dir), "%s/moodmusic", x);
    else snprintf(cfg_dir, sizeof(cfg_dir), "%s/.config/moodmusic", h ? h : ".");
    snprintf(cfg_path, sizeof(cfg_path), "%s/settings.ini", cfg_dir);
}
static void mkdirs(const char *path)
{
    char tmp[1024], *p;
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (p = tmp + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    mkdir(tmp, 0755);
}
static Kv *cfg_find(const char *k)
{
    int i;
    for (i = 0; i < nkv; i++) if (!strcmp(kv[i].key, k)) return &kv[i];
    return NULL;
}
static void cfg_put(const char *k, const char *v)
{
    Kv *e = cfg_find(k);
    if (e) {
        if (!strcmp(e->val, v)) return;
        {
            char *nv = strdup(v);
            if (!nv) return;
            free(e->val);
            e->val = nv;
        }
    } else {
        if (nkv == cap_kv) {
            int nc = cap_kv ? cap_kv * 2 : 64;
            Kv *nk = (Kv *)realloc(kv, sizeof(Kv) * nc);
            if (!nk) return;   /* out of memory: keep the settings we have */
            kv = nk;
            cap_kv = nc;
        }
        kv[nkv].key = strdup(k);
        kv[nkv].val = strdup(v);
        if (!kv[nkv].key || !kv[nkv].val) { free(kv[nkv].key); free(kv[nkv].val); return; }
        nkv++;
    }
    if (!cfg_dirty) cfg_dirty_since = SDL_GetTicks();
    cfg_dirty = 1;
}
static void cfg_load(void)
{
    FILE *f = fopen(cfg_path, "rb");
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    if (!f) return;
    while ((n = getline(&line, &cap, f)) > 0) {
        char *eq, *src, *dst;
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (!line[0] || line[0] == '#' || line[0] == '[') continue;
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        /* unescape \n and \\ */
        for (src = dst = eq + 1; *src; src++) {
            if (*src == '\\' && src[1] == 'n') { *dst++ = '\n'; src++; }
            else if (*src == '\\' && src[1] == '\\') { *dst++ = '\\'; src++; }
            else *dst++ = *src;
        }
        *dst = 0;
        cfg_put(line, eq + 1);
    }
    free(line);
    fclose(f);
    cfg_dirty = 0;
}
static void cfg_flush(void)
{
    char tmp[1200];
    FILE *f;
    int i;
    if (!cfg_dirty) return;
    mkdirs(cfg_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", cfg_path);
    f = fopen(tmp, "wb");
    if (!f) return;
    fprintf(f, "# Mood Music settings\n");
    for (i = 0; i < nkv; i++) {
        const char *p;
        fprintf(f, "%s=", kv[i].key);
        for (p = kv[i].val; *p; p++) {
            if (*p == '\n') fputs("\\n", f);
            else if (*p == '\\') fputs("\\\\", f);
            else if (*p != '\r') fputc(*p, f);
        }
        fputc('\n', f);
    }
    fclose(f);
    rename(tmp, cfg_path);
    cfg_dirty = 0;
}

int plat_cfg_get_str(const char *key, char *out, int n)
{
    Kv *e = cfg_find(key);
    if (!e) return 0;
    snprintf(out, n, "%s", e->val);
    return 1;
}
void plat_cfg_set_str(const char *key, const char *v) { cfg_put(key, v); }
int plat_cfg_str_len(const char *key) { Kv *e = cfg_find(key); return e ? (int)strlen(e->val) + 1 : 0; }
int plat_cfg_get_int(const char *key, int def)
{
    Kv *e = cfg_find(key);
    char *end;
    long v;
    if (!e) return def;
    v = strtol(e->val, &end, 10);
    return end == e->val ? def : (int)v;
}
void plat_cfg_set_int(const char *key, int v) { char b[32]; snprintf(b, sizeof(b), "%d", v); cfg_put(key, b); }

/* ------------------------------------------------------------------ */
/* platform services                                                   */
/* ------------------------------------------------------------------ */
void plat_invalidate(void) { dirty = 1; }
void plat_capture(int on) { SDL_CaptureMouse(on ? SDL_TRUE : SDL_FALSE); }
int plat_local_hour(void) { time_t t = time(NULL); struct tm lt; localtime_r(&t, &lt); return lt.tm_hour; }
int plat_today(void) { time_t t = time(NULL); struct tm lt; localtime_r(&t, &lt); return (lt.tm_year + 1900) * 400 + lt.tm_yday; }
int plat_has_tray(void) { return 0; }
void plat_open_url(const char *url)
{
    int (*open_url)(const char *) = NULL;
    void *self;
    pid_t pid;
    if (strncmp(url, "https://", 8)) return;   /* only ever open web links */
    self = SDL_LoadObject(NULL);   /* SDL_OpenURL exists from SDL 2.0.14 */
    if (self) open_url = (int (*)(const char *))SDL_LoadFunction(self, "SDL_OpenURL");
    if (open_url && open_url(url) == 0) return;
    pid = fork();   /* fallback: xdg-open, without a shell; double fork so no zombie is left behind */
    if (pid == 0) {
        if (fork() == 0) {
            setsid();
            execlp("xdg-open", "xdg-open", url, (char *)NULL);
            _exit(127);
        }
        _exit(0);
    }
    if (pid > 0) waitpid(pid, NULL, 0);
}

int plat_font_installed(const char *family)
{
    FcPattern *p = FcPatternCreate();
    FcObjectSet *os = FcObjectSetBuild(FC_FAMILY, (char *)0);
    FcFontSet *fs;
    int found = 0;
    FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)family);
    fs = FcFontList(NULL, p, os);
    if (fs) { found = fs->nfont > 0; FcFontSetDestroy(fs); }
    FcObjectSetDestroy(os);
    FcPatternDestroy(p);
    return found;
}

int plat_clipboard_get(char *out, int n)
{
    char *t = SDL_GetClipboardText();
    int ok = t && t[0];
    if (ok) snprintf(out, n, "%s", t);
    SDL_free(t);
    return ok;
}
void plat_clipboard_set(const char *s) { SDL_SetClipboardText(s); }

int plat_read_file(const char *path, char *buf, int n)
{
    FILE *f = fopen(path, "rb");
    int r;
    if (!f) return -1;
    r = (int)fread(buf, 1, n, f);
    fclose(f);
    return r;
}
int plat_write_file(const char *path, const char *data)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fputs(data, f) >= 0;
    return fclose(f) == 0 && ok;
}

static int have(const char *prog)
{
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "command -v %s >/dev/null 2>&1", prog);
    return system(cmd) == 0;
}
/* single-quote a string for the shell */
static void shq(const char *in, char *out, int n)
{
    int j = 0;
    out[j++] = '\'';
    for (; *in && j < n - 6; in++) {
        if (*in == '\'') { memcpy(out + j, "'\\''", 4); j += 4; }
        else out[j++] = *in;
    }
    out[j++] = '\'';
    out[j] = 0;
}
static int run_dialog(const char *cmd, char *out, int n)
{
    FILE *p = popen(cmd, "r");
    int ok = 0;
    if (!p) return 0;
    if (fgets(out, n, p)) {
        size_t l = strlen(out);
        while (l > 0 && (out[l - 1] == '\n' || out[l - 1] == '\r')) out[--l] = 0;
        ok = l > 0;
    }
    pclose(p);
    dirty = 1;
    return ok;
}
static void no_dialog_tool(void)
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Mood Music",
                             "To choose files, install zenity (GNOME and most desktops) or kdialog (KDE).", win);
}
int plat_open_file(char *out, int n, int kind)
{
    char cmd[1024];
    if (have("zenity"))
        snprintf(cmd, sizeof(cmd), "zenity --file-selection --title=%s --file-filter=%s 2>/dev/null",
                 kind == 0 ? "'Choose a background image'" : "'Import a theme'",
                 kind == 0 ? "'Images | *.png *.jpg *.jpeg *.bmp *.gif *.PNG *.JPG *.JPEG'" : "'Mood Music themes | *.moodtheme *.txt'");
    else if (have("kdialog"))
        snprintf(cmd, sizeof(cmd), "kdialog --getopenfilename \"$HOME\" %s 2>/dev/null",
                 kind == 0 ? "'*.png *.jpg *.jpeg *.bmp *.gif|Images'" : "'*.moodtheme *.txt|Mood Music themes'");
    else { no_dialog_tool(); return 0; }
    return run_dialog(cmd, out, n);
}
int plat_save_file(char *out, int n, int kind, const char *suggested)
{
    char cmd[1400], q[600], full[700];
    const char *h = getenv("HOME");
    (void)kind;
    snprintf(full, sizeof(full), "%s/%s", h ? h : ".", suggested);
    shq(full, q, sizeof(q));
    if (have("zenity")) snprintf(cmd, sizeof(cmd), "zenity --file-selection --save --confirm-overwrite --title='Export theme' --filename=%s 2>/dev/null", q);
    else if (have("kdialog")) snprintf(cmd, sizeof(cmd), "kdialog --getsavefilename %s '*.moodtheme|Mood Music themes' 2>/dev/null", q);
    else { no_dialog_tool(); return 0; }
    return run_dialog(cmd, out, n);
}

/* ------------------------------------------------------------------ */
/* window                                                              */
/* ------------------------------------------------------------------ */
static void apply_min_size(void)
{
    int w, h;
    ui_min_size(ui, &w, &h);
    SDL_SetWindowMinimumSize(win, (int)(w / px_ratio), (int)(h / px_ratio));
}

void plat_window_style_changed(void)
{
    if (win && !mini) SDL_SetWindowOpacity(win, ui_opacity(ui));
    dirty = 1;
}

static SDL_HitTestResult hit_test(SDL_Window *w, const SDL_Point *pt, void *data)
{
    (void)w; (void)data;
    if (!mini) return SDL_HITTEST_NORMAL;
    return ui_drag_area(ui, (int)(pt->x * px_ratio), (int)(pt->y * px_ratio)) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

void plat_set_mini(int on, int w, int h)
{
    if (on == mini) return;
    if (on) {
        Uint32 fl = SDL_GetWindowFlags(win);
        normal_max = (fl & SDL_WINDOW_MAXIMIZED) != 0;
        if (normal_max) SDL_RestoreWindow(win);
        SDL_GetWindowPosition(win, &normal_x, &normal_y);
        SDL_GetWindowSize(win, &normal_w, &normal_h);
        mini = 1;
        SDL_SetWindowMinimumSize(win, 200, 60);
        SDL_SetWindowBordered(win, SDL_FALSE);
        set_topmost(1);
        {
            int mw = plat_cfg_get_int("MiniW", (int)(w / px_ratio)), mh = plat_cfg_get_int("MiniH", (int)(h / px_ratio));
            int mx = plat_cfg_get_int("MiniX", -100000), my = plat_cfg_get_int("MiniY", -100000);
            SDL_SetWindowSize(win, mw, mh);
            if (mx > -100000) SDL_SetWindowPosition(win, mx, my);
            else {
                SDL_Rect r;
                SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &r);
                SDL_SetWindowPosition(win, r.x + r.w - mw - 24, r.y + r.h - mh - 24);
            }
        }
        SDL_SetWindowOpacity(win, 1.0f);
        apply_min_size();
    } else {
        int x, y, ww, hh;
        SDL_GetWindowPosition(win, &x, &y);
        SDL_GetWindowSize(win, &ww, &hh);
        plat_cfg_set_int("MiniX", x); plat_cfg_set_int("MiniY", y);
        plat_cfg_set_int("MiniW", ww); plat_cfg_set_int("MiniH", hh);
        mini = 0;
        set_topmost(0);
        SDL_SetWindowBordered(win, SDL_TRUE);
        SDL_SetWindowMinimumSize(win, 200, 100);
        SDL_SetWindowSize(win, normal_w, normal_h);
        SDL_SetWindowPosition(win, normal_x, normal_y);
        if (normal_max) SDL_MaximizeWindow(win);
        apply_min_size();
        SDL_SetWindowOpacity(win, ui_opacity(ui));
    }
    dirty = 1;
}

void plat_set_fullscreen(int on)
{
    fullscreen = on;
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    dirty = 1;
}

static void set_window_icon(void)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64, 64);
    cairo_t *cr = cairo_create(s);
    cairo_pattern_t *p = cairo_pattern_create_linear(0, 0, 64, 64);
    SDL_Surface *ic;
    cairo_pattern_add_color_stop_rgb(p, 0, 0.49, 0.61, 1.0);
    cairo_pattern_add_color_stop_rgb(p, 1, 0.95, 0.4, 0.62);
    cairo_new_sub_path(cr);
    cairo_arc(cr, 50, 14, 12, -1.5708, 0); cairo_arc(cr, 50, 50, 12, 0, 1.5708);
    cairo_arc(cr, 14, 50, 12, 1.5708, 3.1416); cairo_arc(cr, 14, 14, 12, 3.1416, 4.7124);
    cairo_close_path(cr);
    cairo_set_source(cr, p); cairo_fill(cr);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_arc(cr, 24, 44, 7, 0, 6.2832); cairo_fill(cr);
    cairo_arc(cr, 42, 40, 7, 0, 6.2832); cairo_fill(cr);
    cairo_rectangle(cr, 28, 16, 3.5, 29); cairo_fill(cr);
    cairo_rectangle(cr, 46, 12, 3.5, 29); cairo_fill(cr);
    cairo_move_to(cr, 28, 16); cairo_line_to(cr, 49.5, 12); cairo_line_to(cr, 49.5, 19); cairo_line_to(cr, 28, 23); cairo_close_path(cr); cairo_fill(cr);
    cairo_surface_flush(s);
    ic = SDL_CreateRGBSurfaceWithFormatFrom(cairo_image_surface_get_data(s), 64, 64, 32, cairo_image_surface_get_stride(s), SDL_PIXELFORMAT_ARGB8888);
    if (ic) { SDL_SetWindowIcon(win, ic); SDL_FreeSurface(ic); }
    cairo_pattern_destroy(p);
    cairo_destroy(cr);
    cairo_surface_destroy(s);
}

static void update_metrics(void)
{
    int ww, wh, dw, dh;
    const char *env;
    float s;
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetRendererOutputSize(ren, &dw, &dh);
    px_ratio = ww > 0 ? (float)dw / ww : 1;
    if (px_ratio < 1) px_ratio = 1;
    s = px_ratio;
    if ((env = getenv("MOODMUSIC_SCALE")) && atof(env) > 0.4) s = (float)atof(env);
    else if ((env = getenv("GDK_SCALE")) && atof(env) >= 1 && px_ratio == 1) s = (float)atof(env);
    else if ((env = getenv("QT_SCALE_FACTOR")) && atof(env) >= 1 && px_ratio == 1) s = (float)atof(env);
    if (s != scale) { scale = s; ui_set_scale(ui, scale); apply_min_size(); }
}

static void paint(void)
{
    int w, h;
    Canvas *c;
    SDL_GetRendererOutputSize(ren, &w, &h);
    if (w <= 0 || h <= 0) return;
    if (!tex || w != tex_w || h != tex_h) {
        if (tex) SDL_DestroyTexture(tex);
        if (surf) cairo_surface_destroy(surf);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        tex_w = w; tex_h = h;
    }
    c = cvc_begin(surf);
    ui_paint(ui, c, w, h);
    cvc_end(c);
    cairo_surface_flush(surf);
    SDL_UpdateTexture(tex, NULL, cairo_image_surface_get_data(surf), cairo_image_surface_get_stride(surf));
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    dirty = 0;
}

static void set_cursor(int c)
{
    if (c == cur_cursor || c < 0 || c > 2) return;
    cur_cursor = c;
    if (cursors[c]) SDL_SetCursor(cursors[c]);
}

/* ------------------------------------------------------------------ */
/* audio                                                               */
/* ------------------------------------------------------------------ */
static SDL_AudioDeviceID audio_dev;
static Uint32 audio_retry_at;

static void audio_cb(void *user, Uint8 *stream, int len)
{
    (void)user;
    engine_render(eng, (float *)stream, len / (int)(2 * sizeof(float)));
}

/* open the default output; called again if the device goes away (headphones unplugged, output switched) */
static int audio_open(int quiet)
{
    SDL_AudioSpec want, have_spec;
    SDL_zero(want);
    want.freq = SAMPLE_RATE;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have_spec, 0);
    if (!audio_dev) {
        if (!quiet) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Mood Music", "No sound device could be opened. Mood Music will keep trying.", win);
        audio_retry_at = SDL_GetTicks() + 2000;
        return 0;
    }
    SDL_PauseAudioDevice(audio_dev, 0);
    return 1;
}

/* ------------------------------------------------------------------ */
/* input                                                               */
/* ------------------------------------------------------------------ */
static int map_key(SDL_Keycode k)
{
    if (k >= SDLK_a && k <= SDLK_z) return 'A' + (k - SDLK_a);
    if (k >= SDLK_0 && k <= SDLK_9) return '0' + (k - SDLK_0);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return '1' + (k - SDLK_KP_1);
    switch (k) {
    case SDLK_KP_0: return '0';
    case SDLK_SPACE: return UK_SPACE;
    case SDLK_ESCAPE: return UK_ESC;
    case SDLK_TAB: return UK_TAB;
    case SDLK_RETURN: case SDLK_KP_ENTER: return UK_ENTER;
    case SDLK_BACKSPACE: return UK_BACK;
    case SDLK_DELETE: return UK_DEL;
    case SDLK_LEFT: return UK_LEFT;
    case SDLK_RIGHT: return UK_RIGHT;
    case SDLK_UP: return UK_UP;
    case SDLK_DOWN: return UK_DOWN;
    case SDLK_HOME: return UK_HOME;
    case SDLK_END: return UK_END;
    case SDLK_F11: return UK_F11;
    }
    return 0;
}

static void utf8_chars(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned cp;
        int n;
        if (*p < 0x80) { cp = *p; n = 1; }
        else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; n = 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; n = 3; }
        else { cp = *p & 0x07; n = 4; }
        {
            int i;
            for (i = 1; i < n && p[i]; i++) cp = (cp << 6) | (p[i] & 0x3F);
            p += i;
        }
        ui_char(ui, cp);
    }
}

static void save_placement(void)
{
    int x, y, w, h;
    Uint32 fl;
    if (mini || fullscreen) return;
    fl = SDL_GetWindowFlags(win);
    plat_cfg_set_int("WinMax", (fl & SDL_WINDOW_MAXIMIZED) != 0);
    if (fl & SDL_WINDOW_MAXIMIZED) return;
    SDL_GetWindowPosition(win, &x, &y);
    SDL_GetWindowSize(win, &w, &h);
    plat_cfg_set_int("WinX", x); plat_cfg_set_int("WinY", y);
    plat_cfg_set_int("WinW", w); plat_cfg_set_int("WinH", h);
}

static void handle(SDL_Event *e)
{
    int mx = 0, my = 0;
    switch (e->type) {
    case SDL_QUIT: quit = 1; break;
    case SDL_WINDOWEVENT:
        switch (e->window.event) {
        case SDL_WINDOWEVENT_SIZE_CHANGED: case SDL_WINDOWEVENT_RESIZED: case SDL_WINDOWEVENT_DISPLAY_CHANGED:
            update_metrics(); dirty = 1; break;
        case SDL_WINDOWEVENT_EXPOSED: case SDL_WINDOWEVENT_SHOWN: case SDL_WINDOWEVENT_RESTORED: dirty = 1; break;
        case SDL_WINDOWEVENT_LEAVE: ui_mouse_leave(ui); break;
        case SDL_WINDOWEVENT_CLOSE: quit = 1; break;
        }
        break;
    case SDL_MOUSEMOTION:
        ui_mouse_move(ui, (int)(e->motion.x * px_ratio), (int)(e->motion.y * px_ratio));
        set_cursor(ui_cursor(ui));
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (e->button.button == SDL_BUTTON_LEFT || e->button.button == SDL_BUTTON_RIGHT)
            ui_mouse_down(ui, (int)(e->button.x * px_ratio), (int)(e->button.y * px_ratio), e->button.button == SDL_BUTTON_RIGHT, e->button.clicks >= 2);
        set_cursor(ui_cursor(ui));
        break;
    case SDL_MOUSEBUTTONUP:
        if (e->button.button == SDL_BUTTON_LEFT || e->button.button == SDL_BUTTON_RIGHT)
            ui_mouse_up(ui, (int)(e->button.x * px_ratio), (int)(e->button.y * px_ratio), e->button.button == SDL_BUTTON_RIGHT);
        break;
    case SDL_MOUSEWHEEL: {
        float notches = (float)e->wheel.y;
#if SDL_VERSION_ATLEAST(2, 0, 18)
        if (sdl_precise_wheel) notches = e->wheel.preciseY;
#endif
        if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) notches = -notches;
        SDL_GetMouseState(&mx, &my);
        if (notches != 0) ui_wheel(ui, (int)(mx * px_ratio), (int)(my * px_ratio), notches);
        break;
    }
    case SDL_KEYDOWN: {
        SDL_Keycode k = e->key.keysym.sym;
        int ctrl = (e->key.keysym.mod & KMOD_CTRL) != 0, shift = (e->key.keysym.mod & KMOD_SHIFT) != 0, key;
        if (k == SDLK_AUDIOPLAY || k == SDLK_AUDIOSTOP) { ui_toggle_play(ui); break; }
        if (k == SDLK_AUDIONEXT) { ui_next(ui); break; }
        if (ctrl && k == SDLK_q) { quit = 1; break; }
        key = map_key(k);
        if (key) ui_key(ui, key, ctrl, shift);
        break;
    }
    case SDL_TEXTINPUT: utf8_chars(e->text.text); break;
    case SDL_AUDIODEVICEREMOVED:
        if (!e->adevice.iscapture && audio_dev && e->adevice.which == audio_dev) {
            SDL_CloseAudioDevice(audio_dev);
            audio_dev = 0;
            audio_retry_at = SDL_GetTicks() + 300;
        }
        break;
    case SDL_AUDIODEVICEADDED:
        if (!e->adevice.iscapture && !audio_dev) audio_retry_at = SDL_GetTicks();
        break;
    }
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(int argc, char **argv)
{
    Uint32 next_tick, last_paint = 0;
    char title[300], last_title[300] = "";
    int x, y, w, h;
    (void)argc; (void)argv;

    cfg_init_paths();
    cfg_load();
    FcInit();
    cvc_set_font_check(plat_font_installed);

    setenv("SDL_VIDEO_X11_WMCLASS", "moodmusic", 0);      /* matches StartupWMClass in moodmusic.desktop */
    setenv("SDL_VIDEO_WAYLAND_WMCLASS", "moodmusic", 0);
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_APP_NAME, "Mood Music");
#ifdef SDL_HINT_AUDIO_DEVICE_STREAM_NAME
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_NAME, "Mood Music");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "Mood Music: could not start SDL: %s\n", SDL_GetError());
        return 1;
    }
    eng = engine_create(SAMPLE_RATE, (unsigned)time(NULL));
    {
        SDL_version v;
        void *self = SDL_LoadObject(NULL);
        SDL_GetVersion(&v);
        sdl_precise_wheel = SDL_VERSIONNUM(v.major, v.minor, v.patch) >= SDL_VERSIONNUM(2, 0, 18);
        if (self) p_SetWindowAlwaysOnTop = (void (*)(SDL_Window *, SDL_bool))SDL_LoadFunction(self, "SDL_SetWindowAlwaysOnTop");
    }

    w = plat_cfg_get_int("WinW", 1040);
    h = plat_cfg_get_int("WinH", 760);
    x = plat_cfg_get_int("WinX", (int)SDL_WINDOWPOS_CENTERED);
    y = plat_cfg_get_int("WinY", (int)SDL_WINDOWPOS_CENTERED);
    win = SDL_CreateWindow("Mood Music", x, y, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN);
    if (!win) { fprintf(stderr, "Mood Music: could not open a window: %s\n", SDL_GetError()); return 1; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "Mood Music: no renderer: %s\n", SDL_GetError()); return 1; }
    set_window_icon();
    SDL_SetWindowHitTest(win, hit_test, NULL);

    ui = ui_create(eng, 1.0f);
    update_metrics();
    if (plat_cfg_get_int("WinMax", 0)) SDL_MaximizeWindow(win);
    SDL_ShowWindow(win);
    SDL_SetWindowOpacity(win, ui_opacity(ui));
    cursors[CUR_ARROW] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    cursors[CUR_HAND] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    cursors[CUR_IBEAM] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_IBEAM);
    SDL_StartTextInput();

    audio_open(0);

    next_tick = SDL_GetTicks();
    while (!quit) {
        SDL_Event e;
        Uint32 now = SDL_GetTicks();
        int wait = (int)(next_tick - now);
        if (wait < 0) wait = 0;
        if (dirty && wait > 7) wait = 7;
        if (SDL_WaitEventTimeout(&e, wait)) {
            handle(&e);
            while (SDL_PollEvent(&e)) handle(&e);
        }
        now = SDL_GetTicks();
        if ((int)(now - next_tick) >= 0) {
            int fm = ui_frame_ms(ui);
            ui_tick(ui, (double)now);
            next_tick += fm;
            if ((int)(now - next_tick) > 200) next_tick = now + fm;
            ui_now_playing(ui, title, sizeof(title));
            if (strcmp(title, last_title)) { SDL_SetWindowTitle(win, title); snprintf(last_title, sizeof(last_title), "%s", title); }
            set_cursor(ui_cursor(ui));
            if (cfg_dirty && SDL_GetTicks() - cfg_dirty_since > 1500) { save_placement(); cfg_flush(); }
            if (!audio_dev && audio_retry_at && (int)(SDL_GetTicks() - audio_retry_at) >= 0 && !audio_open(1))
                audio_retry_at = SDL_GetTicks() + 2000;
        }
        /* paint at most once every ~7 ms: a fast mouse can't make us redraw hundreds of times a second */
        {
            Uint32 fl = SDL_GetWindowFlags(win);
            /* in the background small animations redraw at 15 fps; the visualizer and the mini player stay smooth */
            Uint32 gap = (!(fl & SDL_WINDOW_INPUT_FOCUS) && !fullscreen && !mini && ui_view(ui) != 2) ? 66 : 7;
            if (dirty && !(fl & SDL_WINDOW_MINIMIZED) && SDL_GetTicks() - last_paint >= gap) { paint(); last_paint = SDL_GetTicks(); }
        }
    }

    if (mini) ui_leave_mini(ui);
    if (fullscreen) plat_set_fullscreen(0);
    save_placement();
    ui_save(ui);
    cfg_flush();
    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    engine_destroy(eng);
    return 0;
}
