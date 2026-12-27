#include <kernel.h>
#include <sifrpc.h>
#include <iopcontrol.h>
#include <loadfile.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <math.h>
#include "gfx.h"
#include "input.h"
#include "camera.h"
#include "party.h"
#include "info.h"
#include "video.h"
#include "sound.h"

enum { P_BUTTONS, P_STICKS, P_DRUM, P_GUN, P_CAM, P_BUZZ, P_MIC, P_COUNT };
static const char *page_name[P_COUNT] = { "Buttons", "Sticks", "Taiko", "Light gun", "EyeToy", "Buzz!", "SingStar" };

enum { M_MENU = -1, M_VIDEO, M_SOUND, M_INFO, M_PADS, M_CARDS, M_EXIT, M_COUNT };
static int section = M_MENU, menu_sel, info_page;
static int page, cur, cur_gun, led, cur_buzz, lights;

static int is_on(const Pad *p, int b)   { return p->now  & btn_mask[b]; }
static int is_seen(const Pad *p, int b) { return p->seen & btn_mask[b]; }
static int line_col(const Pad *p, int b) { return is_on(p, b) ? C_ON : is_seen(p, b) ? C_SEEN : C_LINE; }

static void button(const Pad *p, int b, const Sprite *fill, const Sprite *line,
                   const Sprite *symbol, const char *label, int cx, int cy)
{
    int c = is_on(p, b) ? C_BG : is_seen(p, b) ? C_SEEN : C_TEXT;
    sprite_c(fill, cx, cy, is_on(p, b) ? C_ON : C_IDLE);
    sprite_c(line, cx, cy, line_col(p, b));
    if (symbol) sprite_c(symbol, cx, cy, c);
    if (label)  text_c(SMALLF, cx, cy - SMALLF_H / 2, c, label);
}

static int has_page(int p) { return p != P_STICKS || !pads[cur].connected || !pads[cur].no_sticks; }

static void draw_header(void)
{
    char t[64];
    int i, x = 40, n = 0, pad, sum = 0;

    rect(0, -40, 640, 106, C_BG);
    for (i = 0; i < P_COUNT; i++) if (has_page(i)) { n++; sum += text_w(SMALLF, page_name[i]); }
    pad = (560 - 4 * (n - 1) - sum) / n;
    for (i = 0; i < P_COUNT; i++) {
        int w = text_w(SMALLF, page_name[i]) + pad;
        if (!has_page(i)) continue;
        rect(x, 22, w, 21, i == page ? C_BODY : C_IDLE);
        if (i == page) rect(x, 41, w, 2, C_ON);
        text_c(SMALLF, x + w / 2, 25, i == page ? C_TEXT : C_DIM, page_name[i]);
        x += w + 4;
    }
    for (i = 0; i < 2; i++) {
        int both = pads[0].connected && pads[1].connected, x0 = 40 + i * 284;
        if (both && i == cur) sprite_c(&SP_DOT, x0 + 4, 56, C_ON);
        sprintf(t, "Port %d: ", i + 1);
        text(SMALLF, x0 + 14, 48, C_DIM, t);
        text(SMALLF, x0 + 14 + text_w(SMALLF, t), 48, pads[i].connected ? C_SEEN : C_DIM, pad_type(&pads[i]));
    }
}

static void draw_footer(const char *what, int hold_reset, int hold_exit)
{
    int ink = page == P_GUN ? C_INK2 : C_DIM;
    if (hold_reset || hold_exit) {
        int c = page == P_GUN ? C_INK : C_ON;
        text_c(SMALLF, 320, 407, c, hold_reset ? "Keep holding to clear results" : "Keep holding to leave");
        rect(220, 425, (hold_reset ? hold_reset : hold_exit) * 200 / 90, 4, c);
        return;
    }
    if (what) text_c(SMALLF, 320, 404, ink, what);
    text_c(SMALLF, 320, 420, ink, "SELECT + Left/Right: page    SELECT + START: clear    SELECT + TRIANGLE: menu");
}

static int circle_done(const Stick *s) { return s->filled >= SECTORS - 2; }

static void draw_plot(const Stick *s, int cx, int cy, int big)
{
    const float unit = big ? 77 : 40, top = 1.29f;
    int k;

    sprite_c(big ? &SP_PLOT : &SP_PLOTS, cx, cy, C_PANEL);
    for (k = 0; k < SECTORS; k++) {
        float r = s->reach[k] > top ? top : s->reach[k];
        float r2 = s->reach[(k + 1) % SECTORS] > top ? top : s->reach[(k + 1) % SECTORS];
        float a  = (k + 0.5f) * 2 * (float)M_PI / SECTORS - (float)M_PI;
        float a2 = (k + 1.5f) * 2 * (float)M_PI / SECTORS - (float)M_PI;
        float x1 = cx + cosf(a) * r * unit,   y1 = cy + sinf(a) * r * unit;
        float x2 = cx + cosf(a2) * r2 * unit, y2 = cy + sinf(a2) * r2 * unit;
        if (r <= 0) continue;
        if (r2 <= 0) { rect((int)x1 - 1, (int)y1 - 1, 3, 3, C_SEEN); continue; }
        triangle(cx, cy, x1, y1, x2, y2, C_SEEN, 0x22);
        line(x1, y1, x2, y2, C_SEEN);
    }
    k = big ? 100 : 52;
    rect(cx - 1, cy - k + 2, 2, 2 * k - 4, C_BODY); rect(cx - k + 2, cy - 1, 2 * k - 4, 2, C_BODY);
    sprite_c(big ? &SP_UNIT_L : &SP_UNITS_L, cx, cy, C_LINE);
    sprite_c(big ? &SP_PLOT_L : &SP_PLOTS_L, cx, cy, C_LINE);
    {
        float f = s->r > top ? top / s->r : 1;
        int x = cx + (int)((s->x - 127.5f) / 127.5f * f * unit), y = cy + (int)((s->y - 127.5f) / 127.5f * f * unit);
        if (big) line(cx, cy, x, y, C_ON);
        sprite_c(big ? &SP_S_CIRCLE : &SP_DOT, x, y, C_ON);
        if (big) sprite_c(&SP_DOT, x, y, C_ON);
    }
}

