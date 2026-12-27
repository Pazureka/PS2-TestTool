#include <string.h>
#include "art.h"
#include "font.h"

#define SIDE 1024
static unsigned char *px;

#ifdef _EE
static inline float root(float v) { float r; asm("sqrt.s %0, %1" : "=f"(r) : "f"(v)); return r; }
#else
#include <math.h>
#define root sqrtf
#endif
static inline float lo(float a, float b) { return a < b ? a : b; }
static inline float hi(float a, float b) { return a > b ? a : b; }
static inline float mag(float v) { return v < 0 ? -v : v; }
static inline float cover(float d) { return d <= -0.5f ? 1 : d >= 0.5f ? 0 : 0.5f - d; }

static float circle(float x, float y, float cx, float cy, float r)
{
    x -= cx; y -= cy;
    return root(x * x + y * y) - r;
}
static float box(float x, float y, float x1, float y1, float x2, float y2, float r)
{
    float a = mag(x - (x1 + x2) / 2) - (x2 - x1) / 2 + r, b = mag(y - (y1 + y2) / 2) - (y2 - y1) / 2 + r;
    if (a > 0 && b > 0) return root(a * a + b * b) - r;
    return hi(a, b) - r;
}
static float stroke(float x, float y, float x1, float y1, float x2, float y2, float half)
{
    float dx = x2 - x1, dy = y2 - y1, t = ((x - x1) * dx + (y - y1) * dy) / (dx * dx + dy * dy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return circle(x, y, x1 + dx * t, y1 + dy * t, half);
}
static float taper(float x, float y, float x1, float y1, float r1, float x2, float y2, float r2)
{
    float dx = x2 - x1, dy = y2 - y1, len = root(dx * dx + dy * dy), b = (r1 - r2) / len, a = root(1 - b * b), u, v, k;
    dx /= len; dy /= len; x -= x1; y -= y1;
    u = mag(x * dy - y * dx); v = x * dx + y * dy;
    k = v * a - u * b;
    if (k < 0) return root(u * u + v * v) - r1;
    if (k > a * len) return root(u * u + (v - len) * (v - len)) - r2;
    return u * a + v * b - r1;
}
static float side(float x, float y, float x1, float y1, float x2, float y2)
{
    float dx = x2 - x1, dy = y2 - y1;
    return ((x - x1) * dy - (y - y1) * dx) / root(dx * dx + dy * dy);
}
static float melt(float a, float b, float k)
{
    float h = k - mag(a - b);
    return lo(a, b) - (h > 0 ? h * h / (4 * k) : 0);
}

static float body(float x, float y, int sticks)
{
    float d = box(x, y, 56, 15, 284, sticks ? 106 : 92, 14);
    if (x > 170) x = 340 - x;
    d = melt(d, circle(x, y, 66, 61, 55), 5);
    if (!sticks) return melt(d, taper(x, y, 56, 74, 44, 33, 146, 20), 5);
    d = melt(d, taper(x, y, 55, 78, 44, 27, 165, 19), 5);
    return melt(d, circle(x, y, 120, 112, 37), 14);
}
static float arm(float x, float y)
{
    float p = hi(hi(14 - y, mag(x - 13) - 13), side(mag(x - 13), y, 13, 18, 0, 30));
    return lo(box(x, y, 0, 0, 26, 22, 4), p);
}
static float half(float x, float y, float outer, float inner, int left)
{
    float r = circle(x, y, left ? outer : 0, outer, 0), d = r - outer;
    if (inner) d = hi(d, inner - r);
    return hi(d, left ? x - (outer - 3) : 3 - x);
}

enum { BODY, DPAD_BODY, ROUND, BAR, ARM, CROSS, SQUARE, TRIANGLE, ARROW, RIM, SKIN };

static float shape(int kind, int turn, float x, float y, float w, float h)
{
    float t;
    if (turn == 1) { t = x; x = h - y; y = t; }
    if (turn == 2) { x = w - x; y = h - y; }
    if (turn == 3) { t = x; x = y; y = w - t; }
    switch (kind) {
    case BODY:      return body(x, y, 1);
    case DPAD_BODY: return body(x, y, 0);
    case ROUND:     return circle(x, y, w / 2, h / 2, w / 2);
    case BAR:       return box(x, y, 0, 0, w, h, 6);
    case ARM:       return arm(x, y);
    case CROSS:     return lo(stroke(x, y, 3.4f, 3.4f, 12.6f, 12.6f, 1.2f), stroke(x, y, 12.6f, 3.4f, 3.4f, 12.6f, 1.2f));
    case SQUARE:    return box(x, y, 2.5f, 2.5f, 13.5f, 13.5f, 0);
    case TRIANGLE:  x = 8 + mag(x - 8);
                    return lo(stroke(x, y, 8, 2.5f, 14, 13, 1.2f), stroke(x, y, 8, 13, 14, 13, 1.2f));
    case ARROW:     return hi(y - 12, side(8 + mag(x - 8), y, 8, 3, 14, 12));
    case RIM:       return half(x, y, 116, 78, turn == 4);
    case SKIN:      return half(x, y, 74, 0, turn == 4);
    }
    return 1;
}

static void draw(const Sprite *s, int kind, int turn, float line, float inset)
{
    int i, k;
    for (k = 0; k < s->h; k++) for (i = 0; i < s->w; i++) {
        float x = i + 0.5f, y = k + 0.5f, d = shape(kind, turn, x, y, s->w, s->h) + inset, c;
        if (kind <= DPAD_BODY && mag(d) < 8) {
            float dx = shape(kind, turn, x + 0.5f, y, s->w, s->h) - shape(kind, turn, x - 0.5f, y, s->w, s->h);
            float dy = shape(kind, turn, x, y + 0.5f, s->w, s->h) - shape(kind, turn, x, y - 0.5f, s->w, s->h);
            d /= hi(root(dx * dx + dy * dy), 0.3f);
        }
        c = cover(d);
        if (line && c > 0) c -= cover(d + line);
        px[(s->y + k) * SIDE + s->x + i] = (unsigned char)(c * 255 + 0.5f);
    }
}

#define GW 32
#define GH 24
static float area[GH][GW + 2];

static void edge(float x0, float y0, float x1, float y1)
{
    float dir = 1, dxdy, x;
    int y, i;
    if (y0 == y1) return;
    if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    dxdy = (x1 - x0) / (y1 - y0); x = x0;
    for (y = (int)y0; y < GH && y < y1; y++) {
        float dy = lo(y + 1, y1) - hi(y, y0), next = x + dxdy * dy, d = dy * dir;
        float a = lo(x, next), b = hi(x, next);
        int first = (int)a, last = (int)b;
        x = next;
        if (last == first || b == last) last = first > last - (b == last) ? first : last - (b == last);
        if (first == last) {
            float mid = (a + b) / 2 - first;
            area[y][first] += d * (1 - mid); area[y][first + 1] += d * mid;
        } else {
            float done = 0, per = 1 / (b - a);
            for (i = first; i <= last; i++) {
                float l = hi(a, i), r = lo(b, i + 1), part = (r - l) * per, mid = (l + r) / 2 - i;
                area[y][i] += d * part * (1 - mid); area[y][i + 1] += d * part * mid;
                done += part;
            }
            area[y][last] += d * (1 - done);
        }
    }
}
static void curve(float x0, float y0, float cx, float cy, float x1, float y1)
{
    int i;
    float ax = x0, ay = y0;
    for (i = 1; i <= 6; i++) {
        float t = i / 6.0f, u = 1 - t, x = u * u * x0 + 2 * u * t * cx + t * t * x1, y = u * u * y0 + 2 * u * t * cy + t * t * y1;
        edge(ax, ay, x, y); ax = x; ay = y;
    }
}

static void letters(Glyph *g, const short *p, int height, int x0, int y0)
{
    int ch, c, i, k, x = x0, y = y0;
    for (ch = 0; ch < 95; ch++, g++) {
        int outlines = p[1], sx = 0, sy = 0;
        g->adv = p[0]; g->w = p[0] + 2; p += 2;
        if (x + g->w > 512) { x = x0; y += height + 1; }
        g->x = x; g->y = y;
        memset(area, 0, sizeof area);
        for (c = 0; c < outlines; c++) {
            int n = *p++;
            float fx = 0, fy = 0, ax = 0, ay = 0, cx = 0, cy = 0;
            int bent = 0;
            for (i = 0; i < n; i++, p += 2) {
                int on = p[0] & 1;
                float qx, qy;
                sx += (p[0] - on) / 2; sy += p[1];
                qx = sx / 64.0f + 1; qy = sy / 64.0f;
                if (i == 0) { fx = ax = qx; fy = ay = qy; continue; }
                if (on) {
                    if (bent) curve(ax, ay, cx, cy, qx, qy); else edge(ax, ay, qx, qy);
                    ax = qx; ay = qy; bent = 0;
                } else {
                    if (bent) {
                        float mx = (cx + qx) / 2, my = (cy + qy) / 2;
                        curve(ax, ay, cx, cy, mx, my); ax = mx; ay = my;
                    }
                    cx = qx; cy = qy; bent = 1;
                }
            }
            if (bent) curve(ax, ay, cx, cy, fx, fy); else edge(ax, ay, fx, fy);
        }
        for (k = 0; k < height; k++) {
            float sum = 0;
            for (i = 0; i < g->w; i++) {
                sum += area[k][i];
                px[(y + k) * SIDE + x + i] = (unsigned char)(lo(mag(sum), 1) * 255 + 0.5f);
            }
        }
        x += g->w + 1;
    }
}

Glyph SMALLF[95], MAINF[95];

void art_draw(unsigned char *sheet)
{
    static const struct { const Sprite *s; signed char kind, turn; float line, inset; } list[] = {
        { &SP_BODY, BODY, 0, 0, 0 },         { &SP_BODYLINE, BODY, 0, 3.7f, 0 },
        { &SP_DPAD_BODY, DPAD_BODY, 0, 0, 0 }, { &SP_DPAD_BODYLINE, DPAD_BODY, 0, 3.7f, 0 },
        { &SP_STICK, ROUND, 0, 0, 0 },       { &SP_STICK_L, ROUND, 0, 2.5f, 0 },
        { &SP_DISC, ROUND, 0, 0, 0 },        { &SP_DISC_L, ROUND, 0, 2.5f, 0 },
        { &SP_PILL, BAR, 0, 0, 0 },          { &SP_PILL_L, BAR, 0, 2.5f, 0 },
        { &SP_SMALL, BAR, 0, 0, 0 },         { &SP_SMALL_L, BAR, 0, 2.5f, 0 },
        { &SP_ARM_UP, ARM, 0, 0, 0 },        { &SP_ARM_UP_L, ARM, 0, 2.5f, 0 },
        { &SP_ARM_LEFT, ARM, 1, 0, 0 },      { &SP_ARM_LEFT_L, ARM, 1, 2.5f, 0 },
        { &SP_ARM_DOWN, ARM, 2, 0, 0 },      { &SP_ARM_DOWN_L, ARM, 2, 2.5f, 0 },
        { &SP_ARM_RIGHT, ARM, 3, 0, 0 },     { &SP_ARM_RIGHT_L, ARM, 3, 2.5f, 0 },
        { &SP_S_CROSS, CROSS, 0, 0, 0 },     { &SP_S_CIRCLE, ROUND, 0, 2.4f, 2 },
        { &SP_S_SQUARE, SQUARE, 0, 2.4f, 0 }, { &SP_S_TRIANGLE, TRIANGLE, 0, 0, 0 },
        { &SP_S_UP, ARROW, 0, 0, 0 },        { &SP_S_LEFT, ARROW, 1, 0, 0 },
        { &SP_S_DOWN, ARROW, 2, 0, 0 },      { &SP_S_RIGHT, ARROW, 3, 0, 0 },
        { &SP_DOT, ROUND, 0, 0, 0 },
        { &SP_PLOT, ROUND, 0, 0, 0 },        { &SP_PLOT_L, ROUND, 0, 2, 0 },
        { &SP_PLOTS, ROUND, 0, 0, 0 },       { &SP_PLOTS_L, ROUND, 0, 2, 0 },
        { &SP_UNIT_L, ROUND, 0, 2, 0 },      { &SP_UNITS_L, ROUND, 0, 2, 0 },
        { &SP_TARGET, ROUND, 0, 3, 0 },      { &SP_SHOT, ROUND, 0, 3, 0 },
        { &SP_WELL, ROUND, 0, 0, 0 },        { &SP_WELL_L, ROUND, 0, 2, 0 },
        { &SP_SOCKET_L, ROUND, 0, 2, 0 },
        { &SP_RIM_LEFT, RIM, 4, 0, 0 },      { &SP_RIM_LEFT_L, RIM, 4, 2.5f, 0 },
        { &SP_RIM_RIGHT, RIM, 5, 0, 0 },     { &SP_RIM_RIGHT_L, RIM, 5, 2.5f, 0 },
        { &SP_SKIN_LEFT, SKIN, 4, 0, 0 },    { &SP_SKIN_LEFT_L, SKIN, 4, 2.5f, 0 },
        { &SP_SKIN_RIGHT, SKIN, 5, 0, 0 },   { &SP_SKIN_RIGHT_L, SKIN, 5, 2.5f, 0 },
    };
    unsigned i;
    px = sheet;
    memset(px, 0, SIDE * SIDE);
    for (i = 0; i < sizeof list / sizeof *list; i++) draw(list[i].s, list[i].kind, list[i].turn, list[i].line, list[i].inset);
    letters(SMALLF, small_outline, SMALL_LINE, 344, 174);
    letters(MAINF, main_outline, MAIN_LINE, 0, 382);
}
