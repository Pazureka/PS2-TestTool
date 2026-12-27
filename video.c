#include <kernel.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <libpad.h>
#include "gfx.h"
#include "video.h"

typedef struct { const char *name, *note; int mode, interlace, field, h; float shape; int wide, modern; } Signal;
static const Signal sig[] = {
    { "NTSC 480i", "60 Hz, interlaced: most NTSC PS2 games", GS_MODE_NTSC, GS_INTERLACED, GS_FIELD, 480, 10 / 11.0f, 0, 0 },
    { "NTSC 240p", "60 Hz, not interlaced: PS1 and retro games", GS_MODE_NTSC, GS_NONINTERLACED, GS_FRAME, 240, 10 / 22.0f, 0, 0 },
    { "PAL 576i",  "50 Hz, interlaced: most PAL PS2 games", GS_MODE_PAL, GS_INTERLACED, GS_FIELD, 576, 12 / 11.0f, 0, 0 },
    { "PAL 288p",  "50 Hz, not interlaced: PAL PS1 games", GS_MODE_PAL, GS_NONINTERLACED, GS_FRAME, 288, 12 / 22.0f, 0, 0 },
    { "480p",      "Needs component cables and a screen that takes 480p", GS_MODE_DTV_480P, GS_NONINTERLACED, GS_FRAME, 480, 10 / 11.0f, 0, 1 },
    { "1080i",     "Needs component cables and an HD screen", GS_MODE_DTV_1080I, GS_INTERLACED, GS_FRAME, 540, 1.5f, 1, 1 },
};
#define SIGNALS (int)(sizeof sig / sizeof *sig)

enum { T_GEO, T_EDGE, T_BARS, T_RAMP, T_STEPS, T_BLACK, T_GAMMA, T_SOLID, T_SHARP, T_FINE, T_CONV, T_MOVE, T_COUNT };
static const struct { const char *name, *help[3], *opt[9]; } test[T_COUNT] = {
    { "Geometry", { "Circles must be round and squares square.", "Lines at the edges must be straight.", "" }, { "4:3 screen", "16:9 screen" } },
    { "Screen edges", { "Shows how much of the picture the TV cuts off.", "Up/Down: choose an edge. Left/Right: move it", "until the line only just shows." }, { "" } },
    { "Colour bars", { "White, yellow, cyan, green, magenta, red, blue,", "black. A missing or swapped colour usually", "means a bad cable or a wrong RGB setting." }, { "75%", "100%" } },
    { "Colour fades", { "Every fade must be smooth from dark to bright,", "without bands or a sudden jump.", "" }, { "Smooth", "32 steps" } },
    { "Grey steps", { "Every step must look different from the next,", "and all of them grey, without a colour tint.", "" }, { "8 steps", "16 steps", "32 steps" } },
    { "Black and white level", { "Black: turn brightness until bar 2 only just", "shows. White: turn contrast until the bars", "can be told apart." }, { "Black", "White" } },
    { "Gamma", { "From a distance, find the box that blends into", "the stripes around it. TVs are usually", "between 2.2 and 2.5." }, { "" } },
    { "Solid colours", { "For dead pixels, stains and uneven light.", "On a CRT, red shows if it needs degaussing.", "" }, { "White", "Red", "Green", "Blue", "Black", "Grey", "Cyan", "Magenta", "Yellow" } },
    { "Sharpness", { "Lines from 4 pixels down to 1. The finest ones", "blur over composite cables. That is normal.", "" }, { "" } },
    { "Finest detail", { "The smallest pattern without flicker: 1 pixel,", "2 lines high in 480i/576i. Uneven stripes on", "a flat screen: the picture is being scaled." }, { "Chequerboard", "Upright lines", "Flat lines" } },
    { "Convergence", { "For CRTs: each white line must be pure white,", "without red or blue edges.", "" }, { "White grid", "Dots", "Red, green, blue" } },
    { "Movement", { "The picture must glide without jumps, tearing", "or comb-like edges.", "" }, { "Slow", "Medium", "Fast", "Very fast" } },
};

int video_running;
static int sel, cur_sig = -1, opt[T_COUNT], edge, cut[4], label, trial, scroll;
static int W = 640, H, big;
static GSTEXTURE chk;

