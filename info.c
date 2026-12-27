#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libcdvd.h>
#include <osd_config.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include "gfx.h"
#include "input.h"
#include "party.h"
#include "info.h"

extern unsigned char sysinfo_irx[];
extern unsigned int size_sysinfo_irx;

SysInfo sys;
int sys_ok, slim_console;
const char *info_title[INFO_PAGES] = { "Console", "Versions", "Chips", "Picture and settings" };

static SifRpcClientData_t rpc __attribute__((aligned(64)));
static int buf[64] __attribute__((aligned(64)));
static char romver[20], osdver[20], model[40], region[60], ps1ver[40], dvdver[40], browser[60];
static char mecha[40], mecha_date[40], dsp[16], console_id[40], ilink_id[40], clock_text[60], disc_text[60];
static const char *none = "Not reported by this console";
static float hz;

static int sys_start(void)
{
    static int tried;
    if (!tried) { tried = 1; sys_ok = load_driver(sysinfo_irx, size_sysinfo_irx) && bind_driver(&rpc, SYSINFO_RPC_ID); }
    return sys_ok;
}

static int sys_call(int cmd, int arg)
{
    if (!sys_ok) return 0;
    buf[0] = arg;
    if (sceSifCallRpc(&rpc, cmd, 0, buf, 16, buf, (sizeof sys + 15) & ~15, NULL, NULL) < 0) return 0;
    memcpy(&sys, buf, sizeof sys);
    return 1;
}

static int rom_text(const char *path, char *out, int size)
{
    char t[64];
    int fd = open(path, O_RDONLY), n, i, k = 0;
    out[0] = 0;
    if (fd < 0) return 0;
    n = read(fd, t, sizeof t);
    close(fd);
    for (i = 0; i < n && k < size - 1; i++) {
        if (t[i] < 32 || t[i] > 126) break;
        out[k++] = t[i];
    }
    out[k] = 0;
    return k > 0;
}

static int ask(int cmd, int sub, int with_sub, u8 *out)
{
    static u8 in[16] __attribute__((aligned(64))), ans[64] __attribute__((aligned(64)));
    memset(ans, 0, sizeof ans);
    ans[0] = 0xff;
    in[0] = sub;
    if (sceCdApplySCmd(cmd, in, with_sub ? 1 : 0, ans) == 0 || ans[0] == 0xff) return 0;
    memcpy(out, ans, 16);
    return !(ans[0] & 0x80);
}

static void hex_id(char *out, int (*get)(u8 *, u32 *))
{
    u8 id[16] = { 0 };
    u32 st = 0;
    int i;
    strcpy(out, none);
    if (!get(id, &st) || (st & 0x80)) return;
    for (i = 0; i < 8 && !id[i]; i++) ;
    if (i == 8) return;
    for (i = 0; i < 8; i++) sprintf(out + i * 3, "%02X ", id[i]);
}

static const char *region_name(int c)
{
    switch (c) {
    case 'J': return "Japan"; case 'A': return "North America"; case 'E': return "Europe / Australia";
    case 'H': return "Asia"; case 'C': return "China"; case 'K': return "Korea"; case 'R': return "Russia";
    case 'X': return "PSX (DESR)"; case 'T': return "Test console";
    }
    return "Unknown";
}

static int rom_number(void)
{
    return strlen(romver) >= 5 ? (romver[0] - '0') * 1000 + (romver[1] - '0') * 100 + (romver[2] - '0') * 10 + romver[3] - '0' : 0;
}

void info_init(void)
{
    rom_text("rom0:ROMVER", romver, sizeof romver);
    slim_console = rom_number() >= 200;
}

