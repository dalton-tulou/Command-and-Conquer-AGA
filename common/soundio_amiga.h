/*
** Amiga sound output (soundio_amiga.cpp): what the video player needs beyond SoundImp_*.
*/
#ifndef SOUNDIO_AMIGA_H
#define SOUNDIO_AMIGA_H

struct SampleTrackerTypeImp;

/* Queue length of a tracker in chunks (default 2, at most 64). Only while it is empty. */
bool Amiga_Sound_Set_Queue(SampleTrackerTypeImp* st, int buffers);
/* Chunks queued and not yet played to the end. */
int Amiga_Sound_Queued(SampleTrackerTypeImp* st);
/* Output samples mixed from the tracker so far: stops while its queue is empty. */
unsigned long Amiga_Sound_Mixed(SampleTrackerTypeImp* st);
/* About how many samples later a mixed sample is heard. */
int Amiga_Sound_Latency(void);
/* Is the mixer playing (sound found and not turned off with AMIGA_SOUND=0)? */
bool Amiga_Sound_Running(void);
/* Output samples per second the mixer counts in (22050; Paula plays within 0.2 %). */
int Amiga_Sound_Rate(void);
/* Holds a tracker (its queue stays) or lets it play on. */
void Amiga_Sound_Pause_Sample(SampleTrackerTypeImp* st, bool pause);

#endif
