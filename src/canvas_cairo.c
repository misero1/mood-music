/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* canvas_cairo.c - canvas.h implemented with Cairo: the Linux renderer (and the headless screenshot tests) */
#include <cairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "canvas.h"
#include "canvas_cairo.h"
#ifndef CV_NO_STB
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_STDIO_FALLBACK
#include "third_party/stb_image.h"
#endif

struct Canvas { cairo_t *cr; int nclip; };
struct CvImage { cairo_surface_t *s; int w, h; };

static int (*g_font_ok)(const char *);
void cvc_set_font_check(int (*fn)(const char *)) { g_font_ok = fn; }
int cvc_font_ok(const char *f) { return g_font_ok ? g_font_ok(f) : 0; }

static void set_col(cairo_t *cr, uint32_t a)
{
    cairo_set_source_rgba(cr, ((a >> 16) & 255) / 255.0, ((a >> 8) & 255) / 255.0, (a & 255) / 255.0, (a >> 24) / 255.0);
}

Canvas *cvc_begin(cairo_surface_t *s)
{
    Canvas *c = calloc(1, sizeof(Canvas));
    c->cr = cairo_create(s);
    return c;
}
void cvc_end(Canvas *c) { cairo_destroy(c->cr); free(c); }

static void rpath(cairo_t *cr, double x, double y, double w, double h, double r)
{
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 0.5) { cairo_rectangle(cr, x, y, w, h); return; }
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
    cairo_close_path(cr);
}

