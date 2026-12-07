// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_IDAT_H
#define AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

typedef struct {
   uint8_t  testPattern;    /* 0: constant, 1: sequential, 2: random, 3: static array, 4: file, etc */
   void    *staticDry;      /* Static dry input, all frames, packed rows; NULL for generated input */
   void    *staticWet;      /* Static wet input, all frames, packed rows; NULL for generated input */
   void    *staticOut;      /* Reference output, all frames, packed rows; NULL when not checked */
   uint32_t sampleDataType; /* AUDIOLIB_FLOAT32 or AUDIOLIB_FLOAT64 */
   uint32_t numSamples;     /* Samples per channel per frame */
   uint32_t numChannels;
   uint8_t  isInterleaved;
   int32_t  samplingRate;
   float    startMix; /* Mix applied with smoothingTime 0 before the test mix */
   float    mix;
   uint8_t  mixType;            /* 0 = CONSTANT_AMPLITUDE, 1 = CONSTANT_ENERGY */
   float    smoothingTime;      /* ms */
   uint32_t strideIn;           /* Row stride of the dry and wet buffers, in bytes */
   uint32_t strideOut;          /* Row stride of the output buffer, in bytes */
   uint32_t outputDataLocation; /* 0 -> HEAP (probably L2SRAM), 1 -> MSMC */
   uint32_t numReps;
   uint32_t testID;
   int32_t  frames; /* Number of frames to process */
} AUDIOLIB_effectBlend_testParams_t;

void AUDIOLIB_effectBlend_getTestParams(AUDIOLIB_effectBlend_testParams_t **params, int32_t *numTests);

#endif /* AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_IDAT_H */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend_idat.h                               */
/* ======================================================================== */