static void draw_stick(const Pad *p, int i, int b, int cx, int cy)
{
    const Stick *s = &p->st[i];
    sprite_c(&SP_STICK, cx, cy, C_IDLE);
    sprite_c(&SP_STICK_L, cx, cy, line_col(p, b));
    cx += (s->x - 128) * 12 / 128; cy += (s->y - 128) * 12 / 128;
    button(p, b, &SP_DISC, &SP_DISC_L, NULL, btn_name[b], cx, cy);
}

static void draw_controller(const Pad *p)
{
    const int bx = 150, by = 104;
    button(p, B_L2, &SP_PILL, &SP_PILL_L, NULL, "L2", bx + 66, by - 28);
    button(p, B_L1, &SP_PILL, &SP_PILL_L, NULL, "L1", bx + 66, by - 8);
    button(p, B_R2, &SP_PILL, &SP_PILL_L, NULL, "R2", bx + 274, by - 28);
    button(p, B_R1, &SP_PILL, &SP_PILL_L, NULL, "R1", bx + 274, by - 8);
    sprite(p->no_sticks ? &SP_DPAD_BODY : &SP_BODY, bx, by, C_BODY);
    sprite(p->no_sticks ? &SP_DPAD_BODYLINE : &SP_BODYLINE, bx, by, C_LINE);
    sprite_c(&SP_WELL, bx + 66, by + 61, C_WELL);
    sprite_c(&SP_WELL, bx + 274, by + 61, C_WELL);
    sprite_c(&SP_WELL_L, bx + 66, by + 61, C_SEAM);
    sprite_c(&SP_WELL_L, bx + 274, by + 61, C_SEAM);

    button(p, B_UP,    &SP_ARM_UP,    &SP_ARM_UP_L,    &SP_S_UP,    NULL, bx + 66, by + 42);
    button(p, B_DOWN,  &SP_ARM_DOWN,  &SP_ARM_DOWN_L,  &SP_S_DOWN,  NULL, bx + 66, by + 80);
    button(p, B_LEFT,  &SP_ARM_LEFT,  &SP_ARM_LEFT_L,  &SP_S_LEFT,  NULL, bx + 47, by + 61);
    button(p, B_RIGHT, &SP_ARM_RIGHT, &SP_ARM_RIGHT_L, &SP_S_RIGHT, NULL, bx + 85, by + 61);

    button(p, B_TRIANGLE, &SP_DISC, &SP_DISC_L, &SP_S_TRIANGLE, NULL, bx + 274, by + 32);
    button(p, B_CROSS,    &SP_DISC, &SP_DISC_L, &SP_S_CROSS,    NULL, bx + 274, by + 90);
    button(p, B_SQUARE,   &SP_DISC, &SP_DISC_L, &SP_S_SQUARE,   NULL, bx + 245, by + 61);
    button(p, B_CIRCLE,   &SP_DISC, &SP_DISC_L, &SP_S_CIRCLE,   NULL, bx + 303, by + 61);

    text_c(SMALLF, bx + 143, by + 30, C_DIM, "SELECT");
    text_c(SMALLF, bx + 199, by + 30, C_DIM, "START");
    button(p, B_SELECT, &SP_SMALL, &SP_SMALL_L, NULL, NULL, bx + 143, by + 54);
    button(p, B_START,  &SP_SMALL, &SP_SMALL_L, NULL, NULL, bx + 199, by + 54);

    if (p->no_sticks) return;
    sprite_c(&SP_SOCKET_L, bx + 120, by + 112, C_SEAM);
    sprite_c(&SP_SOCKET_L, bx + 220, by + 112, C_SEAM);
    draw_stick(p, 0, B_L3, bx + 120, by + 112);
    draw_stick(p, 1, B_R3, bx + 220, by + 112);
}

static void draw_small_stick(const Pad *p, int i, int cx)
{
    const Stick *s = &p->st[i];
    char t[48];
    text_c(SMALLF, cx, 238, C_DIM, i ? "Right stick" : "Left stick");
    draw_plot(s, cx, 308, 0);
    sprintf(t, "X %d  Y %d", s->x, s->y);
    text_c(SMALLF, cx, 363, C_TEXT, t);
    if (circle_done(s)) sprintf(t, "Circle error %.1f%%", s->error);
    else sprintf(t, "Circle: %d%% done", s->filled * 100 / SECTORS);
    text_c(SMALLF, cx, 379, circle_done(s) ? C_SEEN : C_DIM, t);
}

static void draw_pressure(const Pad *p, int x, int y)
{
    static const u8 order[12] = { B_LEFT, B_UP, B_DOWN, B_RIGHT, B_SQUARE, B_TRIANGLE,
                                  B_CROSS, B_CIRCLE, B_L1, B_L2, B_R1, B_R2 };
    static const Sprite *sym[12] = { &SP_S_RIGHT, &SP_S_LEFT, &SP_S_UP, &SP_S_DOWN,
        &SP_S_TRIANGLE, &SP_S_CIRCLE, &SP_S_CROSS, &SP_S_SQUARE, 0, 0, 0, 0 };
    const int h = 68;
    int i;
    char t[16];

    text_c(SMALLF, 320, y - 18, C_DIM, p->pressure ? "Pressure (0-255)" : "On/off only, no pressure");
    for (i = 0; i < 12; i++) {
        int b = order[i], cx = x + i * 27 + 14, v = p->press[b], pk = p->peak[b];
        int c = is_on(p, b) ? C_TEXT : C_DIM;
        rect(cx - 9, y + 16, 18, h, C_PANEL);
        rect(cx - 9, y + 16 + h - v * h / 255, 18, v * h / 255, C_ON);
        if (pk) rect(cx - 9, y + 16 + (h - 2) - pk * (h - 2) / 255, 18, 2, C_SEEN);
        sprintf(t, "%d", v); text_c(SMALLF, cx, y, c, t);
        if (sym[b]) sprite_c(sym[b], cx, y + 95, c);
        else text_c(SMALLF, cx, y + 88, c, btn_name[b]);
    }
}

static int no_pad(const Pad *p)
{
    if (p->connected && p->id != PAD_TYPE_NAMCOGUN) return 0;
    text_c(MAINF, 320, 200, C_TEXT, "Connect a controller to port 1 or port 2");
    text_c(MAINF, 320, 224, C_DIM, "It shows up here when you press a button");
    return 1;
}