static u64 col(int r, int g, int b) { return GS_SETREG_RGBAQ(r, g, b, 0x80, 0); }
static void box(float x, float y, float w, float h, u64 c) { if (w > 0 && h > 0) gsKit_prim_sprite(gs, x, y, x + w, y + h, 0, c); }
static int thick(void) { return gs->Interlace == GS_INTERLACED && gs->Field == GS_FIELD ? 2 : 1; }
static void hline(int x, int y, int w, u64 c) { box(x, y, w, thick(), c); }
static void vline(int x, int y, int h, u64 c) { box(x, y, big ? 2 : 2, h, c); }

static int options(int t) { int n = 0; while (n < 9 && test[t].opt[n]) n++; return n; }

extern const u8 msx[];
static void label_at(int x, int y, const char *t, u64 c)
{
    int s = big ? 2 : 1, r, b, e;
    for (; *t; t++, x += 8)
        for (r = 0; r < 8; r++) {
            u8 v = msx[(u8)*t * 8 + r];
            for (b = 0; b < 8; b = e + 1) {
                for (; b < 8 && !(v & (0x80 >> b)); b++) ;
                for (e = b; e < 8 && (v & (0x80 >> e)); e++) ;
                if (e > b) box(x + b, y + r * s, e - b, s, c);
            }
        }
}
static void label_c(int cx, int y, const char *t, u64 c) { label_at(cx - strlen(t) * 4, y, t, c); }

static void start(int s)
{
    int x, y;
    cur_sig = s; H = sig[s].h; big = H >= 400; label = 300;
    gfx_signal(sig[s].mode, sig[s].interlace, sig[s].field, H);
    if (!chk.Mem) {
        chk.Width = chk.Height = 64; chk.PSM = GS_PSM_CT32; chk.Filter = GS_FILTER_NEAREST;
        chk.Mem = memalign(128, 64 * 64 * 4);
        for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) chk.Mem[y * 64 + x] = (x ^ y) & 1 ? 0x80ffffff : 0x80000000;
        FlushCache(0);
    }
    chk.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(64, 64, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    gsKit_texture_upload(gs, &chk);
}

static void stop(void) { video_running = 0; trial = 0; gfx_ui(); }

static int first_signal(void) { return gs->Mode == GS_MODE_PAL ? 2 : 0; }

void video_input(unsigned fresh, unsigned repeat)
{
    int n = options(sel);
    if (cur_sig < 0) cur_sig = first_signal();
    if (!video_running) {
        if (repeat & PAD_UP)    sel = (sel + T_COUNT - 1) % T_COUNT;
        if (repeat & PAD_DOWN)  sel = (sel + 1) % T_COUNT;
        if (fresh & PAD_LEFT)   cur_sig = (cur_sig + SIGNALS - 1) % SIGNALS;
        if (fresh & PAD_RIGHT)  cur_sig = (cur_sig + 1) % SIGNALS;
        if (fresh & PAD_CROSS) {
            video_running = 1;
            trial = sig[cur_sig].modern ? 600 : 0;
            start(cur_sig);
        }
        return;
    }
    if (fresh & (PAD_TRIANGLE | PAD_CIRCLE)) { stop(); return; }
    if (trial) {
        if (fresh & PAD_CROSS) trial = 0;
        else if (--trial == 0) { stop(); return; }
    }
    if (fresh) label = 300;
    if (fresh & PAD_L1) sel = (sel + T_COUNT - 1) % T_COUNT;
    if (fresh & PAD_R1) sel = (sel + 1) % T_COUNT;
    if (fresh & PAD_SELECT) label = 0;
    if (sel == T_EDGE) {
        int max = (edge < 2 ? W : H) / 6;
        if (fresh & PAD_UP)   edge = (edge + 3) % 4;
        if (fresh & PAD_DOWN) edge = (edge + 1) % 4;
        if ((repeat & PAD_LEFT) && cut[edge] > 0) cut[edge]--;
        if ((repeat & PAD_RIGHT) && cut[edge] < max) cut[edge]++;
        if (cut[edge] > max) cut[edge] = max;
    } else {
        if (fresh & PAD_LEFT)  opt[sel] = (opt[sel] + n - 1) % n;
        if (fresh & PAD_RIGHT) opt[sel] = (opt[sel] + 1) % n;
    }
}