void cv_fill_rect(Canvas *c, float x, float y, float w, float h, uint32_t a)
{
    if (w <= 0 || h <= 0) return;
    set_col(c->cr, a); cairo_rectangle(c->cr, x, y, w, h); cairo_fill(c->cr);
}
void cv_fill_round(Canvas *c, float x, float y, float w, float h, float r, uint32_t a)
{
    if (w <= 0 || h <= 0) return;
    set_col(c->cr, a); rpath(c->cr, x, y, w, h, r); cairo_fill(c->cr);
}
void cv_stroke_round(Canvas *c, float x, float y, float w, float h, float r, float width, uint32_t a)
{
    if (w <= 0 || h <= 0) return;
    set_col(c->cr, a); cairo_set_line_width(c->cr, width);
    rpath(c->cr, x + width / 2, y + width / 2, w - width, h - width, r > width / 2 ? r - width / 2 : 0);
    cairo_stroke(c->cr);
}
void cv_fill_circle(Canvas *c, float cx, float cy, float r, uint32_t a)
{
    set_col(c->cr, a); cairo_new_sub_path(c->cr); cairo_arc(c->cr, cx, cy, r, 0, 2 * M_PI); cairo_fill(c->cr);
}
void cv_fill_poly(Canvas *c, const float *xy, int n, uint32_t a)
{
    int i;
    set_col(c->cr, a);
    cairo_move_to(c->cr, xy[0], xy[1]);
    for (i = 1; i < n; i++) cairo_line_to(c->cr, xy[2 * i], xy[2 * i + 1]);
    cairo_close_path(c->cr); cairo_fill(c->cr);
}
void cv_polyline(Canvas *c, const float *xy, int n, float width, uint32_t a)
{
    int i;
    if (n < 2) return;
    set_col(c->cr, a); cairo_set_line_width(c->cr, width);
    cairo_set_line_cap(c->cr, CAIRO_LINE_CAP_ROUND); cairo_set_line_join(c->cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(c->cr, xy[0], xy[1]);
    for (i = 1; i < n; i++) cairo_line_to(c->cr, xy[2 * i], xy[2 * i + 1]);
    cairo_stroke(c->cr);
}
void cv_gradient_rect(Canvas *c, float x, float y, float w, float h, uint32_t a1, uint32_t a2, int diag)
{
    cairo_pattern_t *p = diag == 1 ? cairo_pattern_create_linear(x, y, x + w, y + h) : diag == 2 ? cairo_pattern_create_linear(x, y, x + w, y) : cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgba(p, 0, ((a1 >> 16) & 255) / 255.0, ((a1 >> 8) & 255) / 255.0, (a1 & 255) / 255.0, (a1 >> 24) / 255.0);
    cairo_pattern_add_color_stop_rgba(p, 1, ((a2 >> 16) & 255) / 255.0, ((a2 >> 8) & 255) / 255.0, (a2 & 255) / 255.0, (a2 >> 24) / 255.0);
    cairo_set_source(c->cr, p); cairo_rectangle(c->cr, x, y, w, h); cairo_fill(c->cr);
    cairo_pattern_destroy(p);
}

/* Windows font names people pick in the theme editor, mapped to something fontconfig understands */
static const char *map_face(const char *font)
{
    static const char *mono[] = {"Consolas", "Cascadia Code", "Courier New", "Lucida Console", NULL};
    static const char *serif[] = {"Georgia", "Cambria", "Palatino Linotype", "Times New Roman", "Gabriola", NULL};
    static const char *sans[] = {"Segoe UI", "Segoe UI Variable Display", "Bahnschrift", "Calibri", "Candara", "Corbel", "Tahoma",
                                 "Franklin Gothic Medium", "Trebuchet MS", "Verdana", NULL};
    int i;
    if (!font || !font[0]) return "sans-serif";
    for (i = 0; mono[i]; i++) if (!strcmp(font, mono[i])) return cvc_font_ok(font) ? font : "monospace";
    for (i = 0; serif[i]; i++) if (!strcmp(font, serif[i])) return cvc_font_ok(font) ? font : "serif";
    for (i = 0; sans[i]; i++) if (!strcmp(font, sans[i])) return cvc_font_ok(font) ? font : "sans-serif";
    return font;
}

static void prep_text(Canvas *c, const char *in, const char *font, float px, int bold, char *out, int n)
{
    strncpy(out, in, n - 1);
    out[n - 1] = 0;
    cairo_select_font_face(c->cr, map_face(font), CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(c->cr, px * 0.92);
}

float cv_text_width(Canvas *c, const char *s, const char *font, float px, int bold)
{
    char buf[1024];
    cairo_text_extents_t ex;
    if (!s || !s[0]) return 0;
    prep_text(c, s, font, px, bold, buf, sizeof(buf));
    cairo_text_extents(c->cr, buf, &ex);
    return ex.x_advance;
}

static void draw_line(Canvas *c, const char *s, float x, float y, float w, float h, int flags, float asc, float desc)
{
    cairo_text_extents_t ex;
    float tx = x, ty;
    char buf[1024];
    strncpy(buf, s, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    cairo_text_extents(c->cr, buf, &ex);
    if ((flags & CV_ELLIPSIS) && ex.x_advance > w) {
        int len = (int)strlen(buf);
        while (len > 0) {
            len--;
            while (len > 0 && ((unsigned char)buf[len] & 0xC0) == 0x80) len--;
            strcpy(buf + len, "\xe2\x80\xa6");
            cairo_text_extents(c->cr, buf, &ex);
            if (ex.x_advance <= w) break;
        }
    }
    if ((flags & 3) == CV_CENTER) tx = x + (w - ex.x_advance) / 2;
    else if ((flags & 3) == CV_RIGHT) tx = x + w - ex.x_advance;
    ty = (flags & CV_VCENTER) ? y + (h - (asc + desc)) / 2 + asc : y + asc;
    cairo_move_to(c->cr, tx, ty);
    cairo_show_text(c->cr, buf);
}

void cv_text(Canvas *c, const char *s, float x, float y, float w, float h, const char *font, float px, int bold, uint32_t a, int flags)
{
    char buf[1024];
    cairo_font_extents_t fe;
    if (!s || !s[0]) return;
    prep_text(c, s, font, px, bold, buf, sizeof(buf));
    cairo_font_extents(c->cr, &fe);
    set_col(c->cr, a);
    if (!(flags & CV_WRAP)) { draw_line(c, buf, x, y, w, h, flags, fe.ascent, fe.descent); return; }
    {   /* simple greedy word wrap */
        char line[1024] = "", word[256];
        const char *p = buf;
        float ly = y, lh = fe.height;
        while (*p) {
            int wl = 0;
            char test[1300];
            cairo_text_extents_t ex;
            while (*p == ' ') p++;
            while (*p && *p != ' ' && wl < 255) word[wl++] = *p++;
            word[wl] = 0;
            if (!wl) break;
            snprintf(test, sizeof(test), "%s%s%s", line, line[0] ? " " : "", word);
            cairo_text_extents(c->cr, test, &ex);
            if (ex.x_advance > w && line[0]) {
                if (ly + 2 * lh > y + h + 1) { strcat(line, " "); strcat(line, word); draw_line(c, line, x, ly, w, lh, (flags & 3) | CV_ELLIPSIS, fe.ascent, fe.descent); return; }
                draw_line(c, line, x, ly, w, lh, flags & 3, fe.ascent, fe.descent);
                ly += lh;
                strcpy(line, word);
            } else strcpy(line, test);
        }
        if (line[0]) draw_line(c, line, x, ly, w, lh, (flags & 3) | (flags & CV_ELLIPSIS), fe.ascent, fe.descent);
    }
}

void cv_clip(Canvas *c, float x, float y, float w, float h)
{
    cairo_save(c->cr);
    cairo_rectangle(c->cr, x, y, w, h);
    cairo_clip(c->cr);
    c->nclip++;
}
void cv_unclip(Canvas *c)
{
    if (c->nclip > 0) { cairo_restore(c->cr); c->nclip--; }
}

CvImage *cv_image_load(const char *path)
{
#ifndef CV_NO_STB
    int w, h, k, i;
    unsigned char *px = stbi_load(path, &w, &h, &k, 4);
    CvImage *r;
    uint32_t *argb;
    if (!px) return NULL;
    argb = (uint32_t *)malloc((size_t)w * h * 4);
    for (i = 0; i < w * h; i++) {   /* RGBA -> premultiplied ARGB */
        unsigned a = px[4 * i + 3];
        argb[i] = (a << 24) | ((px[4 * i] * a / 255) << 16) | ((px[4 * i + 1] * a / 255) << 8) | (px[4 * i + 2] * a / 255);
    }
    stbi_image_free(px);
    r = cv_image_from_pixels(w, h, argb);
    free(argb);
    return r;
#else
    cairo_surface_t *s = cairo_image_surface_create_from_png(path);
    CvImage *r;
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) { cairo_surface_destroy(s); return NULL; }
    r = calloc(1, sizeof(CvImage));
    r->s = s; r->w = cairo_image_surface_get_width(s); r->h = cairo_image_surface_get_height(s);
    return r;
#endif
}
CvImage *cv_image_from_pixels(int w, int h, const uint32_t *argb)
{
    CvImage *r = calloc(1, sizeof(CvImage));
    int y;
    r->s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    r->w = w; r->h = h;
    cairo_surface_flush(r->s);
    for (y = 0; y < h; y++)
        memcpy(cairo_image_surface_get_data(r->s) + y * cairo_image_surface_get_stride(r->s), argb + y * w, w * 4);
    cairo_surface_mark_dirty(r->s);
    return r;
}
void cv_image_free(CvImage *img) { if (img) { cairo_surface_destroy(img->s); free(img); } }
void cv_draw_image(Canvas *c, CvImage *img, float x, float y, float w, float h)
{
    if (!img) return;
    cairo_save(c->cr);
    cairo_translate(c->cr, x, y);
    cairo_scale(c->cr, w / img->w, h / img->h);
    cairo_set_source_surface(c->cr, img->s, 0, 0);
    cairo_paint(c->cr);
    cairo_restore(c->cr);
}
void cv_draw_image_cover(Canvas *c, CvImage *img, float x, float y, float w, float h, float blur)
{
    float ia, ba, sc, ox, oy;
    if (!img) return;
    ia = (float)img->w / img->h; ba = w / h;
    sc = ia > ba ? h / img->h : w / img->w;
    ox = x + (w - img->w * sc) / 2; oy = y + (h - img->h * sc) / 2;
    cairo_save(c->cr);
    cairo_rectangle(c->cr, x, y, w, h); cairo_clip(c->cr);
    if (blur > 0.01f) {   /* shrink then enlarge */
        int f = 2 + (int)(blur * 30), sw = (int)(w / f) + 1, sh = (int)(h / f) + 1;
        cairo_surface_t *small = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
        cairo_t *c2 = cairo_create(small);
        cairo_scale(c2, (double)sw / w, (double)sh / h);
        cairo_translate(c2, ox - x, oy - y);
        cairo_scale(c2, sc, sc);
        cairo_set_source_surface(c2, img->s, 0, 0);
        cairo_paint(c2);
        cairo_destroy(c2);
        cairo_translate(c->cr, x, y);
        cairo_scale(c->cr, w / sw, h / sh);
        cairo_set_source_surface(c->cr, small, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(c->cr), CAIRO_FILTER_GOOD);
        cairo_pattern_set_extend(cairo_get_source(c->cr), CAIRO_EXTEND_PAD);
        cairo_paint(c->cr);
        cairo_surface_destroy(small);
    } else {
        cairo_translate(c->cr, ox, oy);
        cairo_scale(c->cr, sc, sc);
        cairo_set_source_surface(c->cr, img->s, 0, 0);
        cairo_paint(c->cr);
    }
    cairo_restore(c->cr);
}
