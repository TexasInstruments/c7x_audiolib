// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayNChannel_priv.h"
#include <cstdint>

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pDelay,
                                                                  void *restrict pOut,
                                                                  void *restrict pScratch)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn");

   (void) pScratch; /* the natural C kernel needs no scratch */

   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pOutLocal   = (dataType *) pOut;
   dataType *restrict pDelayLocal = (dataType *) pDelay;

   uint32_t numSamples          = pKerPrivArgs->numSamples;
   uint32_t numChannels         = pKerPrivArgs->numChannels;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   uint32_t delayMask           = pKerPrivArgs->delayMask;

   uint32_t i, j;
   int32_t  k;
   uint32_t tapOldIdx, tapNewIdx;
   dataType sample, tapNew, tapOld;

   // Copy data from pIn buffer to pDelay buffer at writeIdx
   for (i = 0; i < numChannels; i++) {
      for (j = 0; j < numSamples; j++) {
         pDelayLocal[i * strideDelayElements + (((uint32_t) writeIdx + j) & delayMask)] =
             pInLocal[j * strideInElements + i];
      }
   }

   bool     fading        = (pKerPrivArgs->fadingDone == 0U);
   dataType oneMinusCoeff = (dataType) 1.0 - (dataType) pKerPrivArgs->coeff;
   dataType startWeight   = (dataType) pKerPrivArgs->oldWeight;
   dataType oldWeight     = startWeight;

   // Copy data from pDelay buffer to pOut buffer: while fading out = new + w * (old - new)
   for (i = 0; i < numChannels; i++) {
      tapOldIdx = (uint32_t) (writeIdx - pKerPrivArgs->prevDelay[i]);
      tapNewIdx = (uint32_t) (writeIdx - pKerPrivArgs->currentDelay[i]);

      // Every channel runs the same weight sequence from the frame's start weight
      oldWeight = startWeight;
      for (j = 0; j < numSamples; j++) {
         tapNew = pDelayLocal[i * strideDelayElements + ((tapNewIdx + j) & delayMask)];
         sample = tapNew;
         if (fading) {
            oldWeight = oldWeight * oneMinusCoeff;
            tapOld    = pDelayLocal[i * strideDelayElements + ((tapOldIdx + j) & delayMask)];
            sample    = tapNew + oldWeight * (tapOld - tapNew);
         }
         pOutLocal[j * strideOutElements + i] = sample;
      }
   }

   // Frame end: the fade ends once the old taps' weight has fallen to the threshold
   if (fading && (oldWeight <= (dataType) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_DONE_THRESHOLD)) {
      // A target delay set() during the fade (targetPending, from set()) starts the next fade; else steady
      if (pKerPrivArgs->targetPending != 0U) {
         for (i = 0; i < numChannels; i++) {
            pKerPrivArgs->prevDelay[i]    = pKerPrivArgs->currentDelay[i];
            pKerPrivArgs->currentDelay[i] = pKerPrivArgs->targetDelay[i];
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
   if (MODE == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
      // Left Shift the delay rows by numSamples: the last maxDelay samples become the history
      for (i = 0; i < numChannels; i++) {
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

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn(AUDIOLIB_kernelHandle handle,
                                                       void *restrict pIn,
                                                       void *restrict pDelay,
                                                       void *restrict pOut,
                                                       void *restrict pScratch)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_smoothedDelayNChannel_exec_cn");

   (void) pScratch; /* the natural C kernel needs no scratch */

   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pOutLocal   = (dataType *) pOut;
   dataType *restrict pDelayLocal = (dataType *) pDelay;

   uint32_t numSamples          = pKerPrivArgs->numSamples;
   uint32_t numChannels         = pKerPrivArgs->numChannels;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   uint32_t delayMask           = pKerPrivArgs->delayMask;

   uint32_t i, j;
   int32_t  k;
   uint32_t tapOldIdx, tapNewIdx;
   dataType sample, tapNew, tapOld;

   // Copy data from pIn buffer to pDelay buffer at writeIdx
   for (i = 0; i < numChannels; i++) {
      for (j = 0; j < numSamples; j++) {
         pDelayLocal[i * strideDelayElements + (((uint32_t) writeIdx + j) & delayMask)] =
             pInLocal[i * strideInElements + j];
      }
   }

   bool     fading        = (pKerPrivArgs->fadingDone == 0U);
   dataType oneMinusCoeff = (dataType) 1.0 - (dataType) pKerPrivArgs->coeff;
   dataType startWeight   = (dataType) pKerPrivArgs->oldWeight;
   dataType oldWeight     = startWeight;

   // Copy data from pDelay buffer to pOut buffer: while fading out = new + w * (old - new)
   for (i = 0; i < numChannels; i++) {
      tapOldIdx = (uint32_t) (writeIdx - pKerPrivArgs->prevDelay[i]);
      tapNewIdx = (uint32_t) (writeIdx - pKerPrivArgs->currentDelay[i]);

      // Every channel runs the same weight sequence from the frame's start weight
      oldWeight = startWeight;
      for (j = 0; j < numSamples; j++) {
         tapNew = pDelayLocal[i * strideDelayElements + ((tapNewIdx + j) & delayMask)];
         sample = tapNew;
         if (fading) {
            oldWeight = oldWeight * oneMinusCoeff;
            tapOld    = pDelayLocal[i * strideDelayElements + ((tapOldIdx + j) & delayMask)];
            sample    = tapNew + oldWeight * (tapOld - tapNew);
         }
         pOutLocal[i * strideOutElements + j] = sample;
      }
   }

   // Frame end: the fade ends once the old taps' weight has fallen to the threshold
   if (fading && (oldWeight <= (dataType) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_DONE_THRESHOLD)) {
      // A target delay set() during the fade (targetPending, from set()) starts the next fade; else steady
      if (pKerPrivArgs->targetPending != 0U) {
         for (i = 0; i < numChannels; i++) {
            pKerPrivArgs->prevDelay[i]    = pKerPrivArgs->currentDelay[i];
            pKerPrivArgs->currentDelay[i] = pKerPrivArgs->targetDelay[i];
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
   if (MODE == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
      // Left Shift the delay rows by numSamples: the last maxDelay samples become the history
      for (i = 0; i < numChannels; i++) {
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

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);
