#include <malloc.h>
#include "gfx.h"

GSGLOBAL *gs;
int oy;
static GSTEXTURE tex;

static u64 flat(int c, int a) { return GS_SETREG_RGBAQ(c >> 16, (c >> 8) & 255, c & 255, a, 0); }
static u64 tint(int c) { return GS_SETREG_RGBAQ((c >> 16) / 2, ((c >> 8) & 255) / 2, (c & 255) / 2, 0x80, 0); }

static int ui_mode, ui_h;

static void start_screen(void)
{
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    gsKit_set_test(gs, GS_ZTEST_OFF);
    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
}

void gfx_init(void)
{
    int i;

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    gs = gsKit_init_global();
#ifdef FORCE_PAL
    gs->Mode = GS_MODE_PAL; gs->Height = 512;
#endif
    ui_mode = gs->Mode; ui_h = gs->Height;
    gs->PSM = GS_PSM_CT24;
    gs->ZBuffering = GS_SETTING_OFF;
    gs->DoubleBuffering = GS_SETTING_ON;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    start_screen();
    oy = (gs->Height - DESIGN_H) / 2;

    tex.Width = tex.Height = 1024;
    tex.PSM = GS_PSM_T8;
    tex.ClutPSM = GS_PSM_CT32;
    tex.Filter = GS_FILTER_NEAREST;
    tex.Mem = memalign(128, 1024 * 1024);
    tex.Clut = memalign(128, 256 * 4);
    tex.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(1024, 1024, GS_PSM_T8), GSKIT_ALLOC_USERBUFFER);
    tex.VramClut = gsKit_vram_alloc(gs, gsKit_texture_size(16, 16, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    for (i = 0; i < 256; i++) {
        int at = (i & ~0x18) | ((i & 8) << 1) | ((i & 16) >> 1);
        tex.Clut[at] = 0xffffff | ((u32)((i * 128 + 127) / 255) << 24);
    }
    art_draw((u8 *)tex.Mem);
    gsKit_texture_upload(gs, &tex);
}

void gfx_signal(int mode, int interlace, int field, int height)
{
    gsKit_queue_exec(gs);
    gsKit_finish();
    gs->Mode = mode; gs->Interlace = interlace; gs->Field = field; gs->Height = height;
    start_screen();
}
void gfx_ui(void)
{
    gfx_signal(ui_mode, GS_INTERLACED, GS_FIELD, ui_h);
    gsKit_texture_upload(gs, &tex);
}

void rect(int x, int y, int w, int h, int c)
{
    if (w > 0 && h > 0) gsKit_prim_sprite(gs, x, y + oy, x + w, y + h + oy, 0, flat(c, 0x80));
}
void line(float x1, float y1, float x2, float y2, int c)
{
    gsKit_prim_line(gs, x1, y1 + oy, x2, y2 + oy, 0, flat(c, 0x80));
    gsKit_prim_line(gs, x1, y1 + oy + 1, x2, y2 + oy + 1, 0, flat(c, 0x80));
}
void triangle(float x1, float y1, float x2, float y2, float x3, float y3, int c, int alpha)
{
    gsKit_prim_triangle(gs, x1, y1 + oy, x2, y2 + oy, x3, y3 + oy, 0, flat(c, alpha));
}
static void blit(int sx, int sy, int w, int h, int x, int y, int c)
{
    gsKit_prim_sprite_texture(gs, &tex, x, y + oy, sx, sy, x + w, y + h + oy, sx + w, sy + h, 0, tint(c));
}
void sprite(const Sprite *s, int x, int y, int c) { blit(s->x, s->y, s->w, s->h, x, y, c); }
void sprite_c(const Sprite *s, int cx, int cy, int c) { sprite(s, cx - s->w / 2, cy - s->h / 2, c); }

int text_w(const Glyph *f, const char *t)
{
    int w = 0;
    for (; *t; t++) w += f[*t - 32].adv;
    return w;
}
void text(const Glyph *f, int x, int y, int c, const char *t)
{
    int h = f == SMALLF ? SMALLF_H : MAINF_H;
    for (; *t; t++) {
        const Glyph *g = &f[*t - 32];
        if (*t != ' ') blit(g->x, g->y, g->w, h, x - 1, y, c);
        x += g->adv;
    }
}
void text_c(const Glyph *f, int cx, int y, int c, const char *t) { text(f, cx - text_w(f, t) / 2, y, c, t); }
void text_r(const Glyph *f, int rx, int y, int c, const char *t) { text(f, rx - text_w(f, t), y, c, t); }
