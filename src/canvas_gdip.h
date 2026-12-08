/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* canvas_gdip.h - Windows-only entry points of the GDI+ canvas */
#ifndef MOODMUSIC_CANVAS_GDIP_H
#define MOODMUSIC_CANVAS_GDIP_H
#include <windows.h>
#include "canvas.h"

void    cvg_startup(void);
void    cvg_shutdown(void);
Canvas *cvg_begin(HDC dc);
void    cvg_end(Canvas *c);
int     cvg_font_installed(const char *family);

#endif