void info_collect(void)
{
    static const char *title = "Reading console info";
    static int done;
    u8 a[16], b[16], area[16] = { 0 };
    char path[24];
    int ver = rom_number(), have_area = 0, mver = 0;

    if (done) return;
    done = 1;
    progress(title, "1 of 7: I/O processor");
    sys_start();
    sys_call(SYSINFO_READ, 0);
    progress(title, "2 of 7: DVD player ROM");
    SifLoadModule("rom0:ADDDRV", 0, NULL);
    progress(title, "3 of 7: disc drive");
    sceCdInit(SCECdINoD);
    progress(title, "4 of 7: drive controller");

    strcpy(mecha, none); strcpy(mecha_date, none); strcpy(dsp, "-");
    if (ask(3, 0, 1, a)) {
        mver = a[1] * 100 + a[2];
        sprintf(mecha, "%d.%02d%s", a[1], a[1] >= 5 ? a[2] & ~1 : a[2], a[1] >= 5 && (a[2] & 1) ? " (developer)" : "");
        if (a[1] >= 5 && ask(3, 0xfd, 1, b))
            sprintf(mecha_date, "20%02X-%02X-%02X %02X:%02X", b[1], b[2], b[3], b[4], b[5]);
        if (ask(3, 1, 1, b)) sprintf(dsp, "%d", b[1]);
    }
    if (mver >= 600) have_area = ask(0x36, 0, 0, area);

    progress(title, "5 of 7: model");
    strcpy(model, none);
    if (ver == 100) strcpy(model, "SCPH-10000");
    else if (ver == 101) strcpy(model, "SCPH-10000 or SCPH-15000");
    else if (ask(0x17, 0, 1, a) && ask(0x17, 8, 1, b)) {
        int i, k = 0;
        char t[17];
        memcpy(t, a + 1, 8); memcpy(t + 8, b + 1, 8);
        for (i = 0; i < 16 && t[i] > 32 && t[i] < 127; i++) model[k++] = t[i];
        if (k) model[k] = 0; else strcpy(model, none);
    }
    if (romver[0]) sprintf(region, "%s (%c)", region_name(romver[4]), romver[4]); else strcpy(region, none);

    progress(title, "6 of 7: versions");
    if (rom_text("rom0:OSDVER", osdver, sizeof osdver) && strlen(osdver) >= 5) {
        if (osdver[4] == '?' && have_area) memcpy(osdver + 4, area + 1 + 3, 4), osdver[8] = 0;
        sprintf(browser, "%c%c.%c%c", osdver[0], osdver[1], osdver[2], osdver[3]);
        if (browser[0] == '0') memmove(browser, browser + 1, 5);
        if (osdver[4] >= 'A' && osdver[4] <= 'Z') { strcat(browser, "  "); strcat(browser, region_name(osdver[4])); }
    } else if (ver) sprintf(browser, "%d.%02d (same as the ROM)", ver / 100, ver % 100);
    else strcpy(browser, none);

    ps1ver[0] = dvdver[0] = 0;
    if (have_area && romver[0]) { sprintf(path, "rom0:PS1VER%c", romver[4]); rom_text(path, ps1ver, sizeof ps1ver); }
    if (!ps1ver[0] && !rom_text("rom0:PS1VER", ps1ver, sizeof ps1ver) && ver)
        strcpy(ps1ver, romver[4] == 'J' ? "1.01" : "1.10");
    if (have_area && area[1 + 8]) { sprintf(path, "rom1:DVDVER%c", area[1 + 8]); rom_text(path, dvdver, sizeof dvdver); }
    if (!dvdver[0] && !rom_text("rom1:DVDVER", dvdver, sizeof dvdver)) strcpy(dvdver, "None built in");
    if (!ps1ver[0]) strcpy(ps1ver, none);

    progress(title, "7 of 7: console IDs");
    hex_id(console_id, sceCdReadConsoleID);
    hex_id(ilink_id, sceCdRI);
}

static int bcd(int v) { return (v >> 4) * 10 + (v & 15); }

void info_update(void)
{
    static u32 last;
    static int frames = -1, wait;
    sceCdCLOCK c;
    int t;

    if (frames < 0) { frames = 0; last = cpu_ticks(); }
    else if (++frames == 60) { u32 now = cpu_ticks(); hz = 60 * 294912000.0f / (now - last); last = now; frames = 0; }
    if (wait-- > 0) return;
    wait = 50;

    if (sceCdReadClock(&c) && !(c.stat & 0x80)) {
        configConvertToLocalTime(&c);
        if (bcd(c.month & 0x7f) < 1 || bcd(c.month & 0x7f) > 12 || c.day == 0) strcpy(clock_text, "Not set (is the clock battery empty?)");
        else sprintf(clock_text, "20%02X-%02X-%02X  %02X:%02X:%02X", c.year, c.month & 0x7f, c.day, c.hour, c.minute, c.second);
    } else strcpy(clock_text, "Could not be read");

    t = sceCdGetDiskType();
    if (sceCdStatus() & 1) strcpy(disc_text, "Tray open");
    else switch (t) {
    case SCECdNODISC: strcpy(disc_text, "No disc"); break;
    case 1: case 2: case 3: case 4: case 5: strcpy(disc_text, "Reading the disc..."); break;
    case SCECdPSCD: case SCECdPSCD + 1: strcpy(disc_text, "PlayStation game CD"); break;
    case 0x12: case 0x13: strcpy(disc_text, "PlayStation 2 game CD"); break;
    case 0x14: strcpy(disc_text, "PlayStation 2 game DVD"); break;
    case SCECdCDDA: strcpy(disc_text, "Audio CD"); break;
    case 0xfe: strcpy(disc_text, "DVD video"); break;
    default: strcpy(disc_text, "Not recognised"); break;
    }
}

