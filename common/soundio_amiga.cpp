/*
** Paula sound output for the Amiga port (the SoundImp backend for soundio_common.cpp).
**
** soundio_common.cpp decodes every playing sample (sound effects, speech and the
** streamed music) into chunks of PCM and queues them here, per sample tracker, like it
** does for OpenAL. This file mixes the trackers in software into one mono stream at
** about 22 kHz and plays it as 14 bits on all four Paula channels:
**
**   channel 0 (left) and 1 (right): the high 8 bits, volume 64
**   channel 3 (left) and 2 (right): the low 6 bits, volume 1
**
** The channels are allocated through audio.device, then driven directly. Three chip RAM
** buffers rotate: when the audio interrupt of channel 0 says buffer k has started, the
** handler points the channels at buffer k+1 (mixed earlier) and mixes buffer k+2 (which
** finished playing before k). The mixing runs in the interrupt; the game side only
** touches the queues inside Disable()/Enable().
**
** All sources are 22050 Hz (soundio_common.cpp rounds 20-24 kHz to 22050). The output
** runs at the nearest Paula rate (PAL period 161: 22030 Hz, NTSC 162: 22096 Hz), and a
** 22050 Hz source is played one sample per output sample: 0.1-0.2 % off in pitch,
** which nobody hears. Other source rates are stepped (nearest sample).
**
** The video player (vqaaudio_amiga.cpp) has a tracker of its own with a longer queue
** (Amiga_Sound_Set_Queue) and takes its clock from the samples mixed from it
** (Amiga_Sound_Mixed), so the pictures follow the sound.
**
** AMIGA_SOUND=0 turns sound off. AMIGA_SOUND_STATS=1 logs interrupts, mixed tracks and
** the peak level every 5 seconds.
*/
#ifdef __amigaos__

#include "soundio_imp.h"
#include "soundio_amiga.h"
#include "debugstring.h"

#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <devices/audio.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <proto/exec.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern struct ExecBase* SysBase;

enum
{
    OUT_SAMPLES = 1024,    // Per buffer: about 46 ms.
    OUT_BUFFERS = 3,       // Playing, next, being mixed.
    TRACK_BUFFERS = 2,     // Queued chunks per tracker (as OPENAL_BUFFER_COUNT).
    MAX_TRACK_BUFFERS = 64, // Longest queue (Amiga_Sound_Set_Queue, the video sound).
    NOMINAL_RATE = 22050,  // Sources at this rate play 1:1.
    MAX_TRACKS = 8,
};

struct TrackBuffer
{
    int16_t* Data;
    unsigned Capacity; // samples
    unsigned Length;   // samples
};

struct SampleTrackerTypeImp
{
    TrackBuffer Buffers[MAX_TRACK_BUFFERS];
    int Limit;       // Buffers in the queue ring: TRACK_BUFFERS, or more for the video.
    int Head;        // Buffer being played.
    int Queued;      // Buffers queued, starting at Head.
    unsigned Pos;    // 16.16 position in the head buffer.
    unsigned Step;   // 16.16 source samples per output sample.
    int Bits;
    int Rate;
    int Volume;      // 0..65535 (soundio_common gives up to 255 * 255)
    bool Playing;
    volatile unsigned long Mixed; // Output samples mixed from this tracker (clock for videos).
};

static volatile struct Custom* const hw = (volatile struct Custom*)0xdff000;

static struct MsgPort* audio_port;
static struct IOAudio* audio_io;
static bool audio_open;
static bool started;
static bool paused;

static int8_t* chip_hi[OUT_BUFFERS];
static uint8_t* chip_lo[OUT_BUFFERS];
static int32_t mix_acc[OUT_SAMPLES];
static int playing_buffer;
static unsigned short period;

static SampleTrackerTypeImp* tracks[MAX_TRACKS];
static int track_count;

static volatile unsigned long stat_interrupts, stat_tracks, stat_peak, stat_clipped, stat_max_active;

extern "C" unsigned long Amiga_Timer_Us(void);

static void Sound_Stats(void)
{
    static int on = -1;
    static unsigned long last;
    if (on < 0) {
        on = getenv("AMIGA_SOUND_STATS") != NULL;
        last = Amiga_Timer_Us();
    }
    unsigned long now = Amiga_Timer_Us();
    if (!on || now - last < 5000000) {
        return;
    }
    Disable();
    unsigned long ints = stat_interrupts, trk = stat_tracks, peak = stat_peak, clip = stat_clipped,
                  act = stat_max_active;
    stat_interrupts = stat_tracks = stat_peak = stat_clipped = stat_max_active = 0;
    Enable();
    DBG_INFO("Amiga sound: %lu buffers/s, %lu track buffers mixed (max %lu at once), peak %lu, clipped %lu of %lu",
             ints * 1000000 / (now - last),
             trk,
             act,
             peak,
             clip,
             ints * OUT_SAMPLES);
    last = now;
}

