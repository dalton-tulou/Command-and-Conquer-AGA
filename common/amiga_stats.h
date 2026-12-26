/*
** Time measurement for the Amiga build. Every 5 seconds a report goes to the log
** (debug.log): game ticks and shown frames per second, and for each measured part
** its share of the wall time and the average time per call.
**
** AMIGA_TIME(slot) measures the rest of the enclosing block. On other platforms it
** does nothing.
*/
#ifndef AMIGA_STATS_H
#define AMIGA_STATS_H

enum AmigaTimeSlot
{
    AMIGA_T_INPUT,  /* Map.Input and Keyboard_Process */
    AMIGA_T_RENDER, /* Map.Render: the game draws into its pages */
    AMIGA_T_LOGIC,  /* Logic.AI */
    AMIGA_T_SYNC,   /* Sync_Delay: waiting for the next game tick, with frames shown meanwhile */
    AMIGA_T_SHOW,   /* Video_Render_Frame: cursor and C2P */
    AMIGA_T_C2P,    /* C2P alone */
    AMIGA_T_SLEEP,  /* waiting for the vertical blank or the game tick */
    AMIGA_T_CBACK,  /* Call_Back in the Sync_Delay loop (music, sound) */
    AMIGA_T_CYCLE,  /* Color_Cycle in the Sync_Delay loop */
    AMIGA_T_LINPUT, /* Map.Input and Keyboard_Process in the Sync_Delay loop */
    AMIGA_T_LRENDR, /* Map.Render in the Sync_Delay loop */
    AMIGA_T_SKIP,   /* Video_Render_Frame with nothing changed: no C2P */
    /* Parts of Map.Render, in the tick and in the Sync_Delay loop together. */
    AMIGA_T_RDRAW,  /* Draw_It: the map, the sidebar and the tabs */
    AMIGA_T_RMAP,   /* DisplayClass::Draw_It: the map alone (the five below and its overhead) */
    AMIGA_T_RSCROL, /* scroll: the picture moved in the chunky page */
    AMIGA_T_RNOTE,  /* scroll: Amiga_Note_Scroll (waits, the comparison copy, starting the blit) */
    AMIGA_T_RICONS, /* terrain, smudges and overlays */
    AMIGA_T_ROBJS,  /* units, buildings and animations */
    AMIGA_T_RSHROU, /* the shroud */
    AMIGA_T_RPAGE,  /* HidPage copied to SeenBuff */
    AMIGA_T_SHAPES, /* every shape drawn, in all parts; only with AMIGA_STATS=2 */
    AMIGA_T_COUNT
};

/*
** On the Amiga, and in the Mac preview build (AMIGA_PROTO) for comparisons; the preview
** reports to stderr when AMIGA_STATS is set.
*/
#if defined(__amigaos__) || defined(AMIGA_PROTO)
extern "C" unsigned long Amiga_Timer_Us(void);

void Amiga_Time_Add(int slot, unsigned long us);

/* Adds the 32-pixel groups one partial C2P converted (5120 = the whole screen). */
void Amiga_Time_Groups(unsigned long groups);

/* Counts one game tick (Main_Loop). */
void Amiga_Time_Tick();

/* Startup progress: a loading box on the screen (percent < 0 removes it), also logged. */
void Amiga_Loading(int percent, const char* text);
/*
** Takes the loading box away for good (later steps are only logged). Used when the videos
** are there: the logo plays during startup, and the box would hide it.
*/
void Amiga_Loading_Off(void);

/* Writes a report if 5 seconds have passed since the last one. */
void Amiga_Time_Report();

struct AmigaTimeScope
{
    int Slot;
    unsigned long Start;
    explicit AmigaTimeScope(int slot)
        : Slot(slot)
        , Start(Amiga_Timer_Us())
    {
    }
    ~AmigaTimeScope()
    {
        Amiga_Time_Add(Slot, Amiga_Timer_Us() - Start);
    }
};

#define AMIGA_TIME(slot) AmigaTimeScope amiga_time_scope(slot)

/* AMIGA_STATS=2: also time what is called so often that the clock reads would be noticed. */
extern bool Amiga_Time_Detail;

struct AmigaTimeDetailScope
{
    int Slot;
    bool On;
    unsigned long Start;
    explicit AmigaTimeDetailScope(int slot)
        : Slot(slot)
        , On(Amiga_Time_Detail)
        , Start(On ? Amiga_Timer_Us() : 0)
    {
    }
    ~AmigaTimeDetailScope()
    {
        if (On) {
            Amiga_Time_Add(Slot, Amiga_Timer_Us() - Start);
        }
    }
};

#define AMIGA_TIME_DETAIL(slot) AmigaTimeDetailScope amiga_time_detail_scope(slot)
#else
#define AMIGA_TIME(slot) ((void)0)
#define AMIGA_TIME_DETAIL(slot) ((void)0)
inline void Amiga_Time_Tick()
{
}
inline void Amiga_Time_Groups(unsigned long)
{
}
inline void Amiga_Loading(int, const char*)
{
}
inline void Amiga_Loading_Off(void)
{
}
inline void Amiga_Time_Report()
{
}
#endif

#endif
