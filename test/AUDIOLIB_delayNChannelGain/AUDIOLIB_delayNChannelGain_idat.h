// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_IDAT_H

#define AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

typedef struct {
   uint8_t testPattern; /* 0: constant, 1: sequential, 2: random, 3: static
                           array, 4: file, etc */
   uint32_t dataType;
   uint32_t mode;
   void    *staticRefInCase;
   void    *staticDelaySizeCase;        /* CSV delay: delay per channel */
   void    *staticGainCase;             /* gain per channel of every frame, one row per frame */
   void    *staticGainStartCase;        /* ramp start per channel of the first frame */
   void    *staticRefOutCase;
   void    *staticUpdatedDelayCase;     /* delay buffer after the last frame */
   void    *staticUpdatedGainStartCase; /* ramp start after the last frame */
   uint32_t interleave;
   uint32_t numChannels;
   uint32_t numSamples;
   uint32_t strideIn;
   uint32_t strideOut;
   uint32_t strideDelay;        /* delay row stride in bytes: D_max + N (linear), power-of-two ring (circular) */
   uint32_t outputDataLocation; // 0 -> HEAP (probably L2SRAM), 1 -> MSMC
   uint32_t numReps;
   uint32_t numExecReps;
   uint32_t testID;
} AUDIOLIB_delayNChannelGain_testParams_t;

void AUDIOLIB_delayNChannelGain_getTestParams(AUDIOLIB_delayNChannelGain_testParams_t **params, int32_t *numTests);

#endif /* define AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_IDAT_H */
