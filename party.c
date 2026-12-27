#include <kernel.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <audsrv.h>
#include "input.h"
#include "party.h"

extern unsigned char party_irx[];
extern unsigned int size_party_irx;
extern unsigned char libsd_irx[], audsrv_irx[];
extern unsigned int size_libsd_irx, size_audsrv_irx;

PartyStatus party;
int party_ok;
Buzz buzzers[2];
Voice voice[2];
static SifRpcClientData_t rpc __attribute__((aligned(64)));
static int buf[64] __attribute__((aligned(64)));
static PartyAudio audio __attribute__((aligned(64)));

void clear_buzz(int set) { memset(&buzzers[set], 0, sizeof buzzers[set]); buzzers[set].first = -1; }

void clear_voices(void)
{
    int i;
    memset(voice, 0, sizeof voice);
    for (i = 0; i < 2; i++) { voice[i].level = voice[i].peak = voice[i].loudest = -96; voice[i].quietest = 1; }
}

void party_init(void)
{
    party_ok = load_driver(party_irx, size_party_irx) && bind_driver(&rpc, PARTY_RPC_ID);
    clear_buzz(0); clear_buzz(1); clear_voices();
}

static void find_pitch(Voice *v, int rate)
{
    enum { N = 512 };
    static float score[400];
    const float *x = v->hist + 1024 - N;
    float r = rate / 4.0f, e0 = 0, best = 0;
    int lo = (int)(r / 1000), hi = (int)(r / 70), k, i;

    v->pitch = 0;
    if (v->level < -50 || lo < 2) return;
    if (hi > 398) hi = 398;
    for (i = 0; i < N; i++) e0 += x[i] * x[i];
    if (e0 <= 0) return;
    for (k = lo - 1; k <= hi + 1; k++) {
        const float *y = x - k;
        float s = 0, e = 0;
        for (i = 0; i < N; i++) { s += x[i] * y[i]; e += y[i] * y[i]; }
        score[k] = e > 0 ? s / sqrtf(e0 * e) : 0;
        if (k >= lo && k <= hi && score[k] > best) best = score[k];
    }
    if (best < 0.7f) return;
    for (k = lo; k <= hi; k++)
        if (score[k] > best * 0.92f && score[k] >= score[k - 1] && score[k] >= score[k + 1]) {
            float a = score[k - 1], b = score[k], c = score[k + 1], d = a - 2 * b + c;
            v->pitch = r / (k + (d != 0 ? 0.5f * (a - c) / d : 0));
            return;
        }
}

static void listen(Voice *v, const short *p, int step, int n, int rate)
{
    float sum = 0, mean = 0, db;
    int i, top = 0, per = rate / 6000;

    if (n <= 0) return;
    if (per < 1) per = 1;
    for (i = 0; i < n; i++) mean += p[i * step];
    mean /= n;
    for (i = 0; i < n; i++) {
        int s = p[i * step], a = s < 0 ? -s : s;
        float f = s - mean;
        sum += f * f;
        if (a > top) top = a;
        if (a >= 32700) v->clipped++;
        if (!v->cnt++) v->mn = v->mx = s;
        if (s < v->mn) v->mn = s;
        if (s > v->mx) v->mx = s;
        if (v->cnt >= per) {
            memmove(v->lo, v->lo + 1, WAVE - 1); memmove(v->hi, v->hi + 1, WAVE - 1);
            v->lo[WAVE - 1] = v->mn >> 8; v->hi[WAVE - 1] = v->mx >> 8;
            v->cnt = 0;
        }
    }
    {
        static float part[PARTY_AUDIO_MAX];
        int m = 0;
        for (i = 0; i < n; i++) {
            v->acc += p[i * step] - mean;
            if (++v->nacc == 4) { part[m++] = v->acc; v->acc = 0; v->nacc = 0; }
        }
        if (m > 1024) m = 1024;
        memmove(v->hist, v->hist + m, (1024 - m) * sizeof(float));
        memcpy(v->hist + 1024 - m, part, m * sizeof(float));
    }
    db = sum > 0 ? 10 * log10f(sum / n / (32768.0f * 32768.0f)) : -96;
    if (db < -96) db = -96;
    v->level = db > v->level ? db : v->level + (db - v->level) * 0.25f;
    v->peak = db > v->peak ? db : v->peak - 0.3f;
    if (db > v->loudest) v->loudest = db;
    if (++v->nwave > 60 && (v->quietest > 0 || v->level < v->quietest)) v->quietest = v->level;
    if (db > -40) v->heard++;
    find_pitch(v, rate);
}

