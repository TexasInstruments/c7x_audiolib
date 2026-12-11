// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_IDAT_H

#define AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

typedef struct {
   uint8_t testPattern; /* 0: constant, 1: sequential, 2: random, 3: static
                           array, 4: file, etc */
   uint32_t dataType;
   uint32_t mode;
   void    *staticRefInCase;
   void    *staticDelaySizeCase;   /* CSV initialDelay: start delay per path, set() with smoothing 0 */
   void    *staticTargetDelayCase; /* CSV delay: target per path given to set() before the first frame */
   void    *staticGainInitCase;    /* CSV initialGain: start gain per path (float), set() with smoothing 0 */
   void    *staticTargetGainCase;  /* CSV gain: target gain per path (float) given to set() before the first frame */
   void    *staticRefOutCase;
   void    *staticUpdatedDelayCase;
   uint32_t interleave;
   uint32_t inChannels;
   uint32_t outChannels;
   uint32_t numSamples;
   uint32_t maxDelay; /* CSV maxDelay: sizes the delay buffer rows */
   uint32_t strideIn;
   uint32_t strideOut;
   int32_t  samplingRate;
   float    smoothingTimeDelay;
   float    smoothingTimeGain;
   uint32_t outputDataLocation; // 0 -> HEAP (probably L2SRAM), 1 -> MSMC
   uint32_t numReps;
   uint32_t numExecReps;
   uint32_t testID;
} AUDIOLIB_smoothedDelayMixer_testParams_t;

void AUDIOLIB_smoothedDelayMixer_getTestParams(AUDIOLIB_smoothedDelayMixer_testParams_t **params,
                                               int32_t                                   *numTests);

#endif /* define AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_IDAT_H */
