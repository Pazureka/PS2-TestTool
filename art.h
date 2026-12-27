#ifndef ART_H
#define ART_H
typedef struct { short x, y, w, h; } Sprite;
typedef struct { short x, y, w, adv; } Glyph;

#define SPRITES(S) \
    S(BODY, 0, 0, 340, 190)          S(BODYLINE, 0, 190, 340, 190) \
    S(DPAD_BODY, 0, 512, 340, 190)   S(DPAD_BODYLINE, 0, 702, 340, 190) \
    S(STICK, 344, 0, 56, 56)         S(STICK_L, 402, 0, 56, 56) \
    S(DISC, 460, 0, 32, 32)          S(DISC_L, 344, 58, 32, 32) \
    S(PILL, 378, 58, 64, 18)         S(PILL_L, 444, 58, 64, 18) \
    S(SMALL, 344, 92, 34, 14)        S(SMALL_L, 380, 92, 34, 14) \
    S(ARM_UP, 416, 92, 26, 30)       S(ARM_UP_L, 444, 92, 26, 30) \
    S(ARM_LEFT, 472, 92, 30, 26)     S(ARM_LEFT_L, 344, 124, 30, 26) \
    S(ARM_DOWN, 376, 124, 26, 30)    S(ARM_DOWN_L, 404, 124, 26, 30) \
    S(ARM_RIGHT, 432, 124, 30, 26)   S(ARM_RIGHT_L, 464, 124, 30, 26) \
    S(S_CROSS, 496, 124, 16, 16)     S(S_CIRCLE, 344, 156, 16, 16) \
    S(S_SQUARE, 362, 156, 16, 16)    S(S_TRIANGLE, 380, 156, 16, 16) \
    S(S_UP, 398, 156, 16, 16)        S(S_LEFT, 416, 156, 16, 16) \
    S(S_DOWN, 434, 156, 16, 16)      S(S_RIGHT, 452, 156, 16, 16) \
    S(DOT, 470, 156, 8, 8) \
    S(PLOT, 514, 0, 200, 200)        S(PLOT_L, 822, 0, 200, 200) \
    S(PLOTS, 716, 0, 104, 104)       S(PLOTS_L, 514, 202, 104, 104) \
    S(UNIT_L, 620, 202, 154, 154)    S(UNITS_L, 776, 202, 80, 80) \
    S(TARGET, 858, 202, 56, 56)      S(SHOT, 916, 202, 20, 20) \
    S(WELL, 514, 358, 98, 98)        S(WELL_L, 614, 358, 98, 98) \
    S(SOCKET_L, 714, 358, 68, 68) \
    S(RIM_LEFT, 784, 358, 116, 232)  S(RIM_LEFT_L, 902, 358, 116, 232) \
    S(RIM_RIGHT, 514, 592, 116, 232) S(RIM_RIGHT_L, 632, 592, 116, 232) \
    S(SKIN_LEFT, 750, 592, 74, 148)  S(SKIN_LEFT_L, 826, 592, 74, 148) \
    S(SKIN_RIGHT, 902, 592, 74, 148) S(SKIN_RIGHT_L, 514, 826, 74, 148)
#define S(name, x, y, w, h) static const Sprite SP_##name __attribute__((unused)) = { x, y, w, h };
SPRITES(S)
#undef S

extern Glyph SMALLF[95], MAINF[95];
void art_draw(unsigned char *sheet);
#endif
