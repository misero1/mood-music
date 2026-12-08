/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef CANVAS_CAIRO_H
#define CANVAS_CAIRO_H
#include <cairo.h>
#include "canvas.h"
Canvas *cvc_begin(cairo_surface_t *s);
void    cvc_end(Canvas *c);
void    cvc_set_font_check(int (*fn)(const char *family));   /* optional: tells the canvas which fonts exist */
int     cvc_font_ok(const char *family);
#endif
