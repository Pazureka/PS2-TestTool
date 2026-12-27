#include <types.h>
#include <loadcore.h>
#include <sifcmd.h>
#include <sio2man.h>
#include <sysclib.h>
#include <thbase.h>
#include <secrman.h>
#include "cardinfo.h"

IRX_ID("cardinfo", 1, 0);

#define TERM 0x5a

static CardStatus st;
static volatile int active, retest;
static u8 tx[256], rx[256];

static u8 xor8(const u8 *p, int n) { u8 x = 0; while (n--) x ^= *p++; return x; }

#define BLOCK 0x90
static u8 dma_out[11 * BLOCK] __attribute__((aligned(16)));
static u8 dma_in[11 * BLOCK] __attribute__((aligned(16)));
static sio2_transfer_data_t ps2;
static int blocks, ps2_slot;

static void begin(int slot)
{
    memset(&ps2, 0, sizeof ps2);
    memset(dma_out, 0, sizeof dma_out);
    memset(dma_in, 0, sizeof dma_in);
    ps2.port_ctrl1[2] = ps2.port_ctrl1[3] = 0xff020405;
    ps2.port_ctrl2[2] = ps2.port_ctrl2[3] = 0x0005ffff & ~0x03000000;
    ps2.in_dma.addr = dma_out;  ps2.in_dma.size = BLOCK / 4;
    ps2.out_dma.addr = dma_in;  ps2.out_dma.size = BLOCK / 4;
    blocks = 0; ps2_slot = slot;
}
static u8 *add(int cmd, int len)
{
    u8 *p = dma_out + blocks * BLOCK;
    ps2.regdata[blocks++] = (ps2_slot + 2) | 0x70 | (len << 8) | (len << 18);
    p[0] = 0x81; p[1] = cmd;
    return p;
}
static int run(void)
{
    ps2.regdata[blocks] = 0;
    ps2.in_dma.count = ps2.out_dma.count = blocks;
    sio2_mc_transfer_init();
    sio2_transfer(&ps2);
    return (ps2.stat6c & 0xF000) == 0x1000;
}
static int card(int slot, int cmd, int arg, int len)
{
    begin(slot);
    add(cmd, len)[2] = arg;
    return run();
}

static int command(int slot, int cmd, int len, u32 ctrl1, u32 ctrl2)
{
    static sio2_transfer_data_t t;
    int i, port = slot + 2;
    memset(&t, 0, sizeof t);
    memset(rx, 0, sizeof rx);
    for (i = 0; i < 4; i++) { t.port_ctrl1[i] = ctrl1; t.port_ctrl2[i] = ctrl2; }
    t.regdata[0] = port | 0x40 | (len << 8) | (len << 18);
    t.in_size = t.out_size = len;
    t.in = tx; t.out = rx;
    tx[0] = 0x81; tx[1] = cmd;
    sio2_mc_transfer_init();
    sio2_transfer(&t);
    return (t.stat6c & 0xF000) == 0x1000;
}
static int crypt(int slot, int cmd, int len) { return command(slot, cmd, len, 0xff060505, 0x0003ffff); }

static int secr_command(int port, int slot, sio2_transfer_data_t *t)
{
    (void)port; (void)slot;
    sio2_mc_transfer_init();
    return sio2_transfer(t);
}
static int secr_cnum(int port, int slot) { return ((port & 1) << 3) + slot; }

static int mg_step(int slot, int group, int step)
{
    memset(tx, 0, 5); tx[2] = step;
    return crypt(slot, group, 5) && rx[3] == 0x2b && rx[4] != 0x66;
}
static int mg_write(int slot, int group, int step, const u8 *v)
{
    int i;
    memset(tx, 0, 14); tx[2] = step;
    for (i = 0; i < 8; i++) tx[3 + i] = v[7 - i];
    tx[11] = xor8(v, 8);
    return crypt(slot, group, 14) && rx[12] == 0x2b && rx[13] != 0x66;
}
static int mg_read(int slot, int group, int step, u8 *v)
{
    int i;
    memset(tx, 0, 14); tx[2] = step;
    if (!crypt(slot, group, 14) || rx[3] != 0x2b || rx[13] == 0x66 || xor8(rx + 4, 8) != rx[12]) return 0;
    for (i = 0; i < 8; i++) v[7 - i] = rx[4 + i];
    return 1;
}
static int mg_run(int slot, int group, int step, u8 *v)
{
    return mg_step(slot, group, step) && mg_write(slot, group, step + 1, v) &&
           mg_step(slot, group, step + 2) && mg_read(slot, group, step + 3, v);
}

