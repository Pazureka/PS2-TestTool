#include <kernel.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libpad.h>
#include <audsrv.h>
#include "gfx.h"
#include "party.h"
#include "sound.h"

enum { R_SPEAKER, R_SOUND, R_VOLUME, R_COUNT };
enum { S_LEFT, S_RIGHT, S_BOTH, S_TURNS, S_OPPOSITE, S_COUNT };
static const char *speaker[S_COUNT] = { "Left only", "Right only", "Both", "Left and right in turns", "Both, one reversed" };
static const struct { const char *name; float hz; } snd[] = {
    { "Tone 1000 Hz", 1000 }, { "Tone 440 Hz", 440 }, { "Low tone 60 Hz", 60 }, { "High tone 10000 Hz", 10000 },
    { "Sweep 20 to 20000 Hz", -1 }, { "Noise", 0 } };
#define SOUNDS (int)(sizeof snd / sizeof *snd)
#define RATE 48000
#define BLOCK 512

static int row, who = S_BOTH, kind, volume = 50, playing, failed, turn_right, first;
static float phase, sweep, level[2];
static unsigned clock_n;

static void play(int on)
{
    struct audsrv_fmt_t f;
    if (on == playing || (on && failed)) return;
    if (!on) { audsrv_stop_audio(); playing = 0; return; }
    if (!sound_start()) { failed = 1; return; }
    f.freq = RATE; f.bits = 16; f.channels = 2;
    if (audsrv_set_format(&f) != 0) { failed = 1; return; }
    audsrv_set_volume(100);
    phase = 0; sweep = 0; clock_n = 0; playing = 1;
    first = 3;
}

void sound_leave(void) { play(0); }

static float next_sample(void)
{
    float hz = snd[kind].hz;
    if (hz == 0) {
        static float a, b, c;
        float w = (rand() & 0xffff) / 32768.0f - 1;
        a = 0.99765f * a + w * 0.0990460f; b = 0.96300f * b + w * 0.2965164f; c = 0.57000f * c + w * 1.0526913f;
        w = (a + b + c + w * 0.1848f) * 0.16f;
        return w > 1 ? 1 : w < -1 ? -1 : w;
    }
    if (hz < 0) { hz = 20 * powf(1000, sweep); sweep += 1.0f / (RATE * 12); if (sweep >= 1) sweep = 0; }
    phase += hz / RATE;
    if (phase >= 1) phase -= 1;
    return sinf(phase * 2 * (float)M_PI);
}

void sound_update(void)
{
    static short out[BLOCK * 2] __attribute__((aligned(64)));
    int i, n, right = who == S_TURNS && turn_right;
    float want[2];

    want[0] = playing && who != S_RIGHT && !(who == S_TURNS && right);
    want[1] = playing && who != S_LEFT && !(who == S_TURNS && !right);
    for (i = 0; i < 2; i++) level[i] += (want[i] - level[i]) * 0.3f;
    if (!playing) return;
    for (n = 0; n < 6 && (first > 0 || audsrv_queued() < 5 * BLOCK * 4); n++) {
        if (first > 0) first--;
        for (i = 0; i < BLOCK; i++, clock_n++) {
            float s = next_sample() * volume * 0.01f * 0.7f * 32767;
            int l = who != S_RIGHT, r = who != S_LEFT;
            if (who == S_TURNS) { turn_right = (clock_n / RATE) & 1; l = !turn_right; r = turn_right; }
            out[i * 2] = l ? (short)s : 0;
            out[i * 2 + 1] = r ? (short)(who == S_OPPOSITE ? -s : s) : 0;
        }
        audsrv_play_audio((const char *)out, sizeof out);
    }
}