static void page_buttons(const Pad *p)
{
    char t[64];
    int i, n = 0, all = p->no_sticks ? 14 : 16;

    if (no_pad(p)) return;
    draw_controller(p);

    for (i = 0; i < B_COUNT; i++) n += is_seen(p, i) != 0;
    text(SMALLF, 40, 70, C_DIM, "Tested");
    sprintf(t, "%d of %d", n, all);
    text(MAINF, 40, 85, n >= all ? C_SEEN : C_TEXT, t);
    text_r(SMALLF, 600, 70, C_DIM, "Last button");
    if (p->last >= 0) {
        text_r(MAINF, 600, 85, C_TEXT, btn_name[p->last]);
        sprintf(t, "%d %s", p->count[p->last], p->count[p->last] == 1 ? "press" : "presses");
        text_r(SMALLF, 600, 105, C_DIM, t);
    } else text_r(MAINF, 600, 85, C_TEXT, "none");

    if (!p->no_sticks) { draw_small_stick(p, 0, 92); draw_small_stick(p, 1, 548); }
    draw_pressure(p, 158, 292);
}

static void row(int x, int y, const char *label, const char *value, int c)
{
    text(SMALLF, x, y, C_DIM, label);
    text_r(SMALLF, x + 232, y, c, value);
}

static void page_sticks(const Pad *p)
{
    int i;
    char t[64];

    if (no_pad(p)) return;
    for (i = 0; i < 2; i++) {
        const Stick *s = &p->st[i];
        int cx = 176 + i * 288, x = cx - 116;
        float round = 100 - s->error;
        text(MAINF, x, 72, C_TEXT, i ? "Right stick" : "Left stick");
        sprintf(t, "X %d  Y %d", s->x, s->y);
        text_r(SMALLF, x + 232, 75, C_DIM, t);
        draw_plot(s, cx, 194, 1);

        if (circle_done(s)) {
            sprintf(t, "%.1f%%", round < 0 ? 0 : round); row(x, 300, "Circularity", t, C_SEEN);
            sprintf(t, "%.1f%%", s->error);              row(x, 316, "Average error", t, C_TEXT);
        } else {
            sprintf(t, "%d%% of circle done", s->filled * 100 / SECTORS);
            row(x, 300, "Circularity", t, C_ON);
            rect(x, 320, 232, 5, C_PANEL); rect(x, 320, 232 * s->filled / SECTORS, 5, C_ON);
        }
        sprintf(t, "%.0f%%", s->maxr * 100);  row(x, 332, "Furthest reach", t, C_TEXT);
        sprintf(t, "%.1f%%", s->r * 100);     row(x, 348, "Distance from centre", t, C_TEXT);
        if (s->still > 60 || s->rest > 0) sprintf(t, "%.1f%%", s->rest * 100);
        else strcpy(t, "let go of the stick");
        row(x, 364, "Worst drift at rest", t, C_TEXT);
    }
    text_c(SMALLF, 320, 385, C_DIM, "Thin ring = perfect circle. Average error: lower is better.");
}

static void page_drum(const Pad *p)
{
    static const char *name[D_COUNT] = { "Left rim", "Left face", "Right face", "Right rim" };
    static const char *jp[D_COUNT] = { "Ka", "Don", "Don", "Ka" };
    const Drum *d = &p->drum;
    const int cx = 320, cy = 216;
    const Sprite *fill[D_COUNT] = { &SP_RIM_LEFT, &SP_SKIN_LEFT, &SP_SKIN_RIGHT, &SP_RIM_RIGHT };
    const Sprite *edge[D_COUNT] = { &SP_RIM_LEFT_L, &SP_SKIN_LEFT_L, &SP_SKIN_RIGHT_L, &SP_RIM_RIGHT_L };
    int i, hz = gs->Mode == GS_MODE_PAL ? 50 : 60;
    char t[64];

    if (no_pad(p)) return;
    for (i = 0; i < D_COUNT; i++) {
        int left = i < 2, rim = i == D_RIM_L || i == D_RIM_R, x = left ? 40 : 600, y = rim ? 112 : 226;
        int lit = d->flash[i] || d->held[i];
        sprite(fill[i], left ? cx - fill[i]->w : cx, cy - fill[i]->h / 2, lit ? C_ON : rim ? C_BODY : C_PANEL);
        sprite(edge[i], left ? cx - edge[i]->w : cx, cy - edge[i]->h / 2, lit ? C_ON : d->hits[i] ? C_SEEN : C_LINE);
        if (!rim) text_c(MAINF, left ? cx - 36 : cx + 36, cy - 9, lit ? C_BG : d->hits[i] ? C_SEEN : C_TEXT, jp[i]);
        else      text_c(MAINF, left ? cx - 97 : cx + 97, cy - 9, lit ? C_BG : d->hits[i] ? C_SEEN : C_TEXT, jp[i]);

        (left ? text : text_r)(SMALLF, x, y, C_DIM, name[i]);
        sprintf(t, "%d %s", d->hits[i], d->hits[i] == 1 ? "hit" : "hits");
        (left ? text : text_r)(MAINF, x, y + 15, d->hits[i] ? C_SEEN : C_TEXT, t);
        sprintf(t, "longest %d ms", d->longest[i] * 1000 / hz);
        (left ? text : text_r)(SMALLF, x, y + 36, C_DIM, t);
    }
    if (p->id == PAD_TYPE_DIGITAL)
        text_c(SMALLF, 320, 76, d->looks_like_drum ? C_SEEN : C_DIM,
               d->looks_like_drum ? "This plays like a Taiko drum" : "Digital device: hit the drum 6 times to confirm it is a Taiko drum");
    else text_c(SMALLF, 320, 76, C_ON, "This is an analog controller, not a Taiko drum");

    if (d->gap)  sprintf(t, "Last gap %d ms", d->gap * 1000 / hz); else strcpy(t, "Last gap -");
    text_c(SMALLF, 140, 350, C_TEXT, t);
    if (d->best) sprintf(t, "Fastest roll %.1f hits/s", (float)hz / d->best); else strcpy(t, "Fastest roll -");
    text_c(SMALLF, 320, 350, C_TEXT, t);
    sprintf(t, "Double triggers %d", d->bounces);
    text_c(SMALLF, 500, 350, d->bounces ? C_BAD : C_TEXT, t);
    text_c(SMALLF, 320, 374, C_DIM, "Double trigger: one pad firing twice within 60 ms, often a worn sensor");
}

