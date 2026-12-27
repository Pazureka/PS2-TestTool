#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gfx.h"
#include "input.h"

extern unsigned char usbd_irx[], usbinput_irx[], cardinfo_irx[];
extern unsigned int size_usbd_irx, size_usbinput_irx, size_cardinfo_irx;

const u16 btn_mask[B_COUNT] = {
    PAD_RIGHT, PAD_LEFT, PAD_UP, PAD_DOWN, PAD_TRIANGLE, PAD_CIRCLE, PAD_CROSS,
    PAD_SQUARE, PAD_L1, PAD_R1, PAD_L2, PAD_R2, PAD_SELECT, PAD_START, PAD_L3, PAD_R3 };
const char *btn_name[B_COUNT] = {
    "Right", "Left", "Up", "Down", "Triangle", "Circle", "Cross", "Square",
    "L1", "R1", "L2", "R2", "Select", "Start", "L3", "R3" };
const char *gun_btn[G_COUNT] = {
    "Trigger", "A", "B", "C", "Select", "Start", "Up", "Down", "Left", "Right" };

enum { CFG_DETECT, CFG_MODE, CFG_PRESS, CFG_ACT, CFG_DONE };

Pad pads[2];
Gun guns[4];
UsbStatus usb;
int usb_ok;
CardStatus cards;
int cards_ok;
static char pad_buf[2][256] __attribute__((aligned(64)));

static void clear_stick(Stick *s)
{
    memset(s->reach, 0, sizeof s->reach);
    s->maxr = s->rest = s->error = 0; s->still = s->filled = 0;
}

static float angle_of(int x, int y) { return atan2f(y - 127.5f, x - 127.5f); }
static float dist_of(int x, int y)
{
    float dx = (x - 127.5f) / 127.5f, dy = (y - 127.5f) / 127.5f;
    return sqrtf(dx * dx + dy * dy);
}

static void mark_reach(Stick *s, float a, float r)
{
    int k = (int)((a + (float)M_PI) * SECTORS / (2 * (float)M_PI));
    k = ((k % SECTORS) + SECTORS) % SECTORS;
    if (r > s->reach[k]) s->reach[k] = r;
}

static void update_stick(Stick *s, int x, int y)
{
    float r = dist_of(x, y), sum = 0;
    int k;

    if (r > 0.5f) {
        float a = angle_of(x, y);
        mark_reach(s, a, r);
        if (s->r > 0.5f) {
            float a0 = angle_of(s->x, s->y), d = a - a0, step = (float)M_PI / SECTORS;
            int n, i;
            if (d > (float)M_PI) d -= 2 * (float)M_PI;
            if (d < -(float)M_PI) d += 2 * (float)M_PI;
            n = (int)(fabsf(d) / step);
            if (n * step <= (float)M_PI / 4)
                for (i = 1; i < n; i++) mark_reach(s, a0 + d * i / n, s->r + (r - s->r) * i / n);
        }
    }
    s->x = x; s->y = y; s->r = r;
    if (r > s->maxr) s->maxr = r;

    if (r < 0.35f && abs(x - s->sx) <= 2 && abs(y - s->sy) <= 2) {
        if (++s->still > 60 && r > s->rest) s->rest = r;
    } else { s->still = 0; s->sx = x; s->sy = y; }

    s->filled = 0;
    for (k = 0; k < SECTORS; k++)
        if (s->reach[k] > 0) { s->filled++; sum += fabsf(s->reach[k] - 1.0f); }
    s->error = s->filled ? sum * 100 / s->filled : 0;
}

static const int drum_btn[D_COUNT] = { B_L1, B_LEFT, B_CIRCLE, B_R1 };

