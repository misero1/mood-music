/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_icons.c - the interface's icons, drawn as simple vector shapes so they look
 * the same on every platform and need no icon font. Coordinates are logical units. */
#include "ui_internal.h"

static void pl(const float *pts, int n, float lw, uint32_t c)
{
    float d[64];
    int i;
    if (n > 32) n = 32;
    for (i = 0; i < 2 * n; i++) d[i] = SC(pts[i]);
    cv_polyline(U->c, d, n, SC(lw), c);
}
static void poly(const float *pts, int n, uint32_t c)
{
    float d[128];
    int i;
    if (n > 64) n = 64;
    for (i = 0; i < 2 * n; i++) d[i] = SC(pts[i]);
    cv_fill_poly(U->c, d, n, c);
}

void u_line(float x1, float y1, float x2, float y2, float lw, uint32_t c)
{
    float p[4] = {x1, y1, x2, y2};
    pl(p, 2, lw, c);
}
void u_ring(float cx, float cy, float r, float lw, uint32_t c)
{
    if (r <= 0) return;
    cv_stroke_round(U->c, SC(cx - r - lw / 2), SC(cy - r - lw / 2), SC(2 * r + lw), SC(2 * r + lw), SC(r + lw / 2), SC(lw), c);   /* a native circle: far cheaper than a polyline */
}
void u_arc(float cx, float cy, float r, float a0, float a1, float lw, uint32_t c)
{
    float d[2 * 96];
    int i, n = (int)(fabsf(a1 - a0) / 6.2832f * 72) + 2;
    if (n > 96) n = 96;
    for (i = 0; i < n; i++) {
        float a = a0 + (a1 - a0) * i / (n - 1);
        d[2 * i] = SC(cx + cosf(a) * r);
        d[2 * i + 1] = SC(cy + sinf(a) * r);
    }
    cv_polyline(U->c, d, n, SC(lw), c);
}

