// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayMixer_priv.h"
#include <cstdint>

/* One kernel for both data formats: they differ only in how a sample is addressed. */
template <typename dataType, uint32_t MODE, bool INTERLEAVED>
static AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_core_cn(AUDIOLIB_kernelHandle handle,
                                                                void *restrict        pIn,
                                                                void *restrict        pDelay,
                                                                void *restrict        pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pOutLocal   = (dataType *) pOut;
   dataType *restrict pDelayLocal = (dataType *) pDelay;

   uint32_t numSamples          = pKerPrivArgs->numSamples;
   uint32_t inChannels          = pKerPrivArgs->inChannels;
   uint32_t outChannels         = pKerPrivArgs->outChannels;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   uint32_t delayMask           = pKerPrivArgs->delayMask;

   // Element step between channels and between samples of the input and output buffers
   const int32_t chStepIn    = INTERLEAVED ? 1 : pKerPrivArgs->strideInElements;
   const int32_t sampStepIn  = INTERLEAVED ? pKerPrivArgs->strideInElements : 1;
   const int32_t chStepOut   = INTERLEAVED ? 1 : pKerPrivArgs->strideOutElements;
   const int32_t sampStepOut = INTERLEAVED ? pKerPrivArgs->strideOutElements : 1;

   uint32_t i, j, m;
   int32_t  k;
   uint32_t tapOldIdx, tapNewIdx, p;
   dataType sample, tapNew, tapOld;

   // Copy data from pIn buffer to pDelay buffer at writeIdx
   for (i = 0; i < inChannels; i++) {
      for (j = 0; j < numSamples; j++) {
         pDelayLocal[i * strideDelayElements + (((uint32_t) writeIdx + j) & delayMask)] =
             pInLocal[i * chStepIn + j * sampStepIn];
      }
   }

   bool     fading           = (pKerPrivArgs->fadingDone == 0U);
   dataType oneMinusCoeff    = (dataType) 1.0 - (dataType) pKerPrivArgs->coeffDelay;
   dataType oneMinusCoeffGn  = (dataType) 1.0 - (dataType) pKerPrivArgs->coeffGain;
   dataType startWeight      = (dataType) pKerPrivArgs->oldWeight;
   dataType oldWeight        = startWeight;
   dataType gain, targetTimesCoeffGn;

   // Mix: out[m] = sum over i of gain * (new + w * (old - new)) of the path's delayed input
   for (m = 0; m < outChannels; m++) {
      for (i = 0; i < inChannels; i++) {
         // The first path of an output stores its result, the others add to it (no zero fill)
         const bool firstPath = (i == 0U);
         p         = (uint32_t) AUDIOLIB_smoothedDelayMixer_pathIdx((int32_t) m, (int32_t) inChannels, (int32_t) i);
         tapOldIdx = (uint32_t) (writeIdx - pKerPrivArgs->prevDelay[p]);
         tapNewIdx = (uint32_t) (writeIdx - pKerPrivArgs->currentDelay[p]);

         gain               = (dataType) pKerPrivArgs->currentGain[p];
         targetTimesCoeffGn = (dataType) pKerPrivArgs->targetGain[p] * (dataType) pKerPrivArgs->coeffGain;

         // Every path runs the same weight sequence from the frame's start weight
         oldWeight = startWeight;
         for (j = 0; j < numSamples; j++) {
            gain   = gain * oneMinusCoeffGn + targetTimesCoeffGn;
            tapNew = pDelayLocal[i * strideDelayElements + ((tapNewIdx + j) & delayMask)];
            sample = tapNew;
            if (fading) {
               oldWeight = oldWeight * oneMinusCoeff;
               tapOld    = pDelayLocal[i * strideDelayElements + ((tapOldIdx + j) & delayMask)];
               sample    = tapNew + oldWeight * (tapOld - tapNew);
            }
            if (firstPath) {
               pOutLocal[m * chStepOut + j * sampStepOut] = gain * sample;
            }
            else {
               pOutLocal[m * chStepOut + j * sampStepOut] += gain * sample;
            }
         }
         pKerPrivArgs->currentGain[p] = AUDIOLIB_smoothedDelayMixer_gainSettle((double) gain, pKerPrivArgs->targetGain[p]);
      }
   }

   // Frame end: the fade ends once the old taps' weight has fallen to the threshold
   if (fading && (oldWeight <= (dataType) AUDIOLIB_SMOOTHEDDELAYMIXER_FADE_DONE_THRESHOLD)) {
      // A target delay set() during the fade (targetPending, from set()) starts the next fade; else steady
      if (pKerPrivArgs->targetPending != 0U) {
         for (p = 0; p < inChannels * outChannels; p++) {
            pKerPrivArgs->prevDelay[p]    = pKerPrivArgs->currentDelay[p];
            pKerPrivArgs->currentDelay[p] = pKerPrivArgs->targetDelay[p];
         }
         pKerPrivArgs->targetPending = 0U;
         oldWeight                   = (dataType) 1.0f;
      }
      else {
         oldWeight                = (dataType) 0.0f;
         pKerPrivArgs->fadingDone = 1U;
      }
   }
   pKerPrivArgs->oldWeight = (double) oldWeight;

   // Linear Delay Implementation
   if (MODE == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
      // Left Shift the delay rows by numSamples: the last maxDelay samples become the history
      for (i = 0; i < inChannels; i++) {
         for (k = 0; k < maxDelay; k++) {
            pDelayLocal[i * strideDelayElements + k] = pDelayLocal[i * strideDelayElements + numSamples + k];
         }
      }
   }
   // Circular Delay Implementation
   else {
      pKerPrivArgs->writeIdx = (int32_t) (((uint32_t) writeIdx + numSamples) & delayMask);
   }

   return status;
}

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_exec_cn(AUDIOLIB_kernelHandle handle,
                                                               void *restrict        pIn,
                                                               void *restrict        pDelay,
                                                               void *restrict        pOut,
                                                               void *restrict        pScratch)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_smoothedDelayMixer_interleave_exec_cn");

   (void) pScratch; /* the natural C kernel needs no scratch */

   return AUDIOLIB_smoothedDelayMixer_exec_core_cn<dataType, MODE, true>(handle, pIn, pDelay, pOut);
}

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn(AUDIOLIB_kernelHandle handle,
                                                    void *restrict        pIn,
                                                    void *restrict        pDelay,
                                                    void *restrict        pOut,
                                                    void *restrict        pScratch)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_smoothedDelayMixer_exec_cn");

   (void) pScratch; /* the natural C kernel needs no scratch */

   return AUDIOLIB_smoothedDelayMixer_exec_core_cn<dataType, MODE, false>(handle, pIn, pDelay, pOut);
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);