static void target(int x, int y, int c)
{
    sprite_c(&SP_TARGET, x, y, c);
    rect(x - 1, y - 16, 2, 32, c); rect(x - 16, y - 1, 32, 2, c);
}

static void page_gun(const Gun *g)
{
    int i, x, n = g->model == 1 ? 3 : G_COUNT;
    char t[96];

    rect(0, -40, 640, 540, C_PAPER);
    if (!g->present) {
        text_c(MAINF, 320, 150, C_INK, "No light gun found");
        text_c(SMALLF, 320, 186, C_INK2, "GunCon: controller port, plus its video plug");
        text_c(SMALLF, 320, 204, C_INK2, "GunCon 2: USB port, plus its video plug");
        text_c(SMALLF, 320, 236, C_INK2, "Both need a CRT TV. They can't aim on LCD, OLED or projectors.");
        if (!usb_ok) text_c(SMALLF, 320, 262, C_BAD, "The USB driver didn't load, so a GunCon 2 can't be found");
        return;
    }
    if (g->cal_step) {
        target(g->cal_step == 1 ? CAL_X1 : CAL_X2, g->cal_step == 1 ? CAL_Y1 : CAL_Y2, C_INK);
        text_c(MAINF, 320, 230, C_INK, "Calibration");
        text_c(SMALLF, 320, 254, C_INK2, g->cal_step == 1 ? "Shoot the target at the top left" : "Now shoot the target at the bottom right");
        return;
    }
    target(320, 250, C_INK2);
    target(CAL_X1, CAL_Y1, C_INK2); target(CAL_X2, CAL_Y1, C_INK2);
    target(CAL_X1, CAL_Y2, C_INK2); target(CAL_X2, CAL_Y2, C_INK2);

    sprintf(t, "%s, %s %d", g->model == 1 ? "GunCon" : "GunCon 2", g->model == 1 ? "port" : "USB", g->where + 1);
    text_c(MAINF, 320, 74, C_INK, t);
    if (g->aimed) sprintf(t, "Sees the screen    X %d  Y %d", g->x, g->y);
    else strcpy(t, g->problem ? "Light at the wrong time: lamp or sunlight near the gun?" : "Sees no light: aim at the screen, check the video plug");
    text_c(SMALLF, 320, 96, g->aimed ? C_INK : RGB(190, 40, 20), t);
    if (g->model == 2 && g->rate) { sprintf(t, "%d reports/s", g->rate); text_c(SMALLF, 320, 112, C_INK2, t); }

    if (g->shots && g->last_dist >= 0) sprintf(t, "Shot %d: %d px from the nearest target", g->shots, g->last_dist);
    else strcpy(t, g->cal_failed ? "Calibration failed: hold A and shoot to try again" :
                   g->calibrated ? "Calibrated. Shoot the targets" : "Shoot the targets");
    text_c(SMALLF, 320, 300, C_INK, t);

    for (i = 0, x = 320 - n * 25 + 25; i < n; i++, x += 50) {
        int on = g->now & (1 << i), seen = g->seen & (1 << i);
        rect(x - 23, 324, 46, 18, on ? C_ON : seen ? RGB(150, 226, 188) : RGB(204, 208, 218));
        text_c(SMALLF, x, 326, C_INK, i == G_TRIGGER ? "Trig" : gun_btn[i]);
    }
    for (i = 5; i >= 0; i--) {
        if (i >= g->shots) continue;
        sprite_c(&SP_SHOT, g->shot[i].x, g->shot[i].y, i ? RGB(224, 140, 110) : RGB(210, 40, 20));
        sprintf(t, "%d", g->shot[i].n);
        text(SMALLF, g->shot[i].x + 12, g->shot[i].y - 7, C_INK, t);
    }
    if (g->aimed) {
        rect(g->sx - 9, g->sy - 1, 18, 3, RGB(20, 90, 220));
        rect(g->sx - 1, g->sy - 9, 3, 18, RGB(20, 90, 220));
    }
}

static void page_cam(void)
{
    const UsbCam *c = &usb.cam;
    char t[96];
    int i;

    if (!usb_ok) { text_c(MAINF, 320, 200, C_BAD, "The USB driver didn't load"); return; }
    if (!c->present) {
        text_c(MAINF, 320, 190, C_TEXT, "No EyeToy found");
        text_c(SMALLF, 320, 216, C_DIM, "Plug it into either USB port. It shows up here by itself.");
        return;
    }
    rect(138, 70, 364, 274, C_PANEL);
    if (cam_w) camera_draw(140, 72, 360, 270);
    else {
        text_c(MAINF, 320, 96, C_TEXT, c->ready ? "Waiting for a picture..." : "Setting up the camera...");
        sprintf(t, "Setup %d of %d (tries the next after 4 seconds)", c->setup + 1, CAM_SETUPS);
        text_c(SMALLF, 320, 124, C_DIM, t);
        sprintf(t, "Packets %u    data %u KB", c->packets, c->bytes / 1024);
        text_c(SMALLF, 320, 154, C_TEXT, t);
        sprintf(t, "Picture starts %u    ends %u", c->heads, c->ends);
        text_c(SMALLF, 320, 174, C_TEXT, t);
        sprintf(t, "Complete %u    lost %u    not JPEG %u", c->frames, c->dropped, c->not_jpeg);
        text_c(SMALLF, 320, 194, C_TEXT, t);
        sprintf(t, "Can't decode %d    last size %d KB", cam_bad, cam_kb);
        text_c(SMALLF, 320, 214, C_TEXT, t);
        sprintf(t, "Transfer result %Xh    USB error %Xh", c->result, c->error);
        text_c(SMALLF, 320, 234, c->error ? C_BAD : C_TEXT, t);
        for (i = 0; i < 16; i++) sprintf(t + i * 3, "%02X ", c->first[i]);
        text_c(SMALLF, 320, 264, C_DIM, "Header and first data bytes:");
        text_c(SMALLF, 320, 282, C_TEXT, t);
        text_c(SMALLF, 320, 314, C_DIM, "If it stays like this, take a photo of this page");
    }
    if (c->sensor > 0) sprintf(t, "EyeToy 054C:%04X    sensor %04X", c->product, c->sensor);
    else sprintf(t, "EyeToy 054C:%04X", c->product);
    text_c(SMALLF, 320, 352, C_SEEN, t);
    if (cam_w) {
        sprintf(t, "%d x %d    %d pictures/s    %d KB each    %u lost    %d damaged", cam_w, cam_h, cam_fps, cam_kb, c->dropped, cam_bad);
        text_c(SMALLF, 320, 370, C_TEXT, t);
    }
}