/* draw icon centred at (cx, cy) fitting a box of `size` */
void draw_icon(int icon, float cx, float cy, float size, uint32_t c)
{
    float s = size / 2, lw = size * 0.11f;
    float x = cx, y = cy;
    if (lw < 1.2f) lw = 1.2f;
    switch (icon) {
    case ICN_PLAY: { float p[] = {x - s * .55f, y - s * .75f, x + s * .8f, y, x - s * .55f, y + s * .75f}; poly(p, 3, c); break; }
    case ICN_PAUSE:
        u_rrect(x - s * .65f, y - s * .7f, s * .45f, s * 1.4f, s * .12f, c);
        u_rrect(x + s * .2f, y - s * .7f, s * .45f, s * 1.4f, s * .12f, c);
        break;
    case ICN_NEXT: case ICN_SKIP: {
        float p[] = {x - s * .75f, y - s * .65f, x + s * .35f, y, x - s * .75f, y + s * .65f};
        poly(p, 3, c);
        u_rrect(x + s * .45f, y - s * .65f, s * .28f, s * 1.3f, s * .08f, c);
        break;
    }
    case ICN_PREV: {
        float p[] = {x + s * .75f, y - s * .65f, x - s * .35f, y, x + s * .75f, y + s * .65f};
        poly(p, 3, c);
        u_rrect(x - s * .73f, y - s * .65f, s * .28f, s * 1.3f, s * .08f, c);
        break;
    }
    case ICN_HEART: case ICN_HEART_FILL: {
        float p[2 * 40];
        int i;
        for (i = 0; i < 40; i++) {
            float t = i / 39.0f * 6.2832f, hx = 16 * powf(sinf(t), 3), hy = 13 * cosf(t) - 5 * cosf(2 * t) - 2 * cosf(3 * t) - cosf(4 * t);
            p[2 * i] = x + hx * s / 17.0f;
            p[2 * i + 1] = y - (hy + 2) * s / 17.0f;
        }
        if (icon == ICN_HEART_FILL) poly(p, 40, c);
        else pl(p, 40, lw, c);
        break;
    }
    case ICN_LOCK:
        u_rrect(x - s * .7f, y - s * .1f, s * 1.4f, s * 1.0f, s * .15f, c);
        u_arc(x, y - s * .15f, s * .45f, 3.1416f, 6.2832f, lw, c);
        u_line(x - s * .45f, y - s * .15f, x - s * .45f, y - s * .05f, lw, c);
        u_line(x + s * .45f, y - s * .15f, x + s * .45f, y - s * .05f, lw, c);
        break;
    case ICN_SHUFFLE: {
        float a[] = {x - s * .8f, y - s * .5f, x - s * .3f, y - s * .5f, x + s * .3f, y + s * .5f, x + s * .75f, y + s * .5f};
        float b[] = {x - s * .8f, y + s * .5f, x - s * .3f, y + s * .5f, x + s * .3f, y - s * .5f, x + s * .75f, y - s * .5f};
        float h1[] = {x + s * .5f, y - s * .78f, x + s * .8f, y - s * .5f, x + s * .5f, y - s * .22f};
        float h2[] = {x + s * .5f, y + s * .22f, x + s * .8f, y + s * .5f, x + s * .5f, y + s * .78f};
        pl(a, 4, lw, c); pl(b, 4, lw, c); pl(h1, 3, lw, c); pl(h2, 3, lw, c);
        break;
    }
    case ICN_SUN: {
        int i;
        u_circle(x, y, s * .38f, c);
        for (i = 0; i < 8; i++) {
            float a = i * 0.7854f;
            u_line(x + cosf(a) * s * .6f, y + sinf(a) * s * .6f, x + cosf(a) * s * .85f, y + sinf(a) * s * .85f, lw, c);
        }
        break;
    }
    case ICN_NOTE: {
        float f[] = {x + s * .15f, y + s * .45f, x + s * .15f, y - s * .8f, x + s * .7f, y - s * .5f};
        u_circle(x - s * .2f, y + s * .5f, s * .35f, c);
        pl(f, 3, lw, c);
        break;
    }
    case ICN_GEAR: {
        int i;
        for (i = 0; i < 8; i++) {
            float a = i * 0.7854f, ca = cosf(a), sa = sinf(a), w = s * .16f;
            float p[] = {x + ca * s * .55f - sa * w, y + sa * s * .55f + ca * w, x + ca * s * .9f - sa * w, y + sa * s * .9f + ca * w,
                         x + ca * s * .9f + sa * w, y + sa * s * .9f - ca * w, x + ca * s * .55f + sa * w, y + sa * s * .55f - ca * w};
            poly(p, 4, c);
        }
        u_ring(x, y, s * .52f, lw * 1.5f, c);
        u_ring(x, y, s * .18f, lw, c);
        break;
    }
    case ICN_PALETTE:
        u_ring(x, y, s * .8f, lw, c);
        u_circle(x - s * .3f, y - s * .3f, s * .14f, c);
        u_circle(x + s * .15f, y - s * .42f, s * .14f, c);
        u_circle(x + s * .42f, y - s * .02f, s * .14f, c);
        u_circle(x - s * .1f, y + s * .4f, s * .2f, c);
        break;
    case ICN_CLOSE:
        u_line(x - s * .6f, y - s * .6f, x + s * .6f, y + s * .6f, lw, c);
        u_line(x + s * .6f, y - s * .6f, x - s * .6f, y + s * .6f, lw, c);
        break;
    case ICN_CHECK: { float p[] = {x - s * .7f, y, x - s * .2f, y + s * .5f, x + s * .7f, y - s * .5f}; pl(p, 3, lw, c); break; }
    case ICN_DOWN: { float p[] = {x - s * .55f, y - s * .25f, x, y + s * .3f, x + s * .55f, y - s * .25f}; pl(p, 3, lw, c); break; }
    case ICN_RIGHT: { float p[] = {x - s * .25f, y - s * .55f, x + s * .3f, y, x - s * .25f, y + s * .55f}; pl(p, 3, lw, c); break; }
    case ICN_LEFT: { float p[] = {x + s * .25f, y - s * .55f, x - s * .3f, y, x + s * .25f, y + s * .55f}; pl(p, 3, lw, c); break; }
    case ICN_BACK: {
        float p[] = {x - s * .1f, y - s * .55f, x - s * .65f, y, x - s * .1f, y + s * .55f};
        pl(p, 3, lw, c);
        u_line(x - s * .6f, y, x + s * .7f, y, lw, c);
        break;
    }
    case ICN_ADD:
        u_line(x - s * .65f, y, x + s * .65f, y, lw, c);
        u_line(x, y - s * .65f, x, y + s * .65f, lw, c);
        break;
    case ICN_DELETE: {
        float b[] = {x - s * .5f, y - s * .4f, x - s * .38f, y + s * .8f, x + s * .38f, y + s * .8f, x + s * .5f, y - s * .4f};
        pl(b, 4, lw, c);
        u_line(x - s * .75f, y - s * .45f, x + s * .75f, y - s * .45f, lw, c);
        u_line(x - s * .2f, y - s * .7f, x + s * .2f, y - s * .7f, lw, c);
        u_line(x - s * .13f, y - s * .1f, x - s * .13f, y + s * .5f, lw * .8f, c);
        u_line(x + s * .13f, y - s * .1f, x + s * .13f, y + s * .5f, lw * .8f, c);
        break;
    }
    case ICN_IMPORT: case ICN_EXPORT: {
        float t[] = {x - s * .75f, y + s * .2f, x - s * .75f, y + s * .75f, x + s * .75f, y + s * .75f, x + s * .75f, y + s * .2f};
        pl(t, 4, lw, c);
        u_line(x, y - s * .8f, x, y + s * .35f, lw, c);
        if (icon == ICN_IMPORT) { float h[] = {x - s * .4f, y, x, y + s * .4f, x + s * .4f, y}; pl(h, 3, lw, c); }
        else { float h[] = {x - s * .4f, y - s * .4f, x, y - s * .8f, x + s * .4f, y - s * .4f}; pl(h, 3, lw, c); }
        break;
    }
    case ICN_RESET: {
        float h[] = {x - s * .8f, y - s * .7f, x - s * .65f, y - s * .2f, x - s * .15f, y - s * .35f};
        u_arc(x, y, s * .65f, 3.6f, 3.6f + 5.4f, lw, c);
        pl(h, 3, lw, c);
        break;
    }
    case ICN_IMAGE: {
        float m[] = {x - s * .8f, y + s * .55f, x - s * .25f, y - s * .05f, x + s * .1f, y + s * .3f, x + s * .35f, y + s * .1f, x + s * .8f, y + s * .55f};
        u_srect(x - s * .85f, y - s * .7f, s * 1.7f, s * 1.4f, s * .15f, lw, c);
        pl(m, 5, lw, c);
        u_circle(x + s * .35f, y - s * .3f, s * .14f, c);
        break;
    }
    case ICN_SAVE:
        u_srect(x - s * .75f, y - s * .75f, s * 1.5f, s * 1.5f, s * .15f, lw, c);
        u_rrect(x - s * .4f, y - s * .75f, s * .8f, s * .5f, s * .05f, c);
        u_rrect(x - s * .45f, y + s * .15f, s * .9f, s * .45f, s * .05f, c);
        break;
    case ICN_TIMER:
        u_ring(x, y + s * .1f, s * .7f, lw, c);
        u_line(x, y + s * .1f, x, y - s * .3f, lw, c);
        u_line(x, y + s * .1f, x + s * .3f, y + s * .25f, lw, c);
        u_line(x - s * .25f, y - s * .85f, x + s * .25f, y - s * .85f, lw, c);
        break;
    case ICN_WAVE: {
        float p[2 * 24];
        int i;
        for (i = 0; i < 24; i++) {
            float t = i / 23.0f;
            p[2 * i] = x - s * .85f + t * s * 1.7f;
            p[2 * i + 1] = y + sinf(t * 12.566f) * s * .55f * sinf(t * 3.1416f);
        }
        pl(p, 24, lw, c);
        break;
    }
    case ICN_MINI:
        u_srect(x - s * .85f, y - s * .65f, s * 1.7f, s * 1.3f, s * .15f, lw, c);
        u_rrect(x + s * .05f, y + s * .05f, s * .6f, s * .4f, s * .06f, c);
        break;
    case ICN_EXPAND: case ICN_FULLSCREEN: {
        float a[] = {x - s * .8f, y - s * .3f, x - s * .8f, y - s * .8f, x - s * .3f, y - s * .8f};
        float b[] = {x + s * .3f, y - s * .8f, x + s * .8f, y - s * .8f, x + s * .8f, y - s * .3f};
        float d[] = {x + s * .8f, y + s * .3f, x + s * .8f, y + s * .8f, x + s * .3f, y + s * .8f};
        float e[] = {x - s * .3f, y + s * .8f, x - s * .8f, y + s * .8f, x - s * .8f, y + s * .3f};
        pl(a, 3, lw, c); pl(b, 3, lw, c); pl(d, 3, lw, c); pl(e, 3, lw, c);
        break;
    }
    case ICN_GRID:
        u_rrect(x - s * .8f, y - s * .8f, s * .7f, s * .7f, s * .12f, c);
        u_rrect(x + s * .1f, y - s * .8f, s * .7f, s * .7f, s * .12f, c);
        u_rrect(x - s * .8f, y + s * .1f, s * .7f, s * .7f, s * .12f, c);
        u_rrect(x + s * .1f, y + s * .1f, s * .7f, s * .7f, s * .12f, c);
        break;
    case ICN_EDIT: {
        float p[] = {x + s * .45f, y - s * .8f, x + s * .8f, y - s * .45f, x - s * .35f, y + s * .7f, x - s * .8f, y + s * .8f, x - s * .7f, y + s * .35f};
        pl(p, 5, lw, c);
        u_line(x - s * .7f, y + s * .35f, x + s * .45f, y - s * .8f, lw, c);
        break;
    }
    case ICN_HELP:
        u_ring(x, y, s * .8f, lw, c);
        u_text("?", x - s, y - s, 2 * s, 2 * s, size * 0.9f / U->th.font_scale, 1, c, CV_CENTER | CV_VCENTER);
        break;
    case ICN_COPY:
        u_srect(x - s * .75f, y - s * .45f, s * 1.1f, s * 1.25f, s * .12f, lw, c);
        u_srect(x - s * .35f, y - s * .85f, s * 1.1f, s * 1.25f, s * .12f, lw, c);
        break;
    case ICN_SPARKLE: {
        float p[] = {x, y - s * .9f, x + s * .22f, y - s * .22f, x + s * .9f, y, x + s * .22f, y + s * .22f,
                     x, y + s * .9f, x - s * .22f, y + s * .22f, x - s * .9f, y, x - s * .22f, y - s * .22f};
        poly(p, 8, c);
        break;
    }
    case ICN_MOVE: {
        float a[] = {x - s * .3f, y - s * .5f, x + s * .2f, y, x - s * .3f, y + s * .5f};
        u_line(x - s * .8f, y, x + s * .15f, y, lw, c);
        pl(a, 3, lw, c);
        u_line(x + s * .7f, y - s * .7f, x + s * .7f, y + s * .7f, lw, c);
        break;
    }
    case ICN_COFFEE: {   /* a cup with a handle and a little steam */
        float cup[] = {x - s * .75f, y - s * .2f, x + s * .45f, y - s * .2f, x + s * .35f, y + s * .65f, x - s * .65f, y + s * .65f};
        poly(cup, 4, c);
        u_ring(x + s * .55f, y + s * .15f, s * .25f, lw, c);
        u_line(x - s * .35f, y - s * .45f, x - s * .25f, y - s * .85f, lw * .8f, c);
        u_line(x + s * .05f, y - s * .45f, x + s * .15f, y - s * .85f, lw * .8f, c);
        break;
    }
    default: break;
    }
}
