/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* canvas_gdip.c - canvas.h implemented with GDI+ (flat API, declared here so the project stays plain C) */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "canvas.h"
#include "canvas_gdip.h"

typedef struct { float X, Y; } GpPointF;
typedef struct { float X, Y, Width, Height; } GpRectF;
typedef struct { UINT32 GdiplusVersion; void *DebugEventCallback; BOOL SuppressBackgroundThread; BOOL SuppressExternalCodecs; } GpStartupInput;

int WINAPI GdiplusStartup(ULONG_PTR *token, const GpStartupInput *input, void *output);
void WINAPI GdiplusShutdown(ULONG_PTR token);
int WINAPI GdipCreateFromHDC(HDC hdc, void **g);
int WINAPI GdipDeleteGraphics(void *g);
int WINAPI GdipSetSmoothingMode(void *g, int mode);
int WINAPI GdipSetPixelOffsetMode(void *g, int mode);
int WINAPI GdipSetTextRenderingHint(void *g, int mode);
int WINAPI GdipSetInterpolationMode(void *g, int mode);
int WINAPI GdipSetCompositingQuality(void *g, int q);
int WINAPI GdipCreateSolidFill(DWORD argb, void **brush);
int WINAPI GdipSetSolidFillColor(void *brush, DWORD argb);
int WINAPI GdipDeleteBrush(void *brush);
int WINAPI GdipFillRectangle(void *g, void *brush, float x, float y, float w, float h);
int WINAPI GdipFillEllipse(void *g, void *brush, float x, float y, float w, float h);
int WINAPI GdipCreatePath(int fillMode, void **path);
int WINAPI GdipDeletePath(void *path);
int WINAPI GdipResetPath(void *path);
int WINAPI GdipAddPathArc(void *path, float x, float y, float w, float h, float start, float sweep);
int WINAPI GdipAddPathRectangle(void *path, float x, float y, float w, float h);
int WINAPI GdipClosePathFigure(void *path);
int WINAPI GdipFillPath(void *g, void *brush, void *path);
int WINAPI GdipDrawPath(void *g, void *pen, void *path);
int WINAPI GdipCreatePen1(DWORD argb, float width, int unit, void **pen);
int WINAPI GdipDeletePen(void *pen);
int WINAPI GdipSetPenStartCap(void *pen, int cap);
int WINAPI GdipSetPenEndCap(void *pen, int cap);
int WINAPI GdipSetPenLineJoin(void *pen, int join);
int WINAPI GdipDrawLines(void *g, void *pen, const GpPointF *pts, int count);
int WINAPI GdipFillPolygon(void *g, void *brush, const GpPointF *pts, int count, int fillMode);
int WINAPI GdipCreateLineBrush(const GpPointF *p1, const GpPointF *p2, DWORD c1, DWORD c2, int wrap, void **brush);
int WINAPI GdipCreateFontFamilyFromName(const WCHAR *name, void *collection, void **family);
int WINAPI GdipDeleteFontFamily(void *family);
int WINAPI GdipCreateFont(const void *family, float size, int style, int unit, void **font);
int WINAPI GdipDeleteFont(void *font);
int WINAPI GdipCreateStringFormat(int flags, WORD lang, void **fmt);
int WINAPI GdipStringFormatGetGenericTypographic(void **fmt);
int WINAPI GdipCloneStringFormat(const void *fmt, void **clone);
int WINAPI GdipDeleteStringFormat(void *fmt);
int WINAPI GdipSetStringFormatAlign(void *fmt, int align);
int WINAPI GdipSetStringFormatLineAlign(void *fmt, int align);
int WINAPI GdipSetStringFormatTrimming(void *fmt, int trimming);
int WINAPI GdipSetStringFormatFlags(void *fmt, int flags);
int WINAPI GdipDrawString(void *g, const WCHAR *s, int len, const void *font, const GpRectF *rc, const void *fmt, const void *brush);
int WINAPI GdipMeasureString(void *g, const WCHAR *s, int len, const void *font, const GpRectF *rc, const void *fmt,
                             GpRectF *box, int *fitted, int *lines);
