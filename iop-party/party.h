#ifndef PARTY_H
#define PARTY_H

#define PARTY_RPC_ID   0x50545059
#define PARTY_STATUS   1
#define PARTY_AUDIO    2

typedef struct {
    int present, wireless, ready;
    unsigned int reports;
    unsigned int buttons;
} BuzzSet;

typedef struct {
    int present, running;
    int vendor, product;
    int channels, rate, bits;
    int error;
    unsigned int packets, bytes, lost;
} MicInfo;

typedef struct { BuzzSet buzz[2]; MicInfo mic; } PartyStatus;

#define PARTY_AUDIO_MAX 4032
typedef struct { int size; int pad[3]; short data[PARTY_AUDIO_MAX / 2]; } PartyAudio;
#endif