static struct Interrupt audio_int;
static struct Interrupt* old_audio_int;
static bool int_installed;

/*
** Mixes the trackers into out buffer n. Runs in the audio interrupt (and once at start).
*/
static void Mix_Buffer(int n)
{
    memset(mix_acc, 0, sizeof(mix_acc));

    if (!paused) {
        unsigned long active = 0;
        for (int t = 0; t < track_count; t++) {
            SampleTrackerTypeImp* st = tracks[t];
            if (!st->Playing || st->Queued == 0 || st->Volume == 0) {
                continue;
            }
            int vol = st->Volume;
            stat_tracks++;
            if (++active > stat_max_active) {
                stat_max_active = active;
            }
            for (int i = 0; i < OUT_SAMPLES && st->Queued > 0;) {
                TrackBuffer* b = &st->Buffers[st->Head];
                unsigned idx = st->Pos >> 16;
                if (idx >= b->Length) {
                    /* Chunk done: the game can refill it. */
                    st->Pos -= b->Length << 16;
                    st->Head = (st->Head + 1) % st->Limit;
                    st->Queued--;
                    continue;
                }
                const int16_t* d = b->Data;
                if (st->Step == 0x10000) {
                    int count = b->Length - idx;
                    if (count > OUT_SAMPLES - i) {
                        count = OUT_SAMPLES - i;
                    }
                    for (int j = 0; j < count; j++) {
                        mix_acc[i + j] += (d[idx + j] * vol) >> 16;
                    }
                    i += count;
                    st->Pos += count << 16;
                    st->Mixed += count;
                } else {
                    mix_acc[i++] += (d[idx] * vol) >> 16;
                    st->Pos += st->Step;
                    st->Mixed++;
                }
            }
        }
    }

    int8_t* hi = chip_hi[n];
    uint8_t* lo = chip_lo[n];
    for (int i = 0; i < OUT_SAMPLES; i++) {
        int32_t s = mix_acc[i];
        if ((unsigned long)(s < 0 ? -s : s) > stat_peak) {
            stat_peak = s < 0 ? -s : s;
        }
        if (s > 32767) {
            s = 32767;
            stat_clipped++;
        } else if (s < -32768) {
            s = -32768;
            stat_clipped++;
        }
        hi[i] = (int8_t)(s >> 8);
        lo[i] = (uint8_t)((s & 0xff) >> 2);
    }
}

static void Point_Channels(int n)
{
    hw->aud[0].ac_ptr = (UWORD*)chip_hi[n];
    hw->aud[1].ac_ptr = (UWORD*)chip_hi[n];
    hw->aud[2].ac_ptr = (UWORD*)chip_lo[n];
    hw->aud[3].ac_ptr = (UWORD*)chip_lo[n];
}

/*
** Audio interrupt of channel 0: a buffer has started (its pointer is latched), so the
** channels can be pointed at the next one. Called by exec with the interrupt vector
** convention; a plain C function is fine since it only uses d0/d1/a0/a1 as scratch.
*/
static void Audio_Interrupt(void)
{
    hw->intreq = INTF_AUD0;
    hw->intreq = INTF_AUD0; // Twice: the first write can be late on fast CPUs.

    int next = (playing_buffer + 1) % OUT_BUFFERS;
    int after = (playing_buffer + 2) % OUT_BUFFERS;
    Point_Channels(next);
    playing_buffer = next;
    stat_interrupts++;
    Mix_Buffer(after);
}

static void Stop_Output(void)
{
    if (started) {
        hw->intena = INTF_AUD0;
        hw->dmacon = DMAF_AUD0 | DMAF_AUD1 | DMAF_AUD2 | DMAF_AUD3;
        for (int c = 0; c < 4; c++) {
            hw->aud[c].ac_vol = 0;
        }
        started = false;
    }
    if (int_installed) {
        SetIntVector(INTB_AUD0, old_audio_int);
        int_installed = false;
    }
}