static void update_drum(Pad *p)
{
    Drum *d = &p->drum;
    const u16 drum = PAD_L1 | PAD_LEFT | PAD_CIRCLE | PAD_R1;
    int i, hit = 0;

    d->idle++;
    for (i = 0; i < D_COUNT; i++) {
        int m = btn_mask[drum_btn[i]];
        d->since[i]++;
        if (d->flash[i]) d->flash[i]--;
        if (p->now & PAD_SELECT) continue;
        if (p->fresh & m) {
            if (d->hits[i] && d->since[i] <= 3) d->bounces++;
            d->hits[i]++; d->since[i] = 0; d->held[i] = 0; d->flash[i] = 10; d->last = i;
            hit = 1;
        }
        if (p->now & m) {
            if (++d->held[i] > d->longest[i]) d->longest[i] = d->held[i];
            if (d->held[i] > 5) d->quick = -1000;
        } else if (d->held[i]) { d->held[i] = 0; d->quick++; }
    }
    if (p->now & ~(drum | PAD_SELECT | PAD_START)) d->quick = -1000;
    if (d->idle > 180 && d->quick < 0) d->quick = 0;
    if (hit) {
        d->gap = d->idle < 120 ? d->idle : 0;
        if (d->gap > 1 && (!d->best || d->gap < d->best)) d->best = d->gap;
        d->idle = 0;
    }
    if (p->id == PAD_TYPE_DIGITAL && d->quick >= 6) d->looks_like_drum = 1;
}

void clear_pad(Pad *p)
{
    int drum = p->drum.looks_like_drum;
    p->seen = 0; p->last = -1; p->muted = p->now;
    memset(p->count, 0, sizeof p->count);
    memset(p->peak, 0, sizeof p->peak);
    clear_stick(&p->st[0]); clear_stick(&p->st[1]);
    memset(&p->drum, 0, sizeof p->drum);
    p->drum.last = -1; p->drum.looks_like_drum = drum;
}

static void reset_pad(Pad *p)
{
    memset(p, 0, sizeof *p);
    clear_pad(p);
    p->st[0].x = p->st[0].y = p->st[1].x = p->st[1].y = 128;
}

static void next_cfg(Pad *p, int cfg) { p->cfg = cfg; p->timer = 0; p->tries = 0; }

