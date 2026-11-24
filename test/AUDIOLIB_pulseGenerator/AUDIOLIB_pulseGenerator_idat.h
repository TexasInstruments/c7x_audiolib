// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_IDAT_H

#define AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_IDAT_H

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

typedef struct {
   uint8_t  testPattern; // 1.Static
   void    *staticOut;
   uint32_t numSamples;
   float    period;
   float    onTime;
   int32_t  isOn;
   int32_t  isOnOffFrame; // frame before which isOn is set to 0, -1 for none
   int32_t  isOnOnFrame;  // frame before which isOn is set to 1, -1 for none
   uint32_t samplingRate;
   uint32_t dataType;
   uint32_t outputDataLocation; // 0 -> HEAP (probably L2SRAM), 1 -> MSMC
   uint32_t numReps;
   uint32_t testID;
   int32_t  numExecReps;
} AUDIOLIB_pulseGenerator_testParams_t;

void AUDIOLIB_pulseGenerator_getTestParams(AUDIOLIB_pulseGenerator_testParams_t **params, int32_t *numTests);

#endif /* define AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_IDAT_H */