static int test_magicgate(int slot)
{
    static const u8 value[8] = { 0x50, 0x61, 0x64, 0x54, 0x65, 0x73, 0x74, 0x31 };
    u8 v[8];
    int i, ok = 0;

    for (i = 0; i < 3 && !ok; i++) {
        card(slot, 0xf3, 0, 5);
        ok = SecrAuthCard(slot + 2, 0, secr_cnum(slot, 0)) != 0;
        if (!ok) DelayThread(20000);
    }
    if (!ok) return MG_NO;

    memcpy(v, value, 8);
    if (!mg_run(slot, 0xf2, 0x50, v)) return MG_AUTH_ONLY;
    if (!memcmp(v, value, 8)) return MG_AUTH_ONLY;
    if (!mg_run(slot, 0xf1, 0x40, v)) return MG_AUTH_ONLY;
    return memcmp(v, value, 8) ? MG_UNCLEAR : MG_YES;
}

static int keeps_mark[2] = { 1, 1 };
static int has_mark(int slot)
{
    int i;
    for (i = 0; i < 5; i++)
        if (card(slot, 0x28, 0, 5) && dma_in[4] != 0x66 && (dma_in[3] == TERM || dma_in[4] == TERM)) return 1;
    return 0;
}
static int same_card(int slot)
{
    int i;
    if (keeps_mark[slot]) return has_mark(slot);
    for (i = 0; i < 5; i++) if (card(slot, 0x28, 0, 5) || card(slot, 0x11, 0, 4)) return 1;
    return 0;
}

static int read_page(int slot, u32 page, const CardInfo *c, u8 *head)
{
    int i, n = c->page_size / 128, spare = (c->page_size + 31) / 32, ok, tries;
    for (tries = 0; tries < 5; tries++) {
        u8 *p;
        begin(slot);
        p = add(0x23, 9);
        p[2] = page; p[3] = page >> 8; p[4] = page >> 16; p[5] = page >> 24;
        p[6] = xor8(p + 2, 4);
        for (i = 0; i < n; i++) add(0x43, 134)[2] = 128;
        if (c->flags & 1) add(0x43, spare + 6)[2] = spare;
        add(0x81, 4);
        ok = run() && dma_in[8] == TERM && dma_in[(blocks - 1) * BLOCK + 3] == TERM;
        for (i = 0; i < n && ok; i++) {
            const u8 *d = dma_in + (i + 1) * BLOCK + 4;
            ok = xor8(d, 128) == d[128];
        }
        if (ok) { if (head) memcpy(head, dma_in + BLOCK + 4, 128); return 1; }
    }
    return 0;
}

static int ps1_frame(int slot, int frame, u32 ctrl1, u32 ctrl2)
{
    memset(tx, 0, sizeof tx); tx[4] = frame >> 8; tx[5] = frame;
    command(slot, 0x52, 140, ctrl1, ctrl2);
    return rx[2] == 0x5a && rx[3] == 0x5d;
}
static int is_ps1(int slot)
{
    static const u32 pause[3] = { 0xffc00505, 0xffc00505, 0xffc0ffff };
    static const u32 limit[3] = { 0x000201f4, 0x00021000, 0x00ff4000 };
    int i;
    for (i = 0; i < 6; i++) {
        memset(tx, 0, 3);
        command(slot, 0x52, 3, pause[i % 3], limit[i % 3]);
        if (rx[2] == 0x5a) return 1;
        DelayThread(20000);
        if (ps1_frame(slot, 0, pause[i % 3], limit[i % 3])) return 1;
        DelayThread(20000);
    }
    return 0;
}
static int still_ps1(int slot)
{
    int i;
    for (i = 0; i < 4; i++) {
        memset(tx, 0, 3);
        command(slot, 0x52, 3, i & 1 ? 0xffc0ffff : 0xffc00505, i & 1 ? 0x00ff4000 : 0x00021000);
        if (rx[2] == 0x5a) return 1;
        DelayThread(20000);
    }
    return 0;
}

static void test_ps1(int slot, CardInfo *c)
{
    int i;
    c->state = CARD_PS1; c->page_size = 128; c->pages = 1024;
    for (i = 0; i < 6 && !c->readable; i++) {
        DelayThread(20000);
        if (ps1_frame(slot, 0, i & 1 ? 0xffc0ffff : 0xffc00505, i & 1 ? 0x00ff4000 : 0x00021000) && rx[139] == 0x47 && xor8(rx + 8, 130) == rx[138]) {
            c->readable = 1;
            c->formatted = rx[10] == 'M' && rx[11] == 'C';
            c->fs_pages = 1024;
        }
    }
    for (i = 0; i < 6 && c->readable; i++) {
        DelayThread(20000);
        if (ps1_frame(slot, 1023, i & 1 ? 0xffc0ffff : 0xffc00505, i & 1 ? 0x00ff4000 : 0x00021000) && rx[139] == 0x47 && xor8(rx + 8, 130) == rx[138]) return;
    }
    c->readable = 0;
}