static int y;
static void put(const char *label, const char *value)
{
    text(SMALLF, 60, y, C_DIM, label);
    text(SMALLF, 250, y, value == none ? C_DIM : C_TEXT, value);
    y += 24;
}

static const char *chip(char *t, int v) { sprintf(t, "revision %d.%02d  (type %02X)", (v >> 4) & 15, v & 15, (v >> 8) & 255); return t; }

void info_draw(int page)
{
    static const char *lang[] = { "Japanese", "English", "French", "Spanish", "German", "Italian", "Dutch", "Portuguese" };
    char t[80];
    int v;

    y = 92;
    switch (page) {
    case 0:
        put("Model", model);
        put("Region", region);
        put("Type", slim_console ? "Slim" : "Fat");
        put("ROM version", romver[0] ? romver : none);
        if (strlen(romver) >= 14) { sprintf(t, "%.4s-%.2s-%.2s", romver + 6, romver + 10, romver + 12); put("ROM date", t); }
        put("Clock", clock_text);
        put("Disc", disc_text);
        put("Console ID", console_id);
        put("i.LINK ID", ilink_id);
        text(SMALLF, 60, 366, C_DIM, "The two IDs are unique to your console. Hide them if you share a photo.");
        break;
    case 1:
        put("Browser", browser);
        put("CD player", "Built into the browser, number can't be read");
        put("PlayStation driver", ps1ver);
        put("DVD player", dvdver);
        put("Drive controller", mecha);
        put("Controller date", mecha_date);
        put("Drive signal chip", dsp);
        text(SMALLF, 60, 334, C_DIM, "The CD player's number is only shown by the PS2 itself: in its own");
        text(SMALLF, 60, 350, C_DIM, "main menu, press TRIANGLE for Version Information.");
        break;
    case 2:
        asm volatile("mfc0 %0, $15" : "=r"(v));
        put("Main processor (EE)", chip(t, v));
        asm volatile("cfc1 %0, $0" : "=r"(v));
        put("Math unit (FPU)", chip(t, v));
        v = (*GS_CSR >> 16) & 0xffff;
        put("Graphics chip (GS)", chip(t, v));
        if (sys_ok) put("I/O processor (IOP)", chip(t, sys.iop_id)); else put("I/O processor (IOP)", none);
        sprintf(t, "%d MB", GetMemorySize() >> 20); put("Main memory", t);
        sprintf(t, "%d MB", (sys.iop_mem + 0xfffff) >> 20);
        put("I/O memory", sys_ok ? t : none);
        v = sys.dev9 & 0xf0;
        put("Expansion type", !sys_ok ? none : v == 0x20 ? "PC Card slot" : v == 0x30 ? "Expansion bay or built-in network" : none);
        sprintf(t, "%d", (int)MachineType()); put("Machine type", t);
        break;
    case 3:
        sprintf(t, "%s, %s", gs->Mode == GS_MODE_PAL ? "PAL" : "NTSC", gs->Mode == GS_MODE_PAL ? "576i" : "480i");
        put("Signal now", t);
        sprintf(t, "%d x %d, interlaced", gs->Width, gs->Height); put("Picture size", t);
        if (hz > 0) sprintf(t, "%.2f Hz (measured)", hz); else strcpy(t, "Measuring...");
        put("Refresh rate", t);
        {
            ConfigParam c;
            GetOsdConfigParam(&c);
            put("Component Video Out", c.videoOutput ? "Y Cb/Pb Cr/Pr" : "RGB");
            put("Screen size", c.screenType == 2 ? "16:9" : c.screenType == 1 ? "Full" : "4:3");
            put("Digital Out setting", c.spdifMode ? "Off" : "On");
        }
        v = configGetLanguage();
        put("Language", v >= 0 && v < 8 ? lang[v] : "Other");
        v = configGetTimezone();
        sprintf(t, "GMT%c%d:%02d", v < 0 ? '-' : '+', (v < 0 ? -v : v) / 60, (v < 0 ? -v : v) % 60); put("Time zone", t);
        text(SMALLF, 60, 334, C_DIM, "The console can't tell which video cable is plugged in. The lines above");
        text(SMALLF, 60, 350, C_DIM, "are the choices made in its System Configuration.");
        break;
    }
}
