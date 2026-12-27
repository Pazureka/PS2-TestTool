#ifndef PARTY_EE_H
#define PARTY_EE_H
#include "iop-party/party.h"

enum { Z_RED, Z_YELLOW, Z_GREEN, Z_ORANGE, Z_BLUE, Z_COUNT };
#define WAVE 256

typedef struct {
    unsigned int now, fresh, seen;
    int count[4];
    int first, quiet;
} Buzz;

typedef struct {
    float level, peak, loudest, quietest;
    int   heard, clipped;
    float pitch;
    signed char lo[WAVE], hi[WAVE];
    float hist[1024];
    float acc; int nacc, cnt; short mn, mx; int nwave;
} Voice;

extern PartyStatus party;
extern int  party_ok;
extern Buzz buzzers[2];
extern Voice voice[2];

void party_init(void);
void party_update(int recording, int all_lights);
void party_monitor(int on);
void party_volume(int step);
int  sound_start(void);
extern int monitor_on, monitor_volume, monitor_failed;
void clear_buzz(int set);
void clear_voices(void);
int  note_name(float hz, char *out);
#endif