static void Free_Output(void)
{
    Stop_Output();
    if (audio_open) {
        CloseDevice((struct IORequest*)audio_io);
        audio_open = false;
    }
    if (audio_io) {
        DeleteIORequest((struct IORequest*)audio_io);
        audio_io = NULL;
    }
    if (audio_port) {
        DeleteMsgPort(audio_port);
        audio_port = NULL;
    }
    for (int n = 0; n < OUT_BUFFERS; n++) {
        if (chip_hi[n]) {
            FreeVec(chip_hi[n]);
            chip_hi[n] = NULL;
        }
        if (chip_lo[n]) {
            FreeVec(chip_lo[n]);
            chip_lo[n] = NULL;
        }
    }
}

bool SoundImp_Init(int bits_per_sample, bool stereo, int rate, bool reverse_channels)
{
    const char* env = getenv("AMIGA_SOUND");
    if (env && atoi(env) == 0) {
        DBG_INFO("Amiga sound: off (AMIGA_SOUND=0)");
        return false;
    }

    static UBYTE all_channels = 0x0f;
    audio_port = CreateMsgPort();
    audio_io = audio_port ? (struct IOAudio*)CreateIORequest(audio_port, sizeof(struct IOAudio)) : NULL;
    if (!audio_io) {
        DBG_ERROR("Amiga sound: no memory for audio.device request");
        Free_Output();
        return false;
    }
    audio_io->ioa_Request.io_Message.mn_Node.ln_Pri = 127;
    audio_io->ioa_Data = &all_channels;
    audio_io->ioa_Length = 1;
    if (OpenDevice((CONST_STRPTR) "audio.device", 0, (struct IORequest*)audio_io, 0) != 0) {
        DBG_ERROR("Amiga sound: could not allocate the four Paula channels (audio.device)");
        Free_Output();
        return false;
    }
    audio_open = true;

    for (int n = 0; n < OUT_BUFFERS; n++) {
        chip_hi[n] = (int8_t*)AllocVec(OUT_SAMPLES, MEMF_CHIP | MEMF_CLEAR);
        chip_lo[n] = (uint8_t*)AllocVec(OUT_SAMPLES, MEMF_CHIP | MEMF_CLEAR);
        if (!chip_hi[n] || !chip_lo[n]) {
            DBG_ERROR("Amiga sound: no chip memory for the output buffers");
            Free_Output();
            return false;
        }
    }

    /* Paula clock is 5 E-clocks: 3546895 Hz on PAL machines, 3579545 Hz on NTSC. */
    unsigned long clock = SysBase->ex_EClockFrequency * 5;
    period = (unsigned short)((clock + NOMINAL_RATE / 2) / NOMINAL_RATE);

    playing_buffer = 0;
    Mix_Buffer(0);
    Mix_Buffer(1);

    audio_int.is_Node.ln_Type = NT_INTERRUPT;
    audio_int.is_Node.ln_Pri = 0;
    audio_int.is_Node.ln_Name = (char*)"vanillatd sound";
    audio_int.is_Data = NULL;
    audio_int.is_Code = (void (*)())Audio_Interrupt;

    hw->dmacon = DMAF_AUD0 | DMAF_AUD1 | DMAF_AUD2 | DMAF_AUD3;
    hw->intena = INTF_AUD0 | INTF_AUD1 | INTF_AUD2 | INTF_AUD3;
    hw->intreq = INTF_AUD0 | INTF_AUD1 | INTF_AUD2 | INTF_AUD3;
    old_audio_int = SetIntVector(INTB_AUD0, &audio_int);
    int_installed = true;

    for (int c = 0; c < 4; c++) {
        hw->aud[c].ac_len = OUT_SAMPLES / 2;
        hw->aud[c].ac_per = period;
        hw->aud[c].ac_vol = c < 2 ? 64 : 1;
    }
    Point_Channels(0);
    started = true;
    /* DMA latches buffer 0 and raises the interrupt, which queues buffer 1. */
    hw->intena = INTF_SETCLR | INTF_AUD0;
    hw->dmacon = DMAF_SETCLR | DMAF_AUD0 | DMAF_AUD1 | DMAF_AUD2 | DMAF_AUD3;

    atexit(Free_Output);
    DBG_INFO("Amiga sound: Paula 14-bit mono, period %u (%lu Hz), %d samples per buffer",
             period,
             clock / period,
             OUT_SAMPLES);
    return true;
}

void SoundImp_Shutdown()
{
    Free_Output();
}

void SoundImp_PauseSound()
{
    paused = true;
}

bool SoundImp_ResumeSound()
{
    paused = false;
    return started;
}

