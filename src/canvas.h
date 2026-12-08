/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* canvas.h - the small drawing API the UI uses.
 * Implemented with GDI+ on Windows (canvas_gdip.c) and with Cairo for the
 * off-screen screenshot tests (test/canvas_cairo.c). Colours are 0xAARRGGBB.
 * Text is UTF-8. Font family "icons" means the system icon font
 * (Segoe Fluent Icons / Segoe MDL2 Assets on Windows).
 */
#ifndef MOODMUSIC_CANVAS_H
#define MOODMUSIC_CANVAS_H

#include <stdint.h>

typedef struct Canvas Canvas;
typedef struct CvImage CvImage;

enum {
    CV_LEFT = 0, CV_CENTER = 1, CV_RIGHT = 2,   /* horizontal alignment (low bits) */
    CV_VCENTER = 4,                             /* vertical centre in the box (else top) */
    CV_WRAP = 8,                                /* word wrap (else single line) */
    CV_ELLIPSIS = 16                            /* trim with "..." when it does not fit */
};

void  cv_fill_rect(Canvas *c, float x, float y, float w, float h, uint32_t argb);
void  cv_fill_round(Canvas *c, float x, float y, float w, float h, float r, uint32_t argb);
void  cv_stroke_round(Canvas *c, float x, float y, float w, float h, float r, float width, uint32_t argb);
void  cv_fill_circle(Canvas *c, float cx, float cy, float r, uint32_t argb);
void  cv_fill_poly(Canvas *c, const float *xy, int n, uint32_t argb);
void  cv_polyline(Canvas *c, const float *xy, int n, float width, uint32_t argb);
/* dir: 0 top-to-bottom, 1 diagonal, 2 left-to-right */
void  cv_gradient_rect(Canvas *c, float x, float y, float w, float h, uint32_t argb1, uint32_t argb2, int dir);
void  cv_text(Canvas *c, const char *utf8, float x, float y, float w, float h,
              const char *font, float px, int bold, uint32_t argb, int flags);
float cv_text_width(Canvas *c, const char *utf8, const char *font, float px, int bold);
void  cv_clip(Canvas *c, float x, float y, float w, float h);   /* nests: intersects with current clip */
void  cv_unclip(Canvas *c);

CvImage *cv_image_load(const char *path_utf8);
CvImage *cv_image_from_pixels(int w, int h, const uint32_t *argb);
void     cv_image_free(CvImage *img);
void     cv_draw_image(Canvas *c, CvImage *img, float x, float y, float w, float h);
/* scale to cover the box (cropping), optionally blurred (0..1); results are cached */
void     cv_draw_image_cover(Canvas *c, CvImage *img, float x, float y, float w, float h, float blur);

#endif
