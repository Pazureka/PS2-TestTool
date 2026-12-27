#ifndef GFX_H
#define GFX_H
#include <gsKit.h>
#include <dmaKit.h>
#include "art.h"

#define SMALLF_H 15
#define MAINF_H 18
#define DESIGN_H 448

#define RGB(r, g, b) (((r) << 16) | ((g) << 8) | (b))
#define C_BG     RGB(14, 18, 28)
#define C_PANEL  RGB(30, 37, 54)
#define C_BODY   RGB(44, 53, 75)
#define C_WELL   RGB(35, 42, 61)
#define C_SEAM   RGB(66, 78, 106)
#define C_IDLE   RGB(24, 29, 43)
#define C_LINE   RGB(98, 112, 146)
#define C_TEXT   RGB(232, 236, 245)
#define C_DIM    RGB(160, 172, 198)
#define C_ON     RGB(255, 184, 48)
#define C_SEEN   RGB(72, 206, 138)
#define C_BAD    RGB(255, 112, 96)
#define C_PAPER  RGB(236, 238, 242)
#define C_INK    RGB(24, 29, 43)
#define C_INK2   RGB(84, 92, 112)

extern GSGLOBAL *gs;
extern int oy;

void gfx_init(void);
void gfx_signal(int mode, int interlace, int field, int height);
void gfx_ui(void);
void rect(int x, int y, int w, int h, int c);
void line(float x1, float y1, float x2, float y2, int c);
void triangle(float x1, float y1, float x2, float y2, float x3, float y3, int c, int alpha);
void sprite(const Sprite *s, int x, int y, int c);
void sprite_c(const Sprite *s, int cx, int cy, int c);
int  text_w(const Glyph *f, const char *t);
void text(const Glyph *f, int x, int y, int c, const char *t);
void text_c(const Glyph *f, int cx, int y, int c, const char *t);
void text_r(const Glyph *f, int rx, int y, int c, const char *t);
#endif
