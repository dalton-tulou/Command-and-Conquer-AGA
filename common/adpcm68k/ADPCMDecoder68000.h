/*
** C prototypes for ADPCMDecoder68000.s (adpcm-68k, changed for vanillatd to take its
** arguments on the stack). IMA ADPCM, low nibble first (Westwood order).
*/
#ifndef ADPCMDECODER68000_H
#define ADPCMDECODER68000_H

#ifdef __cplusplus
extern "C" {
#endif

/* Same layout as ADPCMDecoderState in ADPCMDecoder68000.i. Index is the step index * 64. */
typedef struct ADPCMDecoderState
{
    const void* ReadPtr;
    void* WritePtr;
    short Index;
    short ValPred;
} ADPCMDecoderState;

/* Once, before any other call. */
void ADPCMDecoder_InitTables(void);

/* num_samples must be even; input is num_samples / 2 bytes. */
void ADPCMDecoder_16Bit(const void* input, short* output, unsigned long num_samples);
void ADPCMDecoder_16Bit_Init(ADPCMDecoderState* state, const void* input, short* output);
void ADPCMDecoder_16Bit_Decode(ADPCMDecoderState* state, unsigned long num_samples);

void ADPCMDecoder_8Bit(const void* input, signed char* output, unsigned long num_samples);
void ADPCMDecoder_8Bit_Init(ADPCMDecoderState* state, const void* input, signed char* output);
void ADPCMDecoder_8Bit_Decode(ADPCMDecoderState* state, unsigned long num_samples);

#ifdef __cplusplus
}
#endif

#endif