int WINAPI GdipSetClipRect(void *g, float x, float y, float w, float h, int mode);
int WINAPI GdipResetClip(void *g);
int WINAPI GdipLoadImageFromFile(const WCHAR *file, void **image);
int WINAPI GdipGetImageWidth(void *image, UINT *w);
int WINAPI GdipGetImageHeight(void *image, UINT *h);
int WINAPI GdipDisposeImage(void *image);
int WINAPI GdipCreateBitmapFromScan0(int w, int h, int stride, int format, BYTE *scan0, void **bitmap);
int WINAPI GdipGetImageGraphicsContext(void *image, void **g);
int WINAPI GdipDrawImageRect(void *g, void *image, float x, float y, float w, float h);
int WINAPI GdipDrawImageRectI(void *g, void *image, int x, int y, int w, int h);
int WINAPI GdipDrawImageRectRect(void *g, void *image, float dx, float dy, float dw, float dh,
                                 float sx, float sy, float sw, float sh, int unit, const void *attr, void *cb, void *cbdata);
int WINAPI GdipCreateImageAttributes(void **attr);
int WINAPI GdipSetImageAttributesWrapMode(void *attr, int wrap, DWORD argb, BOOL clamp);
int WINAPI GdipDisposeImageAttributes(void *attr);

#define PF_32ARGB 0x26200A
#define UNIT_PIXEL 2

struct CvImage {
    void *bmp;          /* GDI+ image */
    int w, h;
    void *cache;        /* cached cover-fit (and blurred) bitmap */
    int cw, ch;
    float cblur;
};

typedef struct { WCHAR name[64]; int px10, bold; void *font; } FontEntry;

#define MAX_FONTS 160
#define MAX_CLIP 8

struct Canvas {
    void *g;
    void *brush;
    void *path;
    void *fmt;
    FontEntry fonts[MAX_FONTS];
    int nfonts;
    WCHAR icon_font[64];
    float clip[MAX_CLIP][4];
    int nclip;
};

static ULONG_PTR g_token;
static Canvas g_canvas;

/* ---------------- helpers ---------------- */
static int utf8_to_w(const char *s, WCHAR *out, int n)
{
    int r = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n);
    if (r <= 0) { out[0] = 0; return 0; }
    return r - 1;
}

static int font_installed(const WCHAR *name)
{
    void *fam = NULL;
    if (GdipCreateFontFamilyFromName(name, NULL, &fam) == 0 && fam) { GdipDeleteFontFamily(fam); return 1; }
    return 0;
}

static void *get_font(Canvas *c, const char *family, float px, int bold)
{
    WCHAR name[64];
    int i, px10 = (int)(px * 10.0f + 0.5f);
    void *fam = NULL, *font = NULL;
    if (!strcmp(family, "icons")) wcscpy(name, c->icon_font);
    else utf8_to_w(family, name, 64);
    for (i = 0; i < c->nfonts; i++) {
        FontEntry *f = &c->fonts[i];
        if (f->px10 == px10 && f->bold == bold && !wcscmp(f->name, name)) return f->font;
    }
    if (GdipCreateFontFamilyFromName(name, NULL, &fam) != 0 || !fam) {   /* font missing: fall back */
        fam = NULL;
        if (GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &fam) != 0 || !fam)
            GdipCreateFontFamilyFromName(L"Arial", NULL, &fam);
    }
    GdipCreateFont(fam, px, bold ? 1 : 0, UNIT_PIXEL, &font);
    GdipDeleteFontFamily(fam);
    if (c->nfonts == MAX_FONTS) {   /* cache full: drop the oldest */
        GdipDeleteFont(c->fonts[0].font);
        memmove(&c->fonts[0], &c->fonts[1], sizeof(FontEntry) * (MAX_FONTS - 1));
        c->nfonts--;
    }
    wcscpy(c->fonts[c->nfonts].name, name);
    c->fonts[c->nfonts].px10 = px10;
    c->fonts[c->nfonts].bold = bold;
    c->fonts[c->nfonts].font = font;
    c->nfonts++;
    return font;
}