SampleTrackerTypeImp* SoundImp_Init_Sample(int bits_per_sample, bool stereo, int rate)
{
    if (track_count >= MAX_TRACKS) {
        return NULL;
    }
    SampleTrackerTypeImp* st = (SampleTrackerTypeImp*)calloc(1, sizeof(*st));
    if (!st) {
        return NULL;
    }
    SoundImp_Set_Sample_Attributes(st, bits_per_sample, stereo, rate);
    st->Volume = 0xffff;
    st->Limit = TRACK_BUFFERS;
    Disable();
    tracks[track_count++] = st;
    Enable();
    return st;
}

void SoundImp_Shutdown_Sample(SampleTrackerTypeImp* st)
{
    Disable();
    for (int t = 0; t < track_count; t++) {
        if (tracks[t] == st) {
            tracks[t] = tracks[--track_count];
            break;
        }
    }
    Enable();
    for (int b = 0; b < MAX_TRACK_BUFFERS; b++) {
        free(st->Buffers[b].Data);
    }
    free(st);
}

void SoundImp_Set_Sample_Attributes(SampleTrackerTypeImp* st, int bits_per_sample, bool stereo, int rate)
{
    /* All game sounds are mono; stereo data would play at half speed per channel pair. */
    Disable();
    st->Bits = bits_per_sample;
    st->Rate = rate;
    st->Step = rate == NOMINAL_RATE ? 0x10000 : (unsigned)(((unsigned long long)rate << 16) / NOMINAL_RATE);
    Enable();
}

void SoundImp_Set_Sample_Volume(SampleTrackerTypeImp* st, unsigned int volume)
{
    st->Volume = volume > 0xffff ? 0xffff : volume; // One word write: no lock needed.
}

int SoundImp_Get_Sample_Free_Buffer_Count(SampleTrackerTypeImp* st)
{
    Sound_Stats();
    return st->Limit - st->Queued;
}

void SoundImp_Buffer_Sample_Data(SampleTrackerTypeImp* st, const void* data, size_t datalen)
{
    if (st->Queued >= st->Limit || datalen == 0) {
        return;
    }
    /* The slot after the queued ones is not touched by the interrupt. */
    TrackBuffer* b = &st->Buffers[(st->Head + st->Queued) % st->Limit];
    unsigned samples = st->Bits == 8 ? (unsigned)datalen : (unsigned)(datalen / 2);
    if (samples > b->Capacity) {
        int16_t* p = (int16_t*)realloc(b->Data, samples * sizeof(int16_t));
        if (!p) {
            return;
        }
        b->Data = p;
        b->Capacity = samples;
    }
    if (st->Bits == 8) {
        const uint8_t* s = (const uint8_t*)data;
        for (unsigned i = 0; i < samples; i++) {
            b->Data[i] = (int16_t)((s[i] - 128) << 8);
        }
    } else {
        /* Decoded ADPCM is in native (big-endian) order. */
        memcpy(b->Data, data, samples * sizeof(int16_t));
    }
    b->Length = samples;
    Disable();
    if (st->Queued == 0) {
        st->Pos = 0;
    }
    st->Queued++;
    Enable();
}

void SoundImp_Start_Sample(SampleTrackerTypeImp* st)
{
    st->Playing = true;
}

void SoundImp_Stop_Sample(SampleTrackerTypeImp* st)
{
    Disable();
    st->Playing = false;
    st->Queued = 0;
    st->Pos = 0;
    Enable();
}

bool SoundImp_Sample_Status(SampleTrackerTypeImp* st)
{
    return st->Playing && st->Queued > 0;
}

bool Amiga_Sound_Set_Queue(SampleTrackerTypeImp* st, int buffers)
{
    if (buffers < 1 || buffers > MAX_TRACK_BUFFERS) {
        return false;
    }
    Disable();
    bool ok = st->Queued == 0;
    if (ok) {
        st->Limit = buffers;
        st->Head = 0;
        st->Pos = 0;
    }
    Enable();
    return ok;
}

int Amiga_Sound_Queued(SampleTrackerTypeImp* st)
{
    return st->Queued;
}

unsigned long Amiga_Sound_Mixed(SampleTrackerTypeImp* st)
{
    return st->Mixed; // One long read: no lock needed.
}

int Amiga_Sound_Latency(void)
{
    /*
    ** A buffer is mixed when the one before it starts playing, so mixed samples are heard
    ** between one and two buffers later.
    */
    return OUT_SAMPLES * 3 / 2;
}

bool Amiga_Sound_Running(void)
{
    return started && int_installed;
}

int Amiga_Sound_Rate(void)
{
    return NOMINAL_RATE;
}

void Amiga_Sound_Pause_Sample(SampleTrackerTypeImp* st, bool pause)
{
    st->Playing = !pause; // One byte write: the interrupt skips it, the queue stays.
}

#endif