static void ring(float cx, float cy, float rx, float ry, u64 c)
{
    int i, k;
    for (i = 0; i < 96; i++) {
        float a = i * 2 * (float)M_PI / 96, b = (i + 1) * 2 * (float)M_PI / 96;
        for (k = 0; k < 2; k++)
            gsKit_prim_quad(gs, cx + rx * cosf(a), cy + ry * sinf(a), cx + rx * cosf(b), cy + ry * sinf(b),
                            cx + (rx - 2) * cosf(a), cy + (ry - thick()) * sinf(a), cx + (rx - 2) * cosf(b), cy + (ry - thick()) * sinf(b), 0, c);
    }
}

static void geometry(int wide)
{
    u64 g = col(110, 110, 110), w = col(255, 255, 255);
    float shape = sig[cur_sig].shape * (wide && !sig[cur_sig].wide ? 4 / 3.0f : 1);
    float cell = H / 12.0f, cw = cell / shape, x, r = H * 0.45f, small = H * 0.14f;
    int i;
    for (x = W / 2.0f; x < W; x += cw) { vline((int)x - 1, 0, H, g); vline((int)(W - x) - 1, 0, H, g); }
    for (i = -6; i <= 6; i++) hline(0, H / 2 + (int)(i * cell) - (i == 6 ? thick() : 0), W, g);
    vline(W / 2 - 1, 0, H, w); hline(0, H / 2, W, w);
    hline(0, 0, W, w); hline(0, H - thick(), W, w); vline(0, 0, H, w); vline(W - 2, 0, H, w);
    ring(W / 2.0f, H / 2.0f, r / shape, r, w);
    for (i = 0; i < 4; i++) {
        float sx = small / shape + 6;
        ring(i & 1 ? W - sx : sx, i & 2 ? H - small - 4 : small + 4, small / shape, small, col(255, 184, 48));
    }
}

static void edges(void)
{
    static const char *name[4] = { "Left", "Right", "Top", "Bottom" };
    u64 on = col(255, 184, 48), off = col(255, 255, 255);
    int i, l = cut[0], r = W - cut[1], t = cut[2], b = H - cut[3], ln = big ? 20 : 10;
    char s[64];
    box(0, 0, W, H, col(140, 24, 24));
    box(l, t, r - l, b - t, col(20, 26, 40));
    vline(l, t, b - t, edge == 0 ? on : off); vline(r - 2, t, b - t, edge == 1 ? on : off);
    hline(l, t, r - l, edge == 2 ? on : off); hline(l, b - thick(), r - l, edge == 3 ? on : off);
    for (i = 0; i < 4; i++) {
        int size = i < 2 ? W : H;
        sprintf(s, "%c %-7s %3d %s  %4.1f%%", i == edge ? '>' : ' ', name[i], cut[i], i < 2 ? "pixels" : "lines ", cut[i] * 100.0f / size);
        label_at(W / 2 - 108, H / 2 - 2 * ln + i * ln, s, i == edge ? on : off);
    }
}

static void bars(int full)
{
    int i, v = full ? 255 : 191;
    for (i = 0; i < 8; i++)
        box(i * W / 8, 0, W / 8, H, col(i & 2 ? 0 : v, i & 4 ? 0 : v, i & 1 ? 0 : v));
}

static void ramps(int coarse)
{
    static const char mask[4] = { 7, 1, 2, 4 };
    int i, k, n = coarse ? 32 : 256, top = H / 12, h = (H - 2 * top) / 4, gap = h / 8;
    for (k = 0; k < 4; k++) for (i = 0; i < n; i++) {
        int v = i * 255 / (n - 1), w = 512 / n;
        box(64 + i * w, top + k * h, w, h - gap, col(mask[k] & 1 ? v : 0, mask[k] & 2 ? v : 0, mask[k] & 4 ? v : 0));
    }
}

static void steps(int o)
{
    int n = 8 << o, i;
    for (i = 0; i < n; i++) {
        int v = i * 255 / (n - 1);
        box(i * W / n, 0, W / n, H / 2, col(v, v, v));
        box((n - 1 - i) * W / n, H / 2, W / n, H - H / 2, col(v, v, v));
    }
}