static void card_row(int x, int y, const char *label, const char *value, int c)
{
    text(SMALLF, x, y, C_DIM, label);
    text_r(SMALLF, x + 244, y, c, value);
}

static void size_text(char *t, unsigned pages, unsigned page_size)
{
    unsigned kb = pages / 1024 * page_size + pages % 1024 * page_size / 1024;
    if (kb < 1024) sprintf(t, "%u KB", kb);
    else if (kb % 1024) sprintf(t, "%.1f MB", kb / 1024.0f);
    else sprintf(t, "%u MB", kb / 1024);
}

static void draw_card(int i, int x)
{
    static const char *mg[] = { "No", "Partly", "Unclear", "Yes" };
    static const int mg_col[] = { C_BAD, C_ON, C_ON, C_SEEN };
    static const char *mg_note[] = { "The MagicGate check failed", "Passes check, can't encrypt data",
                                     "Answers, but test value changed", "Check and encryption test passed" };
    const CardInfo *c = &cards.slot[i];
    int here = c->state == CARD_PS1 || c->state == CARD_PS2 || c->state == CARD_BAD, mid = x + 134;
    char t[64];

    rect(x, 74, 268, 270, C_PANEL);
    sprintf(t, "Slot %d", i + 1);
    text(MAINF, x + 12, 82, C_TEXT, t);
    text_r(MAINF, x + 256, 82, c->state == CARD_BAD ? C_BAD : here ? C_SEEN : C_DIM,
           c->state == CARD_CHECKING ? "Testing..." : c->state == CARD_NONE ? "Empty" : "Card present");
    rect(x + 12, 106, 244, 2, C_SEAM);

    if (c->state == CARD_NONE) {
        text_c(SMALLF, mid, 206, C_TEXT, "Insert a memory card");
        return;
    }
    if (c->state == CARD_CHECKING) { text_c(SMALLF, mid, 196, C_DIM, "Reading the slot..."); return; }
    if (c->state == CARD_BAD) {
        text_c(SMALLF, mid, 180, C_BAD, "The card answers, but not correctly");
        text_c(SMALLF, mid, 200, C_DIM, "Clean its contacts and try again");
        return;
    }

    size_text(t, c->pages, c->page_size);
    text_c(MAINF, mid, 118, C_TEXT, t);
    text_c(SMALLF, mid, 138, C_DIM, c->state == CARD_PS1 ? "PlayStation 1 memory card" : "PlayStation 2 memory card");

    text(MAINF, x + 12, 168, C_TEXT, "MagicGate");
    if (c->state == CARD_PS1) {
        text_r(MAINF, x + 256, 168, C_BAD, "No");
        text(SMALLF, x + 12, 188, C_DIM, "PS1 cards never have it");
        rect(x + 12, 212, 244, 2, C_SEAM);
        card_row(x + 12, 224, "Read test", c->readable ? "OK" : "Failed", c->readable ? C_SEEN : C_BAD);
        card_row(x + 12, 244, "Formatted", c->formatted ? "Yes" : c->readable ? "No" : "Unknown", c->formatted ? C_TEXT : C_ON);
        return;
    }
    text_r(MAINF, x + 256, 168, mg_col[c->magicgate], mg[c->magicgate]);
    text(SMALLF, x + 12, 188, C_DIM, mg_note[c->magicgate]);
    rect(x + 12, 212, 244, 2, C_SEAM);

    card_row(x + 12, 224, "Read test", c->readable ? "OK" : "Failed", c->readable ? C_SEEN : C_BAD);
    if (c->formatted) {
        char f[32];
        size_text(f, c->fs_pages, c->page_size);
        sprintf(t, "Yes, for %s", f);
        card_row(x + 12, 244, "Formatted", t, c->fs_pages == c->pages ? C_TEXT : C_BAD);
    } else card_row(x + 12, 244, "Formatted", c->readable ? "No" : "Unknown", C_ON);
    sprintf(t, "%u x %u bytes", c->pages, c->page_size); card_row(x + 12, 264, "Pages", t, C_TEXT);
    sprintf(t, "%u pages", c->block_pages);              card_row(x + 12, 284, "Erase block", t, C_TEXT);
    sprintf(t, "%02Xh", c->flags);                       card_row(x + 12, 304, "Card flags", t, C_TEXT);
}

static void page_cards(void)
{
    if (!cards_ok) { text_c(MAINF, 320, 200, C_BAD, "The memory card driver didn't load"); return; }
    draw_card(0, 40);
    draw_card(1, 332);
    text_c(SMALLF, 320, 356, C_DIM, "This only reads from the cards. Your saves are not changed.");
    text_c(SMALLF, 320, 374, C_DIM, "Size is what the card reports about itself.");
}

