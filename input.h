#ifndef INPUT_H
#define INPUT_H
#include <tamtypes.h>
#include <sifrpc.h>
#include <libpad.h>
#include "iop/usbinput.h"
#include "iop-card/cardinfo.h"

#define SECTORS 72

enum { B_RIGHT, B_LEFT, B_UP, B_DOWN, B_TRIANGLE, B_CIRCLE, B_CROSS, B_SQUARE,
       B_L1, B_R1, B_L2, B_R2, B_SELECT, B_START, B_L3, B_R3, B_COUNT };
extern const u16 btn_mask[B_COUNT];
extern const char *btn_name[B_COUNT];

typedef struct {
    int   x, y;
    float r;
    float reach[SECTORS];
    float maxr, rest;
    int   still, sx, sy;
    int   filled;
    float error;
} Stick;

enum { D_RIM_L, D_SKIN_L, D_SKIN_R, D_RIM_R, D_COUNT };
typedef struct {
    int hits[D_COUNT], held[D_COUNT], longest[D_COUNT], flash[D_COUNT];
    int since[D_COUNT];
    int bounces, last, gap, best, idle;
    int quick;
    int looks_like_drum;
} Drum;

typedef struct {
    int  connected, cfg, timer, tries;
    int  id, analog, pressure, motors;
    int  age, no_sticks;
    u16  now, fresh, seen, muted;
    int  last, count[B_COUNT];
    int  press[12], peak[12];
    Stick st[2];
    Drum drum;
    u16  rawx, rawy;
    char act[6]; int act_small, act_big;
} Pad;

enum { G_TRIGGER, G_A, G_B, G_C, G_SELECT, G_START, G_UP, G_DOWN, G_LEFT, G_RIGHT, G_COUNT };
extern const char *gun_btn[G_COUNT];

typedef struct { int x, y, n; } Shot;
typedef struct {
    int  present, model, where;
    int  x, y;
    int  aimed;
    int  problem;
    int  sx, sy;
    u16  now, fresh, seen;
    int  shots, last_dist;
    Shot shot[6];
    int  cal_step, cal_x, cal_y;
    int  cal_failed, calibrated;
    float x0, xs, y0, ys;
    int  rate, rate_frames; unsigned rate_from;
} Gun;

extern Pad pads[2];
extern Gun guns[4];
extern UsbStatus usb;
extern CardStatus cards;
extern int cards_ok;
extern int usb_ok;

#define CAL_X1 100
#define CAL_Y1 130
#define CAL_X2 540
#define CAL_Y2 370

void input_init(void);
void input_update(void);
void input_stop(void);
int  load_driver(void *irx, unsigned int size);
int  bind_driver(SifRpcClientData_t *c, int id);
void cards_update(int testing);
void cards_retest(void);
void clear_pad(Pad *p);
void clear_gun(Gun *g);
const char *pad_type(const Pad *p);
int  usb_call(int cmd, int arg, void *out, int size);
#endif