static void levels(int white)
{
    int i, base = white ? 255 : 0;
    char s[8];
    box(0, 0, W, H, col(base, base, base));
    for (i = 0; i < 8; i++) {
        int d = (i + 1) * 2, v = white ? 255 - d : d, x = 80 + i * 60;
        box(x, H / 4, 40, H / 2, col(v, v, v));
        sprintf(s, "%d", i + 1);
        label_c(x + 20, H * 3 / 4 + (big ? 8 : 4), s, white ? col(120, 120, 120) : col(110, 110, 110));
    }
}

static void gamma_chart(void)
{
    int i, y, t = thick();
    char s[8];
    for (y = 0; y < H; y += 2 * t) box(0, y, W, t, col(255, 255, 255));
    for (i = 0; i < 10; i++) {
        float g = 1.4f + i * 0.2f;
        int v = (int)(255 * powf(0.5f, 1 / g) + 0.5f), x = 70 + (i % 5) * 104, yy = i < 5 ? H / 6 : H * 7 / 12;
        box(x, yy, 84, H / 4, col(v, v, v));
        sprintf(s, "%.1f", g);
        label_c(x + 42, yy + H / 8 - (big ? 8 : 4), s, col(0, 0, 0));
    }
}

static void solid(int o)
{
    static const u8 c[9][3] = { {255,255,255}, {255,0,0}, {0,255,0}, {0,0,255}, {0,0,0}, {128,128,128}, {0,255,255}, {255,0,255}, {255,255,0} };
    box(0, 0, W, H, col(c[o][0], c[o][1], c[o][2]));
}

static void sharpness(void)
{
    u64 w = col(255, 255, 255);
    int p, i, k, h = H / 5;
    char s[16];
    for (p = 4, k = 0; p >= 1; p--, k++) {
        int x = 60 + k * 136, v = p * thick();
        for (i = 0; i < 104; i += 2 * p) box(x + i, H / 10, p, h, w);
        for (i = 0; i < h; i += 2 * v) box(x, H / 10 + h + H / 20 + i, 104, i + v > h ? h - i : v, w);
        sprintf(s, "%d", p);
        label_c(x + 52, H / 10 + 2 * h + H / 20 + H / 60, s, w);
    }
    for (i = 0; i < 3; i++)
        label_at(60, H * 3 / 5 + H / 20 + i * (big ? 24 : 12), "The quick brown fox jumps over the lazy dog. 0123456789",
                 i == 0 ? w : i == 1 ? col(255, 80, 80) : col(90, 130, 255));
}

