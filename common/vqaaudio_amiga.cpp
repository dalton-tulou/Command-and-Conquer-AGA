/*
** Video sound for the Amiga port: the VQA player's audio backend on the Paula mixer
** (soundio_amiga.cpp).
**
** The loader decodes each frame's sound (IMA ADPCM, 22050 Hz) into its ring buffer
** (VQAAudio::Buffer, blocks of HMIBufSize bytes marked in IsLoaded), as for OpenAL. This
** file moves whole blocks from the ring into a sample tracker of its own, whose queue
** is longer than the game's (QUEUE_BLOCKS). The mixer plays it in the audio interrupt,
** so the sound goes on while the player waits for the disk.
**
** The video clock (VQA_GetTime, 1/60 s) is the number of samples mixed from that
** tracker, less the mixer's latency. When the loader falls behind and the queue runs
** dry, the clock stops with the sound, and the pictures wait for it instead of drifting
** away. Without sound (AMIGA_SOUND=0, or a video without audio) a 60 Hz timer is used.
**
** Stereo sound (one video) is mixed down to mono.
*/
#ifdef __amigaos__

#include "vqaaudio.h"
#include "soundio_amiga.h"
#include "soundio_imp.h"
#include "debugstring.h"
#include "timer.h"
#include "vqafile.h"
#include "vqaloader.h"
#include "vqatask.h"

#include <stdlib.h>
#include <string.h>

enum
{
    QUEUE_BLOCKS = 48, // Ring blocks queued in the mixer: up to 48 x 1024 samples, 2.2 s
                       // (in practice as far as the loader is ahead: 6 frames, 0.4 s).
};

int AudioFlags;

static VQAHandle* AudioVQAHandle;
static SampleTrackerTypeImp* track;
static unsigned long mixed_base;
static unsigned next_block;      // Ring block to queue next.
static int TickOffset;
static unsigned paused_at;       // Clock when paused, 0 when playing.
static int16_t* mono;            // Downmix buffer for stereo sound.
static unsigned mono_len;
static TimerClass timer;         // Clock without sound.

/*
** Queues the ring blocks the loader has filled, while the mixer has room for them.
*/
static void Pump(void)
{
    if (track == NULL || AudioVQAHandle == NULL) {
        return;
    }
    VQAConfig* config = &AudioVQAHandle->Config;
    VQAAudio* audio = &AudioVQAHandle->VQABuf->Audio;
    if (audio->Buffer == NULL || audio->NumAudBlocks == 0) {
        return;
    }

    while (SoundImp_Get_Sample_Free_Buffer_Count(track) > 0 && audio->IsLoaded[next_block] == 1) {
        const uint8_t* block = audio->Buffer + next_block * config->HMIBufSize;
        if (audio->Channels == 2) {
            unsigned samples = config->HMIBufSize / 4;
            if (mono_len < samples) {
                int16_t* p = (int16_t*)realloc(mono, samples * sizeof(int16_t));
                if (p == NULL) {
                    return;
                }
                mono = p;
                mono_len = samples;
            }
            const int16_t* s = (const int16_t*)block;
            for (unsigned i = 0; i < samples; i++) {
                mono[i] = (int16_t)((s[2 * i] + s[2 * i + 1]) >> 1);
            }
            SoundImp_Buffer_Sample_Data(track, mono, samples * sizeof(int16_t));
        } else {
            SoundImp_Buffer_Sample_Data(track, block, config->HMIBufSize);
        }
        audio->IsLoaded[next_block] = 0;
        audio->SamplesPlayed += config->HMIBufSize / (audio->Channels * 2);
        if (++next_block >= audio->NumAudBlocks) {
            next_block = 0;
        }
    }
}

int VQA_StartTimerInt(VQAHandle* handle, int a2)
{
    (void)a2;
    handle->VQABuf->Audio.Flags |= VQA_AUDIO_FLAG_UNKNOWN016;
    return 0;
}

void VQA_StopTimerInt(VQAHandle* handle)
{
    (void)handle;
}

int VQA_OpenAudio(VQAHandle* handle, void* hwnd)
{
    (void)hwnd;
    VQAConfig* config = &handle->Config;
    VQAAudio* audio = &handle->VQABuf->Audio;

    if (config->AudioRate == -1) {
        config->AudioRate = audio->SampleRate;
    }
    if (audio->BitsPerSample != 16 || audio->Channels < 1 || audio->Channels > 2) {
        DBG_WARN("Video sound: %d bits, %d channels not supported, playing without sound",
                 audio->BitsPerSample,
                 audio->Channels);
        config->OptionFlags &= ~VQAOPTF_AUDIO;
        return 0;
    }
    audio->Flags |= VQA_AUDIO_FLAG_UNKNOWN001;
    AudioFlags |= VQA_AUDIO_FLAG_UNKNOWN001;
    return 0;
}

void VQA_CloseAudio(VQAHandle* handle)
{
    VQA_StopAudio(handle);
    handle->VQABuf->Audio.Flags &= ~(VQA_AUDIO_FLAG_UNKNOWN001 | VQA_AUDIO_FLAG_UNKNOWN002);
    AudioFlags &= ~(VQA_AUDIO_FLAG_UNKNOWN001 | VQA_AUDIO_FLAG_UNKNOWN002 | VQA_AUDIO_FLAG_AUDIO_DMA_TIMER);
}

