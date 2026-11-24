// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_pulseGenerator_priv.h"

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pOut)
{
   AUDIOLIB_STATUS                   status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_pulseGenerator_exec_cn");

   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t numSamples    = pKerPrivArgs->numSamples;
   int32_t  periodSamples = pKerPrivArgs->periodSamples;
   int32_t  onTimeSamples = pKerPrivArgs->onTimeSamples;
   int32_t  isOn          = pKerPrivArgs->setArgs.isOn;
   int32_t  count         = pKerPrivArgs->count;

   for (uint32_t i = 0; i < numSamples; i++) {
      /* idle: isOn is cleared and the last period has finished */
      if ((isOn == 0) && (count == 0)) {
         pOutLocal[i] = (dataType) 0.0f;
      }
      else {
         pOutLocal[i] = (count < onTimeSamples) ? (dataType) 1.0f : (dataType) 0.0f;
         count++;
         if (count >= periodSamples) {
            count = 0;
         }
      }
   }
   pKerPrivArgs->count = count;
   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pOut);
