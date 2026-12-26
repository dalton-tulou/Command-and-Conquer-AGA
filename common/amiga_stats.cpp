/*
** Time measurement for the Amiga build (and the Mac preview build). See amiga_stats.h.
*/
#if defined(__amigaos__) || defined(AMIGA_PROTO)

#include "amiga_stats.h"
#include "debugstring.h"

#include <stdlib.h>

#ifdef __amigaos__
#include "amiga_screen.h"
#define REPORT(...) DBG_INFO(__VA_ARGS__)
#else
#include <chrono>
#include <stdio.h>
#define REPORT(fmt, ...) fprintf(stderr, fmt "\n", ##__VA_ARGS__)

extern "C" unsigned long Amiga_Timer_Us(void)
{
    using namespace std::chrono;
    return (unsigned long)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
#endif

#define REPORT_US 5000000UL

#ifdef __amigaos__
#define AVG_UNIT "ms"
#else
#define AVG_UNIT "us"
#endif

static const char* const slot_names[AMIGA_T_COUNT] = {"input", "render", "logic", "sync", "show", "c2p", "sleep", "cback", "cycle", "linput", "lrendr", "skip",
                                                    "rdraw", "rmap", "rscrol", "rnote", "ricons", "robjs", "rshrou", "rpage", "shapes"};

static unsigned long slot_us[AMIGA_T_COUNT];
static unsigned long slot_calls[AMIGA_T_COUNT];
static unsigned long ticks;
static unsigned long groups;
static unsigned long report_start;

bool Amiga_Time_Detail;

void Amiga_Time_Add(int slot, unsigned long us)
{
    slot_us[slot] += us;
    slot_calls[slot]++;
}

void Amiga_Time_Groups(unsigned long n)
{
    groups += n;
}

static bool loading_off;

void Amiga_Loading_Off(void)
{
#ifdef __amigaos__
    Amiga_Screen_Loading(-1, NULL);
#endif
    loading_off = true;
}

void Amiga_Loading(int percent, const char* text)
{
    REPORT("Loading %d %%: %s", percent, text ? text : "");
#ifdef __amigaos__
    if (!loading_off) {
        Amiga_Screen_Loading(percent, text);
    }
#endif

    /* Debug: AMIGA_LOADING_DELAY=<ms> holds each step, to look at the loading box. */
    static const char* delay = getenv("AMIGA_LOADING_DELAY");
    if (delay && percent >= 0) {
        unsigned long until = Amiga_Timer_Us() + strtoul(delay, NULL, 10) * 1000UL;
        while ((long)(Amiga_Timer_Us() - until) < 0) {
        }
    }
}

void Amiga_Time_Tick()
{
    ticks++;
#ifndef __amigaos__
    /* The preview has no Amiga video backend to call the report. */
    static bool on = getenv("AMIGA_STATS") != NULL;
    if (on) {
        Amiga_Time_Report();
    }
#endif
}

void Amiga_Time_Report()
{
    unsigned long now = Amiga_Timer_Us();
    if (report_start == 0) {
        const char* level = getenv("AMIGA_STATS");
        Amiga_Time_Detail = level && atoi(level) >= 2;
        report_start = now;
        return;
    }
    unsigned long wall = now - report_start;
    if (wall < REPORT_US) {
        return;
    }

    /* Integer math in tenths: no need for printf float support. */
    unsigned long wall_ms = wall / 1000;
    unsigned long frames = slot_calls[AMIGA_T_SHOW];
    REPORT("Amiga time %lu.%lu s: %lu.%lu ticks/s, %lu.%lu frames/s",
             wall_ms / 1000,
             wall_ms % 1000 / 100,
             ticks * 10000 / wall_ms / 10,
             ticks * 10000 / wall_ms % 10,
             frames * 10000 / wall_ms / 10,
             frames * 10000 / wall_ms % 10);
    if (frames > 0) {
        /* Share of the screen converted per frame, in tenths of a percent. */
#ifdef __amigaos__
        unsigned long total = Amiga_Screen_Groups();
#else
        unsigned long total = 5120;
#endif
        unsigned long per_mille = groups * 1000 / total / frames;
        REPORT("  c2p changed %lu.%lu %% of the screen per frame", per_mille / 10, per_mille % 10);
    }
    groups = 0;
    for (int i = 0; i < AMIGA_T_COUNT; i++) {
        if (slot_calls[i] == 0) {
            continue;
        }
        unsigned long share = slot_us[i] / (wall / 1000); /* tenths of a percent */
#ifdef __amigaos__
        unsigned long avg = slot_us[i] / slot_calls[i] / 100; /* tenths of a ms */
#else
        unsigned long avg = slot_us[i] * 10 / slot_calls[i]; /* tenths of a us (the Mac is fast) */
#endif
        REPORT("  %-6s %3lu.%lu %%  %4lu.%lu " AVG_UNIT " x %lu",
                 slot_names[i],
                 share / 10,
                 share % 10,
                 avg / 10,
                 avg % 10,
                 slot_calls[i]);
        slot_us[i] = 0;
        slot_calls[i] = 0;
    }
    ticks = 0;
    report_start = now;
}

#endif