int VQA_StartAudio(VQAHandle* handle)
{
    VQAAudio* audio = &handle->VQABuf->Audio;

    if (AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER) {
        return -1; // Already playing.
    }

    track = Amiga_Sound_Running() ? SoundImp_Init_Sample(16, false, audio->SampleRate) : NULL;
    if (track == NULL) {
        DBG_WARN("Video sound: no free sample tracker, playing without sound");
        return 0; // The 60 Hz timer drives the pictures.
    }
    Amiga_Sound_Set_Queue(track, QUEUE_BLOCKS);
    AudioVQAHandle = handle;
    next_block = 0;
    paused_at = 0;
    Pump();
    mixed_base = Amiga_Sound_Mixed(track);
    SoundImp_Start_Sample(track);

    audio->Flags |= VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    AudioFlags |= VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    return 0;
}

void VQA_StopAudio(VQAHandle* handle)
{
    if (track != NULL) {
        SoundImp_Stop_Sample(track);
        SoundImp_Shutdown_Sample(track);
        track = NULL;
    }
    if (handle && handle->VQABuf) {
        handle->VQABuf->Audio.Flags &= ~VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    }
    AudioFlags &= ~VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    AudioVQAHandle = NULL;
    free(mono);
    mono = NULL;
    mono_len = 0;
}

void VQA_PauseAudio()
{
    if (paused_at == 0 && AudioVQAHandle != NULL) {
        unsigned now = VQA_GetTime(AudioVQAHandle);
        if (track != NULL) {
            Amiga_Sound_Pause_Sample(track, true);
        } else {
            timer.Stop();
        }
        paused_at = now ? now : 1;
    }
}

void VQA_ResumeAudio()
{
    if (paused_at != 0) {
        if (track != NULL) {
            Amiga_Sound_Pause_Sample(track, false);
        } else {
            timer.Start();
        }
        paused_at = 0;
    }
}

/*
** Copies the frame's decoded sound (TempBuf) into the ring, as vqaaudio_openal.cpp does.
** Returns VQAERR_SLEEPING when the ring is full: the loader tries again later.
*/
int VQA_CopyAudio(VQAHandle* handle)
{
    VQAConfig* config = &handle->Config;
    VQAAudio* audio = &handle->VQABuf->Audio;

    Pump();

    if (!(config->OptionFlags & VQAOPTF_AUDIO) || audio->Buffer == NULL || audio->TempBufSize == 0) {
        return 0;
    }

    int current_block = audio->AudBufPos / config->HMIBufSize;
    int next = (audio->TempBufSize + audio->AudBufPos) / config->HMIBufSize;

    if ((unsigned)next >= audio->NumAudBlocks) {
        next -= audio->NumAudBlocks;
    }

    if (audio->IsLoaded[next] == 1) {
        return VQAERR_SLEEPING;
    }

    if (next < current_block) {
        int end_space = config->AudioBufSize - audio->AudBufPos;
        int remaining = audio->TempBufSize - end_space;
        memcpy(&audio->Buffer[audio->AudBufPos], audio->TempBuf, end_space);
        memcpy(audio->Buffer, &audio->TempBuf[end_space], remaining);
        audio->AudBufPos = remaining;
        audio->TempBufSize = 0;

        for (unsigned i = current_block; i < audio->NumAudBlocks; ++i) {
            audio->IsLoaded[i] = 1;
        }
        for (int i = 0; i < next; ++i) {
            audio->IsLoaded[i] = 1;
        }
    } else {
        memcpy(&audio->Buffer[audio->AudBufPos], audio->TempBuf, audio->TempBufSize);
        audio->AudBufPos += audio->TempBufSize;
        audio->TempBufSize = 0;

        for (int i = current_block; i < next; ++i) {
            audio->IsLoaded[i] = 1;
        }
    }

    Pump();
    return 0;
}

void VQA_SetTimer(VQAHandle* handle, int time, int method)
{
    (void)method;
    if (track == NULL) {
        timer.Set(0);
    }
    TickOffset = 0;
    TickOffset = time - (int)VQA_GetTime(handle);
}

/*
** The video clock in 1/60 s.
*/
unsigned VQA_GetTime(VQAHandle* handle)
{
    (void)handle;
    if (paused_at != 0) {
        return paused_at;
    }
    if (track == NULL) {
        return TickOffset + timer.Time();
    }

    Pump();
    long heard = (long)(Amiga_Sound_Mixed(track) - mixed_base) - Amiga_Sound_Latency();
    if (heard < 0) {
        heard = 0;
    }
    /* 60 * heard / rate without overflow: a 32-bit product would wrap after ~54 minutes. */
    unsigned long rate = Amiga_Sound_Rate();
    unsigned long s = (unsigned long)heard / rate;
    unsigned long r = (unsigned long)heard % rate;
    return TickOffset + (unsigned)(s * 60 + r * 60 / rate);
}

int VQA_TimerMethod()
{
    return track != NULL ? VQA_AUDIO_TIMER_METHOD_DMA : VQA_AUDIO_TIMER_METHOD_DOS;
}

#endif