static void page_buzz(void)
{
    static const int col[Z_COUNT] = { RGB(224, 48, 40), RGB(250, 214, 40), RGB(60, 190, 80), RGB(250, 140, 30), RGB(50, 120, 240) };
    static const int order[4] = { Z_BLUE, Z_ORANGE, Z_GREEN, Z_YELLOW };
    const BuzzSet *s = &party.buzz[cur_buzz];
    const Buzz *b = &buzzers[cur_buzz];
    char t[64];
    int i, k, n = 0;

    if (!party_ok) { text_c(MAINF, 320, 200, C_BAD, "The USB driver didn't load"); return; }
    if (!s->present) {
        text_c(MAINF, 320, 190, C_TEXT, "No Buzz! buzzers found");
        text_c(SMALLF, 320, 216, C_DIM, "Plug the buzzers or the wireless receiver into a USB port");
        return;
    }
    for (i = 0; i < 20; i++) n += (b->seen >> i) & 1;
    sprintf(t, "%s Buzz! buzzers%s", s->wireless ? "Wireless" : "Wired", party.buzz[1 - cur_buzz].present ? cur_buzz ? ", set 2" : ", set 1" : "");
    text(SMALLF, 40, 72, C_SEEN, t);
    sprintf(t, "Tested %d of 20", n);
    text_r(SMALLF, 600, 72, n == 20 ? C_SEEN : C_TEXT, t);

    for (i = 0; i < 4; i++) {
        int x = 40 + i * 142, mid = x + 67, bits = b->now >> (5 * i), seen = b->seen >> (5 * i);
        int lit = lights || (bits & 1);
        rect(x, 92, 134, 262, C_PANEL);
        sprintf(t, "Player %d", i + 1);
        text_c(MAINF, mid, 98, b->first == i ? C_ON : C_TEXT, t);
        sprite_c(&SP_TARGET, mid, 152, lit ? RGB(255, 90, 70) : (seen & 1) ? C_SEEN : C_LINE);
        sprite_c(&SP_DISC, mid, 152, (bits & 1) ? RGB(255, 120, 100) : RGB(130, 32, 30));
        text_c(SMALLF, mid, 184, C_ON, b->first == i ? "First!" : "");
        for (k = 0; k < 4; k++) {
            int z = order[k], on = (bits >> z) & 1, y = 206 + k * 26;
            rect(x + 17, y, 100, 20, on ? RGB(255, 255, 255) : (seen >> z) & 1 ? C_SEEN : C_LINE);
            rect(x + 19, y + 2, 96, 16, on ? col[z] : RGB((col[z] >> 16) / 3, ((col[z] >> 8) & 255) / 3, (col[z] & 255) / 3));
        }
        sprintf(t, "%d %s", b->count[i], b->count[i] == 1 ? "buzz" : "buzzes");
        text_c(SMALLF, mid, 324, C_DIM, t);
    }
    text_c(SMALLF, 320, 366, C_DIM, "Green outline: tested. The buzzer lights up while its big button is held.");
}

static void draw_voice(int i, int x)
{
    const Voice *v = &voice[i];
    int k, c = v->heard > 5 ? C_SEEN : C_DIM, w;
    char t[64], note[8];

    rect(x, 92, 268, 262, C_PANEL);
    sprintf(t, "Microphone %d", i + 1);
    text(MAINF, x + 12, 98, C_TEXT, t);
    text_r(SMALLF, x + 256, 101, c, v->heard > 5 ? "works" : "sing or tap it");

    rect(x + 6, 124, 256, 84, C_IDLE);
    rect(x + 6, 165, 256, 2, C_BODY);
    for (k = 0; k < WAVE; k++) {
        int top = 166 - v->hi[k] * 40 / 128, bot = 166 - v->lo[k] * 40 / 128;
        rect(x + 6 + k, top, 1, bot - top + 2, C_SEEN);
    }

    rect(x + 12, 218, 244, 14, C_IDLE);
    w = (int)((v->level + 60) * 244 / 60); if (w < 0) w = 0; if (w > 244) w = 244;
    rect(x + 12, 218, w, 14, v->level > -3 ? C_BAD : v->level > -12 ? C_ON : C_SEEN);
    w = (int)((v->peak + 60) * 244 / 60); if (w > 241) w = 241;
    if (w > 0) rect(x + 12 + w, 218, 3, 14, C_TEXT);

    sprintf(t, "%.0f dB", v->level);
    card_row(x + 12, 240, "Level", t, C_TEXT);
    sprintf(t, "%.0f dB", v->loudest);
    card_row(x + 12, 258, "Loudest", t, C_TEXT);
    if (v->quietest <= 0) sprintf(t, "%.0f dB", v->quietest); else strcpy(t, "-");
    card_row(x + 12, 276, "Background noise", t, C_TEXT);
    sprintf(t, "%d", v->clipped);
    card_row(x + 12, 294, "Overloaded samples", t, v->clipped ? C_BAD : C_TEXT);
    text(MAINF, x + 12, 320, C_TEXT, "Pitch");
    if (v->pitch > 0) {
        int cents = note_name(v->pitch, note);
        sprintf(t, "%s  %+d   %.0f Hz", note, cents, v->pitch);
    } else strcpy(t, "-");
    text_r(MAINF, x + 256, 320, v->pitch > 0 ? C_ON : C_DIM, t);
}

static void page_mic(void)
{
    const MicInfo *m = &party.mic;
    char t[96];

    if (!party_ok) { text_c(MAINF, 320, 200, C_BAD, "The USB driver didn't load"); return; }
    if (!m->present) {
        text_c(MAINF, 320, 190, C_TEXT, "No microphone found");
        text_c(SMALLF, 320, 216, C_DIM, "Plug the SingStar box or a USB microphone into a USB port");
        return;
    }
    sprintf(t, "%s  %04X:%04X", m->vendor == 0x1415 ? "SingStar" : "USB microphone", m->vendor, m->product);
    text(SMALLF, 40, 72, C_SEEN, t);
    sprintf(t, "%d Hz, %d bit, %s", m->rate, m->bits, m->channels == 2 ? "2 channels" : "1 channel");
    text_r(SMALLF, 600, 72, C_TEXT, t);
    if (m->channels == 2) { draw_voice(0, 40); draw_voice(1, 332); } else draw_voice(0, 186);
    sprintf(t, "Packets %u    data %u KB    lost %u    USB error %Xh", m->packets, m->bytes / 1024, m->lost, m->error);
    text_c(SMALLF, 320, 360, m->running && !m->error ? C_DIM : C_BAD, t);
    if (monitor_failed) text_c(SMALLF, 320, 380, C_BAD, "The sound player didn't start");
    else if (monitor_on) {
        sprintf(t, "TV sound ON, volume %d%%. If it howls, turn it down or move away from the TV.", monitor_volume);
        text_c(SMALLF, 320, 380, C_ON, t);
    } else text_c(SMALLF, 320, 380, C_DIM, "TV sound off");
}