static void configure(Pad *p, int port, int state)
{
    int i, n, req;

    if (p->cfg == CFG_DONE || state != PAD_STATE_STABLE) return;
    p->timer++;

    if (p->cfg == CFG_DETECT) {
        int ds = 0;
        if (p->timer < 10) return;
        n = padInfoMode(port, 0, PAD_MODETABLE, -1);
        for (i = 0; i < n; i++)
            if (padInfoMode(port, 0, PAD_MODETABLE, i) == PAD_TYPE_DUALSHOCK) ds = 1;
        next_cfg(p, ds ? CFG_MODE : CFG_DONE);
        return;
    }

    if (p->timer == 1) {
        int ok = 1;
        if (p->cfg == CFG_MODE)
            ok = padSetMainMode(port, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
        else if (p->cfg == CFG_PRESS) {
            if (!padInfoPressMode(port, 0)) { next_cfg(p, CFG_ACT); return; }
            ok = padEnterPressMode(port, 0);
        } else {
            static const char align[6] = { 0, 1, -1, -1, -1, -1 };
            if (!padInfoAct(port, 0, -1, 0)) { next_cfg(p, CFG_DONE); return; }
            ok = padSetActAlign(port, 0, align);
        }
        if (!ok) p->timer = 0;
        if (!ok && ++p->tries > 60) next_cfg(p, p->cfg + 1);
        return;
    }
    if (p->timer < 4) return;
    req = padGetReqState(port, 0);
    if (req == PAD_RSTAT_BUSY && p->timer < 120) return;
    if (req == PAD_RSTAT_FAILED && ++p->tries < 5) { p->timer = 0; return; }
    if (req == PAD_RSTAT_COMPLETE && p->cfg == CFG_ACT) p->motors = 1;
    next_cfg(p, p->cfg + 1);
}

static void update_pad(int port)
{
    Pad *p = &pads[port];
    struct padButtonStatus b;
    const u8 *raw;
    int i, big, small, state = padGetState(port, 0);

    p->fresh = 0;
    if (state == PAD_STATE_DISCONN) {
        if (p->connected) reset_pad(p);
        return;
    }
    configure(p, port, state);
    if (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1) return;

    memset(&b, 0, sizeof b);
    if (!padRead(port, 0, &b) || b.ok != 0) return;
    if (p->connected && p->id != b.mode >> 4 && p->cfg == CFG_DONE && !p->analog) {
        reset_pad(p);
        return;
    }
    p->connected = 1;
    p->id = b.mode >> 4;
    p->analog = p->id == PAD_TYPE_DUALSHOCK || p->id == PAD_TYPE_ANALOG;
    p->pressure = b.mode == 0x79;
    if (p->age < 120) p->age++;
    p->no_sticks = !p->analog && (p->cfg == CFG_DONE || p->age >= 120);
    p->rawx = b.rjoy_h | b.rjoy_v << 8;
    p->rawy = b.ljoy_h | b.ljoy_v << 8;

    b.btns ^= 0xffff;
    p->fresh = b.btns & ~p->now;
    p->now = b.btns;
    p->muted &= b.btns;
    p->seen |= b.btns & ~p->muted;
    for (i = 0; i < B_COUNT; i++)
        if (p->fresh & btn_mask[i]) { p->count[i]++; p->last = i; }

    raw = &b.right_p;
    for (i = 0; i < 12; i++) {
        p->press[i] = p->pressure ? raw[i] : (p->now & btn_mask[i]) ? 255 : 0;
        if (p->press[i] > p->peak[i]) p->peak[i] = p->press[i];
    }
    if (p->analog) {
        update_stick(&p->st[0], b.ljoy_h, b.ljoy_v);
        update_stick(&p->st[1], b.rjoy_h, b.rjoy_v);
    }
    if (p->id != PAD_TYPE_NAMCOGUN) update_drum(p);

    if (p->motors && p->cfg == CFG_DONE) {
        int sel = p->now & PAD_SELECT;
        big   = (sel && (p->now & PAD_L2)) ? p->press[B_L2] : 0;
        if (big && big < 64) big = 64;
        small = (sel && (p->now & PAD_R2)) ? 1 : 0;
        if (big != p->act_big || small != p->act_small) {
            p->act[0] = small; p->act[1] = big;
            p->act[2] = p->act[3] = p->act[4] = p->act[5] = 0;
            if (padSetActDirect(port, 0, p->act)) { p->act_big = big; p->act_small = small; }
        }
    }
}

const char *pad_type(const Pad *p)
{
    if (!p->connected) return "empty";
    if (p->cfg != CFG_DONE && p->analog) return "detecting...";
    switch (p->id) {
    case PAD_TYPE_DUALSHOCK: return p->pressure ? "DualShock 2" : "DualShock";
    case PAD_TYPE_DIGITAL:   return p->drum.looks_like_drum ? "Taiko drum" : "digital pad";
    case PAD_TYPE_ANALOG:    return "analog stick";
    case PAD_TYPE_NEJICON:   return "NeGcon";
    case PAD_TYPE_KONAMIGUN: return "Konami light gun";
    case PAD_TYPE_NAMCOGUN:  return "GunCon";
    case PAD_TYPE_JOGCON:    return "JogCon";
    }
    return "unknown type";
}

void clear_gun(Gun *g)
{
    g->seen = 0; g->shots = 0; g->last_dist = -1; g->cal_step = 0; g->cal_failed = 0;
}

static void gun_found(Gun *g, int model, int where)
{
    int pal = gs->Mode == GS_MODE_PAL;
    memset(g, 0, sizeof *g);
    clear_gun(g);
    g->present = 1; g->model = model; g->where = where;
    if (model == 1) { g->x0 = 77;  g->xs = 640.0f / (461 - 77);  g->y0 = pal ? 32 : 25; g->ys = gs->Height / (pal ? 263.0f : 223.0f); }
    else            { g->x0 = 175; g->xs = 640.0f / (720 - 175); g->y0 = 20;            g->ys = gs->Height / (pal ? 256.0f : 220.0f); }
}

static void gun_input(Gun *g, u16 now, int x, int y, int aimed, int problem)
{
    static const short target[5][2] = { {320,250}, {CAL_X1,CAL_Y1}, {CAL_X2,CAL_Y1}, {CAL_X1,CAL_Y2}, {CAL_X2,CAL_Y2} };
    int i;

    g->fresh = now & ~g->now; g->now = now; g->seen |= now;
    g->aimed = aimed; g->problem = problem;
    if (aimed) {
        g->x = x; g->y = y;
        g->sx = (int)((x - g->x0) * g->xs);
        g->sy = (int)((y - g->y0) * g->ys) - oy;
    }
    if (!(g->fresh & (1 << G_TRIGGER))) return;

    if (!g->cal_step && (now & (1 << G_A))) { g->cal_step = 1; g->cal_failed = 0; return; }
    if (!aimed) { g->last_dist = -1; return; }
    if (g->cal_step == 1) { g->cal_x = x; g->cal_y = y; g->cal_step = 2; return; }
    if (g->cal_step == 2) {
        g->cal_step = 0;
        if (x - g->cal_x < 60 || y - g->cal_y < 40) { g->cal_failed = 1; return; }
        g->xs = (float)(CAL_X2 - CAL_X1) / (x - g->cal_x);
        g->ys = (float)(CAL_Y2 - CAL_Y1) / (y - g->cal_y);
        g->x0 = g->cal_x - CAL_X1 / g->xs;
        g->y0 = g->cal_y - (CAL_Y1 + oy) / g->ys;
        g->calibrated = 1; g->shots = 0;
        return;
    }
    memmove(&g->shot[1], &g->shot[0], sizeof g->shot - sizeof g->shot[0]);
    g->shot[0].x = g->sx; g->shot[0].y = g->sy; g->shot[0].n = ++g->shots;
    g->last_dist = 9999;
    for (i = 0; i < 5; i++) {
        float dx = g->sx - target[i][0], dy = g->sy - target[i][1];
        int d = (int)sqrtf(dx * dx + dy * dy);
        if (d < g->last_dist) g->last_dist = d;
    }
}

static void update_guns(void)
{
    static const u8 bit2[G_COUNT] = { 13, 3, 2, 1, 14, 15, 4, 6, 7, 5 };
    int i, k;

    for (i = 0; i < 2; i++) {
        const Pad *p = &pads[i];
        Gun *g = &guns[i];
        int here = p->connected && p->id == PAD_TYPE_NAMCOGUN;
        u16 now = 0;
        if (!here) { g->present = 0; g->fresh = 0; continue; }
        if (!g->present) gun_found(g, 1, i);
        if (p->now & PAD_CIRCLE) now |= 1 << G_TRIGGER;
        if (p->now & PAD_START)  now |= 1 << G_A;
        if (p->now & PAD_CROSS)  now |= 1 << G_B;
        gun_input(g, now, p->rawx, p->rawy, p->rawx > 1, p->rawx == 1 && p->rawy == 5);
    }
    for (i = 0; i < 2; i++) {
        const UsbGun *u = &usb.gun[i];
        Gun *g = &guns[2 + i];
        u16 raw, now = 0;
        int x, y;
        if (!u->present) { g->present = 0; g->fresh = 0; continue; }
        if (!g->present) { gun_found(g, 2, i); g->rate_from = u->reports; }
        if (++g->rate_frames >= (gs->Mode == GS_MODE_PAL ? 50 : 60)) {
            g->rate = u->reports - g->rate_from; g->rate_from = u->reports; g->rate_frames = 0;
        }
        if (!u->ready) continue;
        raw = ~(u->data[0] | u->data[1] << 8);
        for (k = 0; k < G_COUNT; k++) if (raw & (1 << bit2[k])) now |= 1 << k;
        x = u->data[2] | u->data[3] << 8;
        y = u->data[4] | u->data[5] << 8;
        gun_input(g, now, x, y, x > 9 && y > 9, 0);
    }
}

static SifRpcClientData_t rpc __attribute__((aligned(64)));
static int rpc_buf[64] __attribute__((aligned(64)));

int usb_call(int cmd, int arg, void *out, int size)
{
    if (!usb_ok) return -1;
    rpc_buf[0] = arg;
    if (sceSifCallRpc(&rpc, cmd, 0, rpc_buf, 16, rpc_buf, (size + 15) & ~15, NULL, NULL) < 0) return -1;
    if (out) memcpy(out, rpc_buf, size);
    return 0;
}

int load_driver(void *irx, unsigned int size)
{
    int ret = 1;
    return SifExecModuleBuffer(irx, size, 0, NULL, &ret) >= 0 && (ret & 3) != 1;
}

int bind_driver(SifRpcClientData_t *c, int id)
{
    int i;
    for (i = 0; i < 120 && !c->server; i++) {
        if (sceSifBindRpc(c, id, 0) < 0) return 0;
        if (!c->server) gsKit_vsync_wait();
    }
    return c->server != NULL;
}

static void usb_init(void)
{
#ifndef NO_USBD
    if (!load_driver(usbd_irx, size_usbd_irx)) return;
#endif
    usb_ok = load_driver(usbinput_irx, size_usbinput_irx) && bind_driver(&rpc, USBINPUT_RPC_ID);
}

static SifRpcClientData_t card_rpc __attribute__((aligned(64)));
static int card_buf[64] __attribute__((aligned(64)));

static void card_call(int cmd, int arg)
{
    if (!cards_ok) return;
    card_buf[0] = arg;
    if (sceSifCallRpc(&card_rpc, cmd, 0, card_buf, 16, card_buf, (sizeof cards + 15) & ~15, NULL, NULL) >= 0)
        memcpy(&cards, card_buf, sizeof cards);
}

void cards_update(int testing)
{
    static int last, wait;
    if (!testing && !last) return;
    if (testing == last && ++wait < 8) return;
    if (testing != last) memset(&cards, 0, sizeof cards);
    card_call(CARDINFO_STATUS, testing);
    if (testing != last) memset(&cards, 0, sizeof cards);
    last = testing; wait = 0;
}

void cards_retest(void) { card_call(CARDINFO_RETEST, 0); memset(&cards, 0, sizeof cards); }

void input_init(void)
{
    int i;
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    sbv_patch_enable_lmb();
    usb_init();
    cards_ok = load_driver(cardinfo_irx, size_cardinfo_irx) && bind_driver(&card_rpc, CARDINFO_RPC_ID);
    padInit(0);
    for (i = 0; i < 2; i++) { reset_pad(&pads[i]); padPortOpen(i, 0, pad_buf[i]); }
}

void input_update(void)
{
    update_pad(0);
    update_pad(1);
    usb_call(USBINPUT_STATUS, 0, &usb, sizeof usb);
    update_guns();
}

void input_stop(void)
{
    static const char off[6] = { 0 };
    int i;
    for (i = 0; i < 2; i++) if (pads[i].motors) padSetActDirect(i, 0, off);
    usb_call(USBINPUT_CAM_LED, 0, NULL, 16);
    usb_call(USBINPUT_CAM_RUN, 0, NULL, 16);
    for (i = 0; i < 15; i++) gsKit_vsync_wait();
    for (i = 0; i < 2; i++) padPortClose(i, 0);
    padEnd();
}