static void set_brush(Canvas *c, uint32_t argb) { GdipSetSolidFillColor(c->brush, argb); }

static void round_path(Canvas *c, float x, float y, float w, float h, float r)
{
    float d;
    GdipResetPath(c->path);
    if (r < 0.5f) { GdipAddPathRectangle(c->path, x, y, w, h); return; }
    d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    GdipAddPathArc(c->path, x, y, d, d, 180, 90);
    GdipAddPathArc(c->path, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(c->path, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArc(c->path, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(c->path);
}

/* ---------------- lifecycle ---------------- */
void cvg_startup(void)
{
    GpStartupInput in = {1, NULL, FALSE, FALSE};
    GdiplusStartup(&g_token, &in, NULL);
    memset(&g_canvas, 0, sizeof(g_canvas));
    GdipCreateSolidFill(0xFF000000, &g_canvas.brush);
    GdipCreatePath(0, &g_canvas.path);
    {
        void *tmp = NULL;
        GdipStringFormatGetGenericTypographic(&tmp);
        GdipCloneStringFormat(tmp, &g_canvas.fmt);
    }
    if (font_installed(L"Segoe Fluent Icons")) wcscpy(g_canvas.icon_font, L"Segoe Fluent Icons");
    else wcscpy(g_canvas.icon_font, L"Segoe MDL2 Assets");
}

void cvg_shutdown(void)
{
    int i;
    for (i = 0; i < g_canvas.nfonts; i++) GdipDeleteFont(g_canvas.fonts[i].font);
    GdipDeleteBrush(g_canvas.brush);
    GdipDeletePath(g_canvas.path);
    GdipDeleteStringFormat(g_canvas.fmt);
    GdiplusShutdown(g_token);
}

int cvg_font_installed(const char *family)
{
    WCHAR name[64];
    utf8_to_w(family, name, 64);
    return font_installed(name);
}

Canvas *cvg_begin(HDC dc)
{
    Canvas *c = &g_canvas;
    GdipCreateFromHDC(dc, &c->g);
    GdipSetSmoothingMode(c->g, 4);         /* anti-alias */
    GdipSetPixelOffsetMode(c->g, 4);       /* half: crisp edges */
    GdipSetTextRenderingHint(c->g, 5);     /* ClearType grid-fit */
    GdipSetCompositingQuality(c->g, 2);
    c->nclip = 0;
    return c;
}

void cvg_end(Canvas *c)
{
    GdipDeleteGraphics(c->g);
    c->g = NULL;
}

/* ---------------- shapes ---------------- */
void cv_fill_rect(Canvas *c, float x, float y, float w, float h, uint32_t argb)
{
    if (w <= 0 || h <= 0 || !(argb >> 24)) return;
    set_brush(c, argb);
    GdipFillRectangle(c->g, c->brush, x, y, w, h);
}

void cv_fill_round(Canvas *c, float x, float y, float w, float h, float r, uint32_t argb)
{
    if (w <= 0 || h <= 0 || !(argb >> 24)) return;
    round_path(c, x, y, w, h, r);
    set_brush(c, argb);
    GdipFillPath(c->g, c->brush, c->path);
}

void cv_stroke_round(Canvas *c, float x, float y, float w, float h, float r, float width, uint32_t argb)
{
    void *pen = NULL;
    if (w <= 0 || h <= 0 || !(argb >> 24)) return;
    round_path(c, x + width / 2, y + width / 2, w - width, h - width, r > width / 2 ? r - width / 2 : 0);
    GdipCreatePen1(argb, width, UNIT_PIXEL, &pen);
    GdipDrawPath(c->g, pen, c->path);
    GdipDeletePen(pen);
}

void cv_fill_circle(Canvas *c, float cx, float cy, float r, uint32_t argb)
{
    if (r <= 0 || !(argb >> 24)) return;
    set_brush(c, argb);
    GdipFillEllipse(c->g, c->brush, cx - r, cy - r, r * 2, r * 2);
}

void cv_fill_poly(Canvas *c, const float *xy, int n, uint32_t argb)
{
    static GpPointF pts[1100];   /* UI thread only */
    int i;
    if (n < 3) return;
    if (n > 1100) n = 1100;
    for (i = 0; i < n; i++) { pts[i].X = xy[2 * i]; pts[i].Y = xy[2 * i + 1]; }
    set_brush(c, argb);
    GdipFillPolygon(c->g, c->brush, pts, n, 0);
}

void cv_polyline(Canvas *c, const float *xy, int n, float width, uint32_t argb)
{
    static GpPointF pts[1100];   /* UI thread only */
    void *pen = NULL;
    int i;
    if (n < 2) return;
    if (n > 1100) n = 1100;
    for (i = 0; i < n; i++) { pts[i].X = xy[2 * i]; pts[i].Y = xy[2 * i + 1]; }
    GdipCreatePen1(argb, width, UNIT_PIXEL, &pen);
    GdipSetPenStartCap(pen, 2);
    GdipSetPenEndCap(pen, 2);
    GdipSetPenLineJoin(pen, 2);
    GdipDrawLines(c->g, pen, pts, n);
    GdipDeletePen(pen);
}

void cv_gradient_rect(Canvas *c, float x, float y, float w, float h, uint32_t a1, uint32_t a2, int diagonal)
{
    GpPointF p1, p2;
    void *br = NULL;
    if (w <= 0 || h <= 0) return;
    if (a1 == a2) { cv_fill_rect(c, x, y, w, h, a1); return; }
    p1.X = x - (diagonal == 2 ? 1 : 0); p1.Y = y - (diagonal == 2 ? 0 : 1);
    if (diagonal == 1) { p2.X = x + w + 1; p2.Y = y + h + 1; }
    else if (diagonal == 2) { p2.X = x + w + 1; p2.Y = y; }
    else { p2.X = x; p2.Y = y + h + 1; }
    GdipCreateLineBrush(&p1, &p2, a1, a2, 0, &br);
    GdipFillRectangle(c->g, br, x, y, w, h);
    GdipDeleteBrush(br);
}

/* ---------------- text ---------------- */
void cv_text(Canvas *c, const char *utf8, float x, float y, float w, float h,
             const char *family, float px, int bold, uint32_t argb, int flags)
{
    WCHAR buf[1024];
    GpRectF rc;
    int n, fl = 0x4000;   /* NoClip */
    if (!utf8 || !utf8[0] || w <= 0 || h <= 0) return;
    n = utf8_to_w(utf8, buf, 1024);
    rc.X = x; rc.Y = y; rc.Width = w; rc.Height = h;
    GdipSetStringFormatAlign(c->fmt, flags & 3);
    GdipSetStringFormatLineAlign(c->fmt, (flags & CV_VCENTER) ? 1 : 0);
    if (!(flags & CV_WRAP)) fl |= 0x1000;                    /* NoWrap */
    else fl |= 0x2000;                                       /* LineLimit */
    if (flags & CV_ELLIPSIS) { fl &= ~0x4000; GdipSetStringFormatTrimming(c->fmt, 3); }
    else GdipSetStringFormatTrimming(c->fmt, 0);
    fl |= 0x0800;   /* MeasureTrailingSpaces */
    GdipSetStringFormatFlags(c->fmt, fl);
    set_brush(c, argb);
    GdipDrawString(c->g, buf, n, get_font(c, family, px, bold), &rc, c->fmt, c->brush);
}

/* Text widths are asked for every frame (layout), so remember recent answers */
#define TW_N 1024
typedef struct { unsigned hash; float px; int bold; float w; char key[64], fam[48]; } TwEntry;
static TwEntry tw_cache[TW_N];
static unsigned tw_hash(const char *s, const char *f)
{
    unsigned h = 2166136261u;
    while (*s) h = (h ^ (unsigned char)*s++) * 16777619u;
    h ^= 0xFF;
    while (*f) h = (h ^ (unsigned char)*f++) * 16777619u;
    return h ? h : 1;
}

float cv_text_width(Canvas *c, const char *utf8, const char *family, float px, int bold)
{
    WCHAR buf[1024];
    GpRectF rc = {0, 0, 100000, 1000}, box = {0, 0, 0, 0};
    int n, cacheable;
    unsigned h = 0;
    TwEntry *te = NULL;
    if (!utf8 || !utf8[0]) return 0;
    cacheable = strlen(utf8) < sizeof(tw_cache[0].key) && strlen(family) < 48;
    if (cacheable) {
        h = tw_hash(utf8, family);
        te = &tw_cache[h % TW_N];
        if (te->hash == h && te->px == px && te->bold == bold && !strcmp(te->key, utf8) && !strcmp(te->fam, family)) return te->w;
    }
    n = utf8_to_w(utf8, buf, 1024);
    GdipSetStringFormatAlign(c->fmt, 0);
    GdipSetStringFormatLineAlign(c->fmt, 0);
    GdipSetStringFormatTrimming(c->fmt, 0);
    GdipSetStringFormatFlags(c->fmt, 0x1000 | 0x0800);
    GdipMeasureString(c->g, buf, n, get_font(c, family, px, bold), &rc, c->fmt, &box, NULL, NULL);
    if (te) {
        te->hash = h; te->px = px; te->bold = bold; te->w = box.Width;
        snprintf(te->key, sizeof(te->key), "%s", utf8);
        snprintf(te->fam, sizeof(te->fam), "%s", family);
    }
    return box.Width;
}

/* ---------------- clipping ---------------- */
void cv_clip(Canvas *c, float x, float y, float w, float h)
{
    if (c->nclip > 0) {   /* intersect with the current clip */
        float *p = c->clip[c->nclip - 1];
        float x2 = x + w, y2 = y + h;
        if (x < p[0]) x = p[0];
        if (y < p[1]) y = p[1];
        if (x2 > p[0] + p[2]) x2 = p[0] + p[2];
        if (y2 > p[1] + p[3]) y2 = p[1] + p[3];
        w = x2 - x; h = y2 - y;
        if (w < 0) w = 0;
        if (h < 0) h = 0;
    }
    if (c->nclip < MAX_CLIP) {
        c->clip[c->nclip][0] = x; c->clip[c->nclip][1] = y; c->clip[c->nclip][2] = w; c->clip[c->nclip][3] = h;
        c->nclip++;
    }
    GdipSetClipRect(c->g, x, y, w, h, 0);
}

void cv_unclip(Canvas *c)
{
    if (c->nclip > 0) c->nclip--;
    if (c->nclip > 0) {
        float *p = c->clip[c->nclip - 1];
        GdipSetClipRect(c->g, p[0], p[1], p[2], p[3], 0);
    } else GdipResetClip(c->g);
}

/* ---------------- images ---------------- */
CvImage *cv_image_load(const char *path)
{
    WCHAR w[1024];
    void *img = NULL;
    UINT iw = 0, ih = 0;
    CvImage *r;
    utf8_to_w(path, w, 1024);
    if (GdipLoadImageFromFile(w, &img) != 0 || !img) return NULL;
    GdipGetImageWidth(img, &iw);
    GdipGetImageHeight(img, &ih);
    if (!iw || !ih) { GdipDisposeImage(img); return NULL; }
    r = (CvImage *)calloc(1, sizeof(CvImage));
    r->bmp = img;
    r->w = (int)iw;
    r->h = (int)ih;
    return r;
}

CvImage *cv_image_from_pixels(int w, int h, const uint32_t *argb)
{
    void *bmp = NULL, *copy = NULL, *g = NULL;
    CvImage *r;
    /* Scan0 bitmaps reference the caller's memory, so draw into an owned bitmap */
    if (GdipCreateBitmapFromScan0(w, h, w * 4, PF_32ARGB, (BYTE *)argb, &bmp) != 0) return NULL;
    GdipCreateBitmapFromScan0(w, h, 0, PF_32ARGB, NULL, &copy);
    GdipGetImageGraphicsContext(copy, &g);
    GdipDrawImageRectI(g, bmp, 0, 0, w, h);
    GdipDeleteGraphics(g);
    GdipDisposeImage(bmp);
    r = (CvImage *)calloc(1, sizeof(CvImage));
    r->bmp = copy;
    r->w = w;
    r->h = h;
    return r;
}

void cv_image_free(CvImage *img)
{
    if (!img) return;
    if (img->cache) GdipDisposeImage(img->cache);
    GdipDisposeImage(img->bmp);
    free(img);
}

void cv_draw_image(Canvas *c, CvImage *img, float x, float y, float w, float h)
{
    if (!img) return;
    GdipSetInterpolationMode(c->g, 7);   /* high-quality bicubic */
    GdipDrawImageRect(c->g, img->bmp, x, y, w, h);
}

static void cover_src(CvImage *img, int w, int h, float *sx, float *sy, float *sw, float *sh)
{
    float ia = (float)img->w / img->h, ba = (float)w / h;
    if (ia > ba) { *sh = (float)img->h; *sw = *sh * ba; *sx = (img->w - *sw) / 2; *sy = 0; }
    else { *sw = (float)img->w; *sh = *sw / ba; *sx = 0; *sy = (img->h - *sh) / 2; }
}

void cv_draw_image_cover(Canvas *c, CvImage *img, float x, float y, float w, float h, float blur)
{
    int iw = (int)(w + 0.5f), ih = (int)(h + 0.5f);
    if (!img || iw <= 0 || ih <= 0) return;
    if (!img->cache || img->cw != iw || img->ch != ih || fabsf(img->cblur - blur) > 0.001f) {
        void *g = NULL, *attr = NULL;
        float sx, sy, sw, sh;
        if (img->cache) GdipDisposeImage(img->cache);
        img->cache = NULL;
        GdipCreateBitmapFromScan0(iw, ih, 0, PF_32ARGB, NULL, &img->cache);
        GdipGetImageGraphicsContext(img->cache, &g);
        GdipCreateImageAttributes(&attr);
        GdipSetImageAttributesWrapMode(attr, 3, 0, FALSE);   /* tile-flip: no dark edges when scaling */
        cover_src(img, iw, ih, &sx, &sy, &sw, &sh);
        if (blur > 0.01f) {
            /* blur = shrink a lot, then scale back up smoothly */
            int f = 2 + (int)(blur * 30.0f), smw = iw / f, smh = ih / f;
            void *small = NULL, *g2 = NULL;
            if (smw < 2) smw = 2;
            if (smh < 2) smh = 2;
            GdipCreateBitmapFromScan0(smw, smh, 0, PF_32ARGB, NULL, &small);
            GdipGetImageGraphicsContext(small, &g2);
            GdipSetInterpolationMode(g2, 6);
            GdipDrawImageRectRect(g2, img->bmp, 0, 0, (float)smw, (float)smh, sx, sy, sw, sh, UNIT_PIXEL, attr, NULL, NULL);
            GdipDeleteGraphics(g2);
            GdipSetInterpolationMode(g, 6);
            GdipSetPixelOffsetMode(g, 4);
            GdipDrawImageRectRect(g, small, 0, 0, (float)iw, (float)ih, 0, 0, (float)smw, (float)smh, UNIT_PIXEL, attr, NULL, NULL);
            GdipDisposeImage(small);
        } else {
            GdipSetInterpolationMode(g, 7);
            GdipDrawImageRectRect(g, img->bmp, 0, 0, (float)iw, (float)ih, sx, sy, sw, sh, UNIT_PIXEL, attr, NULL, NULL);
        }
        GdipDisposeImageAttributes(attr);
        GdipDeleteGraphics(g);
        img->cw = iw;
        img->ch = ih;
        img->cblur = blur;
    }
    GdipSetInterpolationMode(c->g, 5);   /* nearest: it is already the right size */
    GdipDrawImageRectI(c->g, img->cache, (int)x, (int)y, iw, ih);
}