static void go_to(int p)
{
    page = (p + P_COUNT) % P_COUNT;
    camera_show(page == P_CAM);
}

static void title_bar(const char *t)
{
    text(MAINF, 40, 26, C_TEXT, t);
    rect(40, 54, 560, 2, C_ON);
}

static void draw_menu(void)
{
    static const char *name[M_COUNT] = { "Video", "Sound", "Console info", "Controllers", "Memory cards", "Exit" };
    static const char *what[M_COUNT] = {
        "Geometry, colours, gamma, sharpness and more, in 240p to 1080i",
        "Left and right speaker, tones, sweep and noise",
        "Model, region, versions, chips, picture settings",
        "Buttons, sticks, Taiko, light gun, EyeToy, Buzz!, SingStar",
        "Size, type and MagicGate for both slots",
        "Back to the PS2 menu" };
    int i;
    title_bar("PS2 TestTool");
    for (i = 0; i < M_COUNT; i++) {
        int y = 72 + i * 53;
        rect(40, y, 560, 47, i == menu_sel ? C_BODY : C_PANEL);
        if (i == menu_sel) rect(40, y, 4, 47, C_ON);
        text(MAINF, 62, y + 4, i == menu_sel ? C_ON : C_TEXT, name[i]);
        text(SMALLF, 62, y + 27, C_DIM, what[i]);
    }
    text_c(SMALLF, 320, 404, C_DIM, "Up/Down: choose    CROSS or START: open");
}

static void leave_section(void)
{
    if (section == M_PADS) { camera_show(0); party_update(0, 0); cur_gun = 0; page = P_BUTTONS; }
    if (section == M_SOUND) sound_leave();
    section = M_MENU;
}

static int had_gun[4], had_cam, had_drum[2], had_buzz[2], had_mic;

static void open_section(int s)
{
    int i;
    section = s;
    if (s == M_INFO) info_collect();
    if (s == M_SOUND) { progress("Sound", "Starting the sound chip"); sound_start(); }
    if (s == M_PADS) {
        for (i = 0; i < 2; i++) clear_pad(&pads[i]);
        memset(had_gun, 0, sizeof had_gun); memset(had_buzz, 0, sizeof had_buzz); memset(had_drum, 0, sizeof had_drum);
        had_cam = had_mic = 0;
        go_to(P_BUTTONS);
    }
}

static void menu_buttons(unsigned *fresh, unsigned *repeat)
{
    static int held;
    unsigned now = 0;
    int i;
    *fresh = 0;
    for (i = 0; i < 2; i++) if (pads[i].id != PAD_TYPE_NAMCOGUN) { *fresh |= pads[i].fresh; now |= pads[i].now; }
    for (i = 0; i < 4; i++) if (guns[i].present && section == M_MENU) {
        if (guns[i].fresh & (1 << G_A)) *fresh |= PAD_DOWN;
        if (guns[i].fresh & ((1 << G_TRIGGER) | (1 << G_START))) *fresh |= PAD_CROSS;
    }
    held = now & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT) ? held + 1 : 0;
    *repeat = *fresh | (held > 20 && held % 4 == 0 ? now : 0);
}

static void clear_screen(void)
{
    gsKit_clear(gs, GS_SETREG_RGBAQ(C_BG >> 16, (C_BG >> 8) & 255, C_BG & 255, 0x80, 0));
}

void progress(const char *title, const char *what)
{
    clear_screen();
    title_bar(title);
    text(MAINF, 60, 150, C_ON, what);
    text(SMALLF, 60, 190, C_DIM, "If the screen stays like this, take a photo of it.");
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
    gsKit_vsync_wait();
    gsKit_vsync_wait();
}

static int simple_section(void)
{
    unsigned fresh, repeat;
    int back;

    menu_buttons(&fresh, &repeat);
    back = fresh & (PAD_TRIANGLE | PAD_CIRCLE);
    if (section == M_VIDEO) {
        int was = video_running;
        video_input(fresh, repeat);
        if (video_running) { video_draw(); return 0; }
        if (was) back = 0;
    }
    if (section == M_MENU) {
        if (repeat & (PAD_UP | PAD_LEFT | PAD_L1)) menu_sel = (menu_sel + M_COUNT - 1) % M_COUNT;
        if (repeat & (PAD_DOWN | PAD_RIGHT | PAD_R1)) menu_sel = (menu_sel + 1) % M_COUNT;
        if (fresh & (PAD_CROSS | PAD_START)) {
            if (menu_sel == M_EXIT) return 1;
            open_section(menu_sel);
            if (section == M_PADS) { clear_screen(); return 0; }
        }
    } else if (back) leave_section();
    else if (section == M_SOUND) sound_input(fresh, repeat);
    else if (section == M_INFO) {
        if (fresh & (PAD_LEFT | PAD_L1)) info_page = (info_page + INFO_PAGES - 1) % INFO_PAGES;
        if (fresh & (PAD_RIGHT | PAD_R1)) info_page = (info_page + 1) % INFO_PAGES;
    } else if (section == M_CARDS && (fresh & PAD_CROSS)) cards_retest();

    clear_screen();
    switch (section) {
    case M_MENU:  draw_menu(); break;
    case M_VIDEO: title_bar("Video"); video_list(); text_c(SMALLF, 320, 404, C_DIM, "CROSS: start the test    TRIANGLE: menu"); break;
    case M_SOUND: title_bar("Sound"); sound_update(); sound_draw(); text_c(SMALLF, 320, 404, C_DIM, "CROSS: play/stop    L1: left speaker    R1: right speaker    TRIANGLE: menu"); break;
    case M_INFO: {
        char t[60];
        sprintf(t, "Console info: %s", info_title[info_page]);
        title_bar(t);
        sprintf(t, "%d of %d", info_page + 1, INFO_PAGES);
        text_r(SMALLF, 600, 32, C_DIM, t);
        info_update(); info_draw(info_page);
        text_c(SMALLF, 320, 404, C_DIM, "Left/Right: more    TRIANGLE: menu");
        break;
    }
    case M_CARDS: title_bar("Memory cards"); page_cards(); text_c(SMALLF, 320, 404, C_DIM, cards_ok ? "CROSS: test again    TRIANGLE: menu" : "TRIANGLE: menu"); break;
    }
    return 0;
}

