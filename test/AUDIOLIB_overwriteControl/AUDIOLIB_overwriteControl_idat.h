// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_IDAT_H

#define AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

typedef struct {
   uint8_t testPattern; /* 0: constant, 1: sequential, 2: random, 3: static
                           array, 4: file, etc */
   void    *staticIn0;  /* input buffer */
   void    *staticIn1;  /* overwrite flags, int32_t per channel */
   void    *staticIn2;  /* overwrite values, float per channel */
   void    *staticOut;
   uint32_t inSamples;
   uint32_t inChannels;
   uint8_t  isInterleave;
   uint32_t strideIn;
   uint32_t strideOut;
   uint32_t dataType;
   uint32_t outputDataLocation; // 0 -> HEAP (probably L2SRAM), 1 -> MSMC
   uint32_t numReps;
   uint32_t testID;
} AUDIOLIB_overwriteControl_testParams_t;

void AUDIOLIB_overwriteControl_getTestParams(AUDIOLIB_overwriteControl_testParams_t **params, int32_t *numTests);

#endif /* define AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_IDAT_H */