static void fine(int o)
{
    int i, t = thick();
    if (o == 0) {
        int k;
        for (k = 0; k < H; k += 64 * t) for (i = 0; i < W; i += 64)
            gsKit_prim_sprite_texture(gs, &chk, i, k, 0, 0, i + 64, k + 64 * t, 64, 64, 0, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    } else if (o == 1) for (i = 0; i < W; i += 2) box(i, 0, 1, H, col(255, 255, 255));
    else for (i = 0; i < H; i += 2 * t) box(0, i, W, t, col(255, 255, 255));
}

static void convergence(int o)
{
    int i, k, n = 16, m = 12;
    u64 w = col(255, 255, 255);
    if (o == 1) {
        for (i = 0; i < n; i++) for (k = 0; k < m; k++) box(i * W / n + W / n / 2 - 1, k * H / m + H / m / 2, 2, thick(), w);
        return;
    }
    for (i = 0; i <= n; i++) vline(i == n ? W - 2 : i * W / n, 0, H, o == 0 ? w : col(i % 3 == 0 ? 255 : 0, i % 3 == 1 ? 255 : 0, i % 3 == 2 ? 255 : 0));
    for (k = 0; k <= m; k++) hline(0, k == m ? H - thick() : k * H / m, W, o == 0 ? w : col(k % 3 == 0 ? 255 : 0, k % 3 == 1 ? 255 : 0, k % 3 == 2 ? 255 : 0));
}

static void movement(int o)
{
    static const int speed[4] = { 1, 3, 6, 12 };
    int i, x, half = H / 2;
    scroll = (scroll + speed[o]) % 4800;
    for (i = -1; i < 11; i++) {
        x = i * 64 + 64 - scroll % 64;
        box(x, H / 10, 32, half - H / 10 - H / 20, col(200, 200, 200));
    }
    for (i = -1; i < 9; i++) {
        x = i * 80 + scroll % 80;
        gsKit_prim_quad(gs, x, half + H / 20, x + 30, half + H / 20, x + 50, H - H / 10, x + 80, H - H / 10, 0, col(72, 206, 138));
    }
    x = scroll % (2 * (W - 40)); if (x > W - 40) x = 2 * (W - 40) - x;
    box(x, half - H / 30, 40, H / 15, col(255, 184, 48));
}

static void draw_label(void)
{
    char t[96];
    int ln = big ? 20 : 10, n = options(sel), y = H - H / 9 - 2 * ln, w;
    if (trial) {
        box(80, H / 2 - 2 * ln, 480, 4 * ln, col(0, 0, 0));
        label_c(320, H / 2 - ln - ln / 4, "Can you see this? Press CROSS to keep it.", col(255, 184, 48));
        sprintf(t, "Otherwise it goes back in %d seconds.", trial / 60 + 1);
        label_c(320, H / 2 + ln / 4, t, col(255, 255, 255));
        return;
    }
    if (label <= 0) return;
    label--;
    if (*test[sel].opt[0]) sprintf(t, "%s: %s  (%d/%d)  -  %s", test[sel].name, test[sel].opt[opt[sel]], opt[sel] + 1, n, sig[cur_sig].name);
    else sprintf(t, "%s  -  %s", test[sel].name, sig[cur_sig].name);
    w = 66 * 8;
    box(320 - w / 2, y - ln / 2, w, 3 * ln, col(0, 0, 0));
    label_c(320, y, t, col(255, 184, 48));
    label_c(320, y + ln, *test[sel].opt[0] ? "Left/Right: change   L1/R1: other test   TRIANGLE: back"
                                           : "L1/R1: other test   SELECT: hide this   TRIANGLE: back", col(220, 220, 220));
}

void video_draw(void)
{
    gsKit_clear(gs, col(0, 0, 0));
    switch (sel) {
    case T_GEO:   geometry(opt[sel]); break;
    case T_EDGE:  edges(); break;
    case T_BARS:  bars(opt[sel]); break;
    case T_RAMP:  ramps(opt[sel]); break;
    case T_STEPS: steps(opt[sel]); break;
    case T_BLACK: levels(opt[sel]); break;
    case T_GAMMA: gamma_chart(); break;
    case T_SOLID: solid(opt[sel]); break;
    case T_SHARP: sharpness(); break;
    case T_FINE:  fine(opt[sel]); break;
    case T_CONV:  convergence(opt[sel]); break;
    case T_MOVE:  movement(opt[sel]); break;
    }
    draw_label();
}

void video_list(void)
{
    int i;
    if (cur_sig < 0) cur_sig = first_signal();
    rect(40, 70, 560, 44, C_PANEL);
    text(SMALLF, 54, 76, C_DIM, "Signal");
    text(MAINF, 130, 73, C_ON, sig[cur_sig].name);
    text_r(SMALLF, 586, 76, C_DIM, "Left/Right: change");
    text(SMALLF, 130, 95, sig[cur_sig].modern ? C_BAD : C_TEXT, sig[cur_sig].note);
    for (i = 0; i < T_COUNT; i++) {
        int y = 124 + i * 22;
        if (i == sel) { rect(40, y, 210, 21, C_BODY); rect(40, y, 3, 21, C_ON); }
        text(SMALLF, 54, y + 3, i == sel ? C_TEXT : C_DIM, test[i].name);
    }
    rect(266, 124, 334, 263, C_PANEL);
    text(MAINF, 280, 132, C_TEXT, test[sel].name);
    for (i = 0; i < 3; i++) text(SMALLF, 280, 162 + i * 18, C_TEXT, test[sel].help[i]);
    text(SMALLF, 280, 236, C_DIM, "While a test is open:");
    text(SMALLF, 280, 256, C_DIM, "Left/Right: change the picture");
    text(SMALLF, 280, 274, C_DIM, "L1/R1: other test");
    text(SMALLF, 280, 292, C_DIM, "SELECT: hide the text");
    text(SMALLF, 280, 310, C_DIM, "TRIANGLE: back");
    if (sig[cur_sig].modern) {
        text(SMALLF, 280, 340, C_BAD, "Old TVs can't show this. The normal picture");
        text(SMALLF, 280, 358, C_BAD, "returns after 10 seconds.");
    }
}