int main(void)
{
    int i, hold_reset = 0, hold_exit = 0, hold_ab = 0;

    SifInitRpc(0);
    while (!SifIopReset("", 0)) ;
    while (!SifIopSync()) ;
    SifInitRpc(0);
    SifLoadFileInit();

    gfx_init();
    camera_init();
    progress("Starting", "1 of 3: controllers, USB and memory cards");
    input_init();
    progress("Starting", "2 of 3: Buzz! and microphones");
    party_init();
    progress("Starting", "3 of 3: console version");
    info_init();

    for (;;) {
        int want_reset = 0, want_exit = 0, want_ab = 0, move = 0;

        input_update();
        cards_update(section == M_CARDS);
        if (section != M_PADS) {
            hold_reset = hold_exit = hold_ab = 0;
            if (simple_section()) break;
            gsKit_queue_exec(gs);
            gsKit_sync_flip(gs);
            continue;
        }

        for (i = 0; i < 2; i++) {
            const Pad *p = &pads[i];
            if (p->id == PAD_TYPE_NAMCOGUN) continue;
            if (p->fresh) cur = i;
            if (p->now & PAD_SELECT) {
                if (p->now & PAD_START) want_reset = 1;
                else if (p->now & PAD_TRIANGLE) want_exit = 1;
                else if (p->fresh & (PAD_LEFT | PAD_L1)) move = -1;
                else if (p->fresh & (PAD_RIGHT | PAD_R1)) move = 1;
            } else if (page == P_CAM && (p->fresh & PAD_CROSS)) camera_led(led = !led);
            else if (page == P_BUZZ && (p->fresh & PAD_CROSS)) lights = !lights;
            else if (page == P_MIC && party.mic.present) {
                if (p->fresh & PAD_CROSS) party_monitor(!monitor_on);
                if (p->fresh & PAD_UP) party_volume(10);
                if (p->fresh & PAD_DOWN) party_volume(-10);
            }
            if (p->drum.looks_like_drum && !had_drum[i] && page == P_BUTTONS) go_to(P_DRUM);
            had_drum[i] = p->drum.looks_like_drum;
        }
        if (!pads[cur].connected && pads[!cur].connected) cur = !cur;

        for (i = 0; i < 4; i++) {
            const Gun *g = &guns[i];
            if (g->present && !had_gun[i]) { cur_gun = i; if (page == P_BUTTONS) go_to(P_GUN); }
            had_gun[i] = g->present;
            if (!g->present) continue;
            if (g->fresh) cur_gun = i;
            if ((g->now & (1 << G_A)) && (g->now & (1 << G_B))) want_ab = 1;
            if (g->now & (1 << G_SELECT)) {
                if (g->now & (1 << G_START)) want_reset = 1;
                if (g->fresh & (1 << G_LEFT)) move = -1;
                if (g->fresh & (1 << G_RIGHT)) move = 1;
            }
        }
        if (!guns[cur_gun].present) for (i = 0; i < 4; i++) if (guns[i].present) { cur_gun = i; break; }

        if (usb.cam.present && !had_cam) { led = 0; if (page == P_BUTTONS) go_to(P_CAM); }
        had_cam = usb.cam.present;

        party_update(page == P_MIC, lights && page == P_BUZZ);
        for (i = 0; i < 2; i++) {
            if (party.buzz[i].present && !had_buzz[i]) { cur_buzz = i; if (page == P_BUTTONS) go_to(P_BUZZ); }
            had_buzz[i] = party.buzz[i].present;
            if (buzzers[i].fresh) cur_buzz = i;
        }
        if (!party.buzz[cur_buzz].present && party.buzz[!cur_buzz].present) cur_buzz = !cur_buzz;
        if (party.mic.present && !had_mic && page == P_BUTTONS) go_to(P_MIC);
        had_mic = party.mic.present;

        hold_ab = want_ab ? hold_ab + 1 : 0;
        if (hold_ab == 60) move = 1;
        if (move) {
            int to = (page + move + P_COUNT) % P_COUNT;
            go_to(has_page(to) ? to : to + move);
        }
        if (!has_page(page)) go_to(P_BUTTONS);

        hold_reset = want_reset ? hold_reset + (hold_reset < 91) : 0;
        hold_exit  = want_exit && !want_reset ? hold_exit + 1 : 0;
        if (hold_reset == 90) {
            if (page == P_GUN) clear_gun(&guns[cur_gun]);
            else if (page == P_BUZZ) clear_buzz(cur_buzz);
            else if (page == P_MIC) clear_voices();
            else clear_pad(&pads[cur]);
        }
        if (hold_exit >= 90) { leave_section(); continue; }

        if (page == P_CAM) camera_update();

        gsKit_clear(gs, GS_SETREG_RGBAQ(C_BG >> 16, (C_BG >> 8) & 255, C_BG & 255, 0x80, 0));
        {
            const Pad *p = &pads[cur];
            const char *hint = NULL;
            switch (page) {
            case P_BUTTONS: page_buttons(p); if (p->motors) hint = "SELECT + L2: strong rumble    SELECT + R2: light rumble"; break;
            case P_STICKS:  page_sticks(p); hint = "Roll each stick slowly around its edge, then let go"; break;
            case P_DRUM:    page_drum(p); hint = "On the drum: SELECT + rim changes the page"; break;
            case P_GUN:     page_gun(&guns[cur_gun]); if (guns[cur_gun].present) hint = "Hold A and shoot: calibrate    Hold A + B: next page"; break;
            case P_CAM:     page_cam(); if (usb.cam.present) hint = "CROSS: light on/off"; break;
            case P_BUZZ:    page_buzz(); if (party.buzz[cur_buzz].present) hint = "CROSS: all lights on/off"; break;
            case P_MIC:     page_mic(); if (party.mic.present) hint = "CROSS: hear the microphones on/off    UP/DOWN: volume"; break;
            }
            draw_header();
            draw_footer(hint, hold_reset < 90 ? hold_reset : 0, hold_exit);
        }
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }

    party_update(0, 0);
    input_stop();
    SifExitRpc();
    LoadExecPS2("rom0:OSDSYS", 0, NULL);
    return 0;
}