int note_name(float hz, char *out)
{
    static const char *name[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    float m = 69 + 12 * log2f(hz / 440);
    int n = (int)floorf(m + 0.5f);
    sprintf(out, "%s%d", name[((n % 12) + 12) % 12], n / 12 - 1);
    return (int)((m - n) * 100);
}

int monitor_on, monitor_volume = 60, monitor_failed;
static int sound_ready, sound_rate, sounding;

static int set_format(int rate)
{
    struct audsrv_fmt_t f;
    f.freq = rate; f.bits = 16; f.channels = 2;
    return audsrv_set_format(&f);
}

int sound_start(void)
{
    if (!sound_ready && !monitor_failed) {
        if (load_driver(libsd_irx, size_libsd_irx) && load_driver(audsrv_irx, size_audsrv_irx) && audsrv_init() == 0)
            sound_ready = 1;
        else monitor_failed = 1;
    }
    return sound_ready;
}

void party_monitor(int on)
{
    if (on) sound_start();
    monitor_on = on && sound_ready;
    if (monitor_on) { audsrv_set_volume(monitor_volume); sound_rate = 0; }
    else if (sounding) { audsrv_stop_audio(); sounding = 0; }
}

void party_volume(int step)
{
    monitor_volume += step;
    if (monitor_volume < 10) monitor_volume = 10;
    if (monitor_volume > 100) monitor_volume = 100;
    if (sound_ready) audsrv_set_volume(monitor_volume);
}

static void monitor(const short *in, int channels, int frames, int rate)
{
    static short mix[PARTY_AUDIO_MAX] __attribute__((aligned(64)));
    int i, queued, block = 512 * rate / 48000 * 4;

    if (frames <= 0) return;
    if (sound_rate != rate) {
        if (set_format(rate) != 0) { monitor_failed = 1; party_monitor(0); return; }
        sound_rate = rate;
    }
    queued = audsrv_queued();
    if (queued > 7 * block) { set_format(rate); queued = audsrv_queued(); }
    if (queued > 3 * block && sounding) return;
    for (i = 0; i < frames; i++) {
        int s = channels == 2 ? in[i * 2] + in[i * 2 + 1] : in[i];
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        mix[i * 2] = mix[i * 2 + 1] = s;
    }
    audsrv_play_audio((const char *)mix, frames * 4);
    sounding = 1;
}

static void update_buzz(int i)
{
    static const unsigned int red = 1 | 1 << 5 | 1 << 10 | 1 << 15;
    Buzz *b = &buzzers[i];
    unsigned int now = party.buzz[i].present ? party.buzz[i].buttons : 0;
    int k;
    if (!party.buzz[i].present) { if (b->seen) clear_buzz(i); b->now = b->fresh = 0; return; }
    b->fresh = now & ~b->now; b->now = now; b->seen |= now;
    if (now & red) b->quiet = 0; else if (++b->quiet == 100) b->first = -1;
    for (k = 0; k < 4; k++)
        if (b->fresh & (1 << (5 * k))) { b->count[k]++; if (b->first < 0) b->first = k; }
}

void party_update(int recording, int all_lights)
{
    static int was;
    int i, k, lights = all_lights ? 0xff : 0;

    if (!party_ok) return;
    for (i = 0; i < 2; i++)
        for (k = 0; k < 4; k++) if (buzzers[i].now & (1 << (5 * k))) lights |= 1 << (4 * i + k);
    buf[0] = recording; buf[1] = lights;
    if (sceSifCallRpc(&rpc, PARTY_STATUS, 0, buf, 16, buf, (sizeof party + 15) & ~15, NULL, NULL) >= 0)
        memcpy(&party, buf, sizeof party);
    update_buzz(0);
    update_buzz(1);

    if (recording && !was) clear_voices();
    was = recording;
    if (monitor_on && (!recording || !party.mic.present)) party_monitor(0);
    if (!recording || !party.mic.running) return;
    if (sceSifCallRpc(&rpc, PARTY_AUDIO, 0, buf, 16, &audio, sizeof audio, NULL, NULL) < 0) return;
    k = party.mic.channels;
    if (monitor_on) monitor(audio.data, k, audio.size / 2 / k, party.mic.rate);
    for (i = 0; i < k; i++) listen(&voice[i], audio.data + i, k, audio.size / 2 / k, party.mic.rate);
}