static int is_ps2(int slot)
{
    int i;
    for (i = 0; i < 5; i++) if (card(slot, 0xf3, 0, 5)) return 1;
    return 0;
}

static void test_card(int slot, CardInfo *c)
{
    static u8 head[128];
    int i, ok;

    memset(c, 0, sizeof *c);
    c->state = CARD_NONE;
    card(slot, 0x11, 0, 4);
    if (!is_ps2(slot)) {
        DelayThread(100000);
        if (is_ps1(slot)) test_ps1(slot, c);
        return;
    }
    c->state = CARD_BAD;
    c->magicgate = test_magicgate(slot);

    for (i = 0, ok = 0; i < 5 && !ok; i++) ok = card(slot, 0x28, 0, 5) && dma_in[4] != 0x66;
    for (i = 0, ok = 0; i < 5 && !ok; i++) ok = card(slot, 0x27, TERM, 5) && dma_in[4] == TERM;
    if (!ok) return;
    for (i = 0, ok = 0; i < 5 && !ok; i++)
        ok = card(slot, 0x26, 0, 13) && dma_in[12] == TERM && xor8(dma_in + 3, 8) == dma_in[11];
    if (!ok) return;
    c->flags       = dma_in[2];
    c->page_size   = dma_in[3] | dma_in[4] << 8;
    c->block_pages = dma_in[5] | dma_in[6] << 8;
    c->pages       = dma_in[7] | dma_in[8] << 8 | dma_in[9] << 16 | dma_in[10] << 24;
    if (!c->pages || c->page_size < 128 || c->page_size > 1024) return;
    c->state = CARD_PS2;

    c->readable = read_page(slot, 0, c, head);
    if (c->readable && !memcmp(head, "Sony PS2 Memory Card Format ", 28)) {
        int per_cluster = head[0x2a] | head[0x2b] << 8;
        c->formatted = 1;
        c->fs_pages = (head[0x30] | head[0x31] << 8 | head[0x32] << 16 | head[0x33] << 24) * per_cluster;
    }
    c->readable = c->readable && read_page(slot, c->pages - 1, c, NULL);
}

static void card_thread(void *arg)
{
    static CardInfo c;
    int slot, was_on = 0;
    (void)arg;
    SecrSetMcCommandHandler(secr_command);
    SecrSetMcDevIDHandler(secr_cnum);
    for (;;) {
        DelayThread(300000);
        if (retest) { retest = 0; was_on = 0; }
        if (!active) { was_on = 0; continue; }
        if (!was_on) { st.slot[0].state = st.slot[1].state = CARD_CHECKING; was_on = 1; }
        for (slot = 0; slot < 2; slot++) {
            CardInfo *now = &st.slot[slot];
            if (now->state == CARD_PS2 && same_card(slot)) continue;
            if (now->state == CARD_PS1 && still_ps1(slot)) continue;
            if (now->state == CARD_PS2 || now->state == CARD_PS1) now->state = CARD_CHECKING;
            test_card(slot, &c);
            keeps_mark[slot] = 1;
            if (c.state == CARD_PS2 && !has_mark(slot)) {
                test_card(slot, &c);
                keeps_mark[slot] = has_mark(slot);
            }
            *now = c;
        }
    }
}

static SifRpcDataQueue_t queue __attribute__((aligned(16)));
static SifRpcServerData_t server __attribute__((aligned(16)));
static u8 rpc_in[64] __attribute__((aligned(16)));
static u8 rpc_out[192] __attribute__((aligned(16)));

static void *rpc(int cmd, void *data, int size)
{
    (void)size;
    if (cmd == CARDINFO_STATUS) active = ((int *)data)[0];
    if (cmd == CARDINFO_RETEST) retest = 1;
    memcpy(rpc_out, &st, sizeof st);
    return rpc_out;
}

static void rpc_thread(void *arg)
{
    (void)arg;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, CARDINFO_RPC_ID, rpc, rpc_in, NULL, NULL, &queue);
    sceSifRpcLoop(&queue);
}

static int thread(void (*fn)(void *), int prio)
{
    iop_thread_t t;
    t.attr = TH_C; t.option = 0; t.thread = fn; t.stacksize = 0x1000; t.priority = prio;
    return StartThread(CreateThread(&t), NULL);
}

int _start(int argc, char *argv[])
{
    (void)argc; (void)argv;
    if (thread(card_thread, 60) < 0 || thread(rpc_thread, 41) < 0) return MODULE_NO_RESIDENT_END;
    return MODULE_RESIDENT_END;
}
