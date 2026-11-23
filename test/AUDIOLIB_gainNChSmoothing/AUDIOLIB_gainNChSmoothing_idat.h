// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_IDAT_H

#define AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

/* Field order must match what AUDIOLIB_idat_gen/AUDIOLIB_gainNChSmoothing/gen_data.py
   writes into AUDIOLIB_gainNChSmoothing_idat.c. */
typedef struct {
   uint8_t testPattern; /* 0: constant, 1: sequential, 2: random, 3: static
                           array, 4: file, etc */
   void    *staticIn;
   void    *currentGain; // numChannels entries: initialGain, the gain each channel starts at
   void    *targetGain;  // numChannels entries: gain, the target each channel fades to
   void    *staticOut;
   uint32_t numSamples;
   uint32_t numChannels;
   uint8_t  isInterleaved;
   uint32_t strideIn;
   uint32_t strideOut;
   float    fadeTime;
   int32_t  samplingRate;
   uint32_t numExecReps;
   uint8_t  fadeType; // 0: SYMMETRIC, 1: SMOOTH
   uint32_t sampleDataType;
   uint32_t outputDataLocation; // 0 -> HEAP (probably L2SRAM), 1 -> MSMC
   uint32_t numReps;
   uint32_t testID;
} AUDIOLIB_gainNChSmoothing_testParams_t;

void AUDIOLIB_gainNChSmoothing_getTestParams(AUDIOLIB_gainNChSmoothing_testParams_t **params, int32_t *numTests);

#endif /* define AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_IDAT_H */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_gainNChSmoothing_idat.h                          */
/* ======================================================================== */
