// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_delayNChannelGain_priv.h"
#include <cstdint>

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_cn(AUDIOLIB_kernelHandle handle,
                                                   void *restrict pIn,
                                                   void *restrict pGain,
                                                   void *restrict pGainStart,
                                                   void *restrict pDelay,
                                                   void *restrict pOut,
                                                   void *restrict pScratch)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_delayNChannelGain_exec_cn");

   (void) pScratch;

   dataType *restrict pInLocal        = (dataType *) pIn;
   dataType *restrict pGainLocal      = (dataType *) pGain;
   dataType *restrict pGainStartLocal = (dataType *) pGainStart;
   dataType *restrict pDelayLocal     = (dataType *) pDelay;
   dataType *restrict pOutLocal       = (dataType *) pOut;

   uint32_t numSamples          = pKerPrivArgs->numSamples;
   uint32_t numChannels         = pKerPrivArgs->numChannels;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   uint32_t delayMask           = pKerPrivArgs->delayMask;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;

   // Element strides of a sample (along a channel) and of a channel, for both data formats
   int32_t sampleStepIn  = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) ? strideInElements : 1;
   int32_t channelStepIn = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) ? 1 : strideInElements;
   int32_t sampleStepOut = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) ? strideOutElements : 1;
   int32_t channelStepOut = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) ? 1 : strideOutElements;

   uint32_t i, j;

   for (i = 0; i < numChannels; i++) {
      dataType *pRow = &pDelayLocal[i * strideDelayElements];

      // Write the frame into the delay row at the write position (circular: wraps at the ring's end)
      for (j = 0; j < numSamples; j++) {
         pRow[((uint32_t) writeIdx + j) & delayMask] = pInLocal[i * channelStepIn + j * sampleStepIn];
      }

      // The gain ramps from the last frame's gain (start) to this frame's gain: start + (gain - start) * (j + 1) / N
      dataType start = pGainStartLocal[i];
      dataType step  = pGainLocal[i] - start;

      // Read the delayed samples, delaySize behind the write position, and apply the ramped gain
      uint32_t readIdx = (uint32_t) (writeIdx - (int32_t) pKerPrivArgs->delaySize[i]);
      for (j = 0; j < numSamples; j++) {
         dataType ramp = (dataType) ((double) (j + 1U) / (double) numSamples);
         dataType gain = start + (step * ramp);
         pOutLocal[i * channelStepOut + j * sampleStepOut] = pRow[(readIdx + j) & delayMask] * gain;
      }

      // The gain of the frame's last sample starts the next frame's ramp
      pGainStartLocal[i] = start + step;

      // Linear Delay: the newest maxDelay samples become the history at the start of the row
      if (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR) {
         for (j = 0; j < (uint32_t) maxDelay; j++) {
            pRow[j] = pRow[numSamples + j];
         }
      }
   }

   // Circular Delay: the write position moves on by one frame (linear: it stays at maxDelay)
   if (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) {
      pKerPrivArgs->writeIdx = (int32_t) (((uint32_t) writeIdx + numSamples) & delayMask);
   }

   return status;
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pGain,
                                                                   void *restrict pGainStart,
                                                                   void *restrict pDelay,
                                                                   void *restrict pOut,
                                                                   void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pGain,
                                                                    void *restrict pGainStart,
                                                                    void *restrict pDelay,
                                                                    void *restrict pOut,
                                                                    void *restrict pScratch);