void sound_input(unsigned fresh, unsigned repeat)
{
    int d = (fresh & PAD_RIGHT ? 1 : 0) - (fresh & PAD_LEFT ? 1 : 0);
    if (fresh & PAD_UP)   row = (row + R_COUNT - 1) % R_COUNT;
    if (fresh & PAD_DOWN) row = (row + 1) % R_COUNT;
    if (fresh & PAD_L1) { who = S_LEFT; play(1); }
    if (fresh & PAD_R1) { who = S_RIGHT; play(1); }
    if (fresh & PAD_CROSS) play(!playing);
    if (row == R_VOLUME) {
        if ((repeat & PAD_LEFT) && volume > 5) volume -= 5;
        if ((repeat & PAD_RIGHT) && volume < 100) volume += 5;
    }
    if (!d) return;
    if (row == R_SPEAKER) { who = (who + d + S_COUNT) % S_COUNT; clock_n = 0; }
    if (row == R_SOUND) { kind = (kind + d + SOUNDS) % SOUNDS; sweep = 0; }
}

static void draw_speaker(int cx, int i, const char *name)
{
    int on = level[i] > 0.05f, c = on ? C_ON : C_LINE, r;
    rect(cx - 45, 74, 90, 120, C_BODY);
    if (on) { rect(cx - 45, 74, 90, 3, C_ON); rect(cx - 45, 191, 90, 3, C_ON); rect(cx - 45, 74, 3, 120, C_ON); rect(cx + 42, 74, 3, 120, C_ON); }
    sprite_c(&SP_DISC, cx, 98, C_IDLE); sprite_c(&SP_DISC_L, cx, 98, c);
    sprite_c(&SP_STICK, cx, 148, C_IDLE); sprite_c(&SP_STICK_L, cx, 148, c);
    for (r = 0; r < 3 && on; r++) {
        int dir = i ? 1 : -1, x = cx + dir * (58 + r * 14), h = 30 + r * 22;
        rect(x - 2, 134 - h / 2, 4, h, C_ON);
    }
    text_c(MAINF, cx, 200, on ? C_TEXT : C_DIM, name);
}

void sound_draw(void)
{
    static const char *name[R_COUNT] = { "Speaker", "Sound", "Volume" };
    char t[96];
    int i;

    draw_speaker(190, 0, "Left");
    draw_speaker(450, 1, "Right");
    text_c(MAINF, 320, 110, failed ? C_BAD : playing ? C_ON : C_DIM, failed ? "No sound driver" : playing ? "Playing" : "Stopped");
    if (kind == 4 && playing) { sprintf(t, "%d Hz", (int)(20 * powf(1000, sweep))); text_c(SMALLF, 320, 136, C_TEXT, t); }
    for (i = 0; i < R_COUNT; i++) {
        int y = 240 + i * 26, c = i == row ? C_TEXT : C_DIM;
        if (i == row) { rect(40, y, 560, 23, C_BODY); rect(40, y, 3, 23, C_ON); }
        text(SMALLF, 60, y + 4, c, name[i]);
        if (i == R_SPEAKER) strcpy(t, speaker[who]);
        if (i == R_SOUND) strcpy(t, snd[kind].name);
        if (i == R_VOLUME) sprintf(t, "%d%%", volume);
        text(SMALLF, 220, y + 4, i == row ? C_ON : C_TEXT, t);
        if (i == row) text_r(SMALLF, 588, y + 4, C_DIM, "Left/Right: change");
    }
    rect(40, 336, 560, 58, C_PANEL);
    if (who == S_OPPOSITE && row == R_SPEAKER) {
        text(SMALLF, 54, 340, C_TEXT, "This should sound hollow, as if it came from nowhere, and weaker than Both.");
        text(SMALLF, 54, 357, C_TEXT, "If Both is the hollow one, the wires of one speaker are swapped.");
    } else {
        text(SMALLF, 54, 340, C_TEXT, "Each sound must come only from the speaker that lights up on the screen.");
        text(SMALLF, 54, 357, C_TEXT, "Wrong side: the cables are swapped. Both sides: the TV is mixing to mono.");
        text(SMALLF, 54, 374, C_DIM, "Start quietly. High and low tones can harm small speakers when loud.");
    }
}
