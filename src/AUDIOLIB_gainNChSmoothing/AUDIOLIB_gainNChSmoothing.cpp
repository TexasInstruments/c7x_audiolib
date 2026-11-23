// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_gainNChSmoothing_priv.h"
#include <cmath>
#include <cstring>

// SMOOTH: samples until the slowest channel is within tolerance of its target.
// The gap shrinks by smoothingCoeff per sample: n = ceil(log(tol / gap) / log(coeff)).
static uint32_t AUDIOLIB_gainNChSmoothing_smoothFadeSamples(const AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs)
{
   const double coeff      = (double) pKerPrivArgs->smoothingCoeff;
   uint32_t     maxSamples = 0U;

   for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
      float    targetGain = pKerPrivArgs->targetGain[ch];
      float    tol     = AUDIOLIB_GAINNCHSMOOTHING_GAIN_ATOL + AUDIOLIB_GAINNCHSMOOTHING_GAIN_RTOL * fabsf(targetGain);
      float    gap     = fabsf(targetGain - pKerPrivArgs->currentGain[ch]);
      uint32_t samples = 0U;

      if ((gap <= tol) || (coeff <= 0.0)) {
         samples = 0U;
      }
      else if (coeff >= 1.0) {
         // A time constant this long rounds the coefficient to 1: the gap never shrinks
         samples = (uint32_t) INT32_MAX;
      }
      else {
         double samplesD = ceil(log((double) tol / (double) gap) / log(coeff));
         samples         = (samplesD >= (double) INT32_MAX) ? (uint32_t) INT32_MAX : (uint32_t) samplesD;
      }
      maxSamples = (samples > maxSamples) ? samples : maxSamples;
   }

   return maxSamples;
}

// Every channel is on (or within tolerance of) its target: set it exactly
static inline void AUDIOLIB_gainNChSmoothing_snapToTarget(AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs)
{
   const uint32_t numChannels        = pKerPrivArgs->numChannels;
   const float *restrict pTargetGain = pKerPrivArgs->targetGain;
   float *restrict pCurrentGain      = pKerPrivArgs->currentGain;

#pragma MUST_ITERATE(1, AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS, 1)
   for (uint32_t ch = 0; ch < numChannels; ch++) {
      pCurrentGain[ch] = pTargetGain[ch];
   }
}

int32_t AUDIOLIB_gainNChSmoothing_getHandleSize(AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs)
{
   int32_t privBufSize = sizeof(AUDIOLIB_gainNChSmoothing_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothing_init_checkParams(AUDIOLIB_kernelHandle                     handle,
                                           const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                           const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                           const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_gainNChSmoothing_init_checkParams \n");

   if ((handle == NULL) || (bufParamsIn == NULL) || (bufParamsOut == NULL) || (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      uint32_t numChannels = (pKerInitArgs->isInterleaved != 0U) ? bufParamsIn->dim_x : bufParamsIn->dim_y;

      if (bufParamsIn->data_type != AUDIOLIB_FLOAT32) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (bufParamsIn->data_type != bufParamsOut->data_type) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if ((bufParamsIn->dim_x != bufParamsOut->dim_x) || (bufParamsIn->dim_y != bufParamsOut->dim_y)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((numChannels == 0U) || (numChannels > AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if (pKerInitArgs->samplingRate <= 0.0f) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if (pKerInitArgs->isInterleaved > 1U) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                           const void *restrict pIn,
                                                           const void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_gainNChSmoothing_exec_checkParams \n");

   if ((handle == NULL) || (pIn == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      status = AUDIOLIB_SUCCESS;
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_set(AUDIOLIB_kernelHandle              handle,
                                              AUDIOLIB_gainNChSmoothing_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_gainNChSmoothing_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs->gain == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs->fadeType > AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_MAX) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else if (!(pKerSetArgs->fadeTime >= 0.0f)) {
      // Also rejects NaN
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      /* Nothing to do here */
   }

   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;

   uint32_t totalFadeSamples = 0U;

   if (status == AUDIOLIB_SUCCESS) {
      // Fade length in samples; also bounds the SMOOTH time constant
      float fadeSamplesF = (pKerSetArgs->fadeTime / 1000.0f) * pKerPrivArgs->samplingRate;
      if (fadeSamplesF >= (float) INT32_MAX) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         totalFadeSamples = (uint32_t) fadeSamplesF;
      }
   }

   if ((status == AUDIOLIB_SUCCESS) && (pKerSetArgs->fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SYMMETRIC)) {
      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         if (pKerSetArgs->gain[ch] < 0.0f) {
            status = AUDIOLIB_ERR_INVALID_VALUE;
         }
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      memcpy(&pKerPrivArgs->setArgs, pKerSetArgs, sizeof(AUDIOLIB_gainNChSmoothing_SetArgs));

      // SMOOTH coefficient exp(-1 / (fs * tau)); 0 when fadeTime is 0
      float smoothingCoeff = 0.0f;
      if (pKerSetArgs->fadeTime > 0.0f) {
         const double tauSamples = (double) pKerPrivArgs->samplingRate * (double) pKerSetArgs->fadeTime / 1000.0;
         smoothingCoeff          = (float) (exp(-1.0 / tauSamples));
      }
      pKerPrivArgs->smoothingCoeff = smoothingCoeff;

      const float gainAtol = AUDIOLIB_GAINNCHSMOOTHING_GAIN_ATOL;
      const float gainRtol = AUDIOLIB_GAINNCHSMOOTHING_GAIN_RTOL;

      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         float targetGain = pKerSetArgs->gain[ch];

         if (pKerSetArgs->fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH) {
            pKerPrivArgs->targetGain[ch]           = targetGain;
            pKerPrivArgs->gainStep[ch]             = 1.0f;
            pKerPrivArgs->remainingFadeSamples[ch] = 0;
            // fadeTime 0: apply the target at once
            if (smoothingCoeff == 0.0f) {
               pKerPrivArgs->currentGain[ch] = targetGain;
            }
            continue;
         }

         // Same target as before: keep the running fade
         float       prevTarget = pKerPrivArgs->targetGain[ch];
         const float prevTol    = gainAtol + gainRtol * fabsf(prevTarget);
         const bool  isChanged  = !(fabsf(targetGain - prevTarget) <= prevTol);

         if ((!isChanged) && (pKerPrivArgs->remainingFadeSamples[ch] > 0)) {
            continue;
         }

         // New target, or not on the target yet: start a fade from the current gain
         float       curGain   = pKerPrivArgs->currentGain[ch];
         const float targetTol = gainAtol + gainRtol * fabsf(targetGain);
         const bool  offTarget = !(fabsf(targetGain - curGain) <= targetTol);

         if ((isChanged || offTarget) && (totalFadeSamples > 0U)) {
            float fromGain = fmaxf(pKerPrivArgs->currentGain[ch], AUDIOLIB_GAINNCHSMOOTHING_GAIN_FLOOR);
            float ratio    = fmaxf(targetGain, AUDIOLIB_GAINNCHSMOOTHING_GAIN_FLOOR) / fromGain;

            pKerPrivArgs->currentGain[ch]          = fromGain;
            pKerPrivArgs->gainStep[ch]             = (float) pow((double) ratio, 1.0 / (double) totalFadeSamples);
            pKerPrivArgs->remainingFadeSamples[ch] = (int32_t) totalFadeSamples;
         }
         else {
            pKerPrivArgs->currentGain[ch]          = targetGain;
            pKerPrivArgs->gainStep[ch]             = 1.0f;
            pKerPrivArgs->remainingFadeSamples[ch] = 0;
         }
         pKerPrivArgs->targetGain[ch] = targetGain;
      }

      // Converged once the slowest channel has no fade samples left
      uint32_t maxRemaining = 0U;
      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         uint32_t remaining = (uint32_t) pKerPrivArgs->remainingFadeSamples[ch];
         maxRemaining       = (remaining > maxRemaining) ? remaining : maxRemaining;
      }
      if (pKerSetArgs->fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH) {
         maxRemaining = AUDIOLIB_gainNChSmoothing_smoothFadeSamples(pKerPrivArgs);
      }
      pKerPrivArgs->maxRemainingFadeSamples = maxRemaining;
      if (maxRemaining == 0U) {
         AUDIOLIB_gainNChSmoothing_snapToTarget(pKerPrivArgs);
      }

      pFxnAUDIOLIB_gainNChSmoothing_exec rampFxn;
      pFxnAUDIOLIB_gainNChSmoothing_exec convergedFxn;

      if (pKerPrivArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
         // Natural C handles the constant-gain case itself
         rampFxn      = (pKerSetArgs->fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH)
                            ? AUDIOLIB_gainNChSmoothingSmooth_exec_cn<float>
                            : AUDIOLIB_gainNChSmoothingSymmetric_exec_cn<float>;
         convergedFxn = rampFxn;
      }
      else {
         status = AUDIOLIB_gainNChSmoothing_set_ci<float>(handle, pKerSetArgs->fadeType, &rampFxn, &convergedFxn);
      }

      pKerPrivArgs->execute[AUDIOLIB_GAINNCHSMOOTHING_EXEC_RAMP]      = rampFxn;
      pKerPrivArgs->execute[AUDIOLIB_GAINNCHSMOOTHING_EXEC_CONVERGED] = convergedFxn;
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_get(AUDIOLIB_kernelHandle              handle,
                                              AUDIOLIB_gainNChSmoothing_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if (handle == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_gainNChSmoothing_SetArgs));
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_init(AUDIOLIB_kernelHandle                     handle,
                                               AUDIOLIB_bufParams2D_t                   *bufParamsIn,
                                               AUDIOLIB_bufParams2D_t                   *bufParamsOut,
                                               const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_gainNChSmoothing_init \n");

   pKerPrivArgs->isInterleaved = pKerInitArgs->isInterleaved;
   pKerPrivArgs->samplingRate  = pKerInitArgs->samplingRate;
   pKerPrivArgs->funcStyle     = pKerInitArgs->funcStyle;

   pKerPrivArgs->numSamples  = (pKerInitArgs->isInterleaved != 0U) ? bufParamsIn->dim_y : bufParamsIn->dim_x;
   pKerPrivArgs->numChannels = (pKerInitArgs->isInterleaved != 0U) ? bufParamsIn->dim_x : bufParamsIn->dim_y;

   pKerPrivArgs->strideInElements  = bufParamsIn->stride_y / AUDIOLIB_sizeof(bufParamsIn->data_type);
   pKerPrivArgs->strideOutElements = bufParamsOut->stride_y / AUDIOLIB_sizeof(bufParamsOut->data_type);

   // Unity gain until set() is called; whole arrays, since the C7x code loads full vectors
   memset(&pKerPrivArgs->setArgs, 0, sizeof(AUDIOLIB_gainNChSmoothing_SetArgs));
   pKerPrivArgs->maxRemainingFadeSamples = 0U;
   pKerPrivArgs->smoothingCoeff          = 0.0f;
   for (uint32_t ch = 0; ch < AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS; ch++) {
      pKerPrivArgs->currentGain[ch]          = 1.0f;
      pKerPrivArgs->targetGain[ch]           = 1.0f;
      pKerPrivArgs->gainStep[ch]             = 1.0f;
      pKerPrivArgs->remainingFadeSamples[ch] = 0;
   }
   pFxnAUDIOLIB_gainNChSmoothing_exec execFxn;

   if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
      execFxn = AUDIOLIB_gainNChSmoothingSymmetric_exec_cn<float>;
   }
   else {
      execFxn = AUDIOLIB_gainNChSmoothingBypass_exec_ci<float>;
      status  = AUDIOLIB_gainNChSmoothing_init_ci<float>(handle, pKerInitArgs);
   }
   pKerPrivArgs->execute[AUDIOLIB_GAINNCHSMOOTHING_EXEC_RAMP]      = execFxn;
   pKerPrivArgs->execute[AUDIOLIB_GAINNCHSMOOTHING_EXEC_CONVERGED] = execFxn;

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothing_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_gainNChSmoothing_exec \n");

   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;

   const uint32_t converged = (uint32_t) (pKerPrivArgs->maxRemainingFadeSamples == 0U);

   status = pKerPrivArgs->execute[converged](handle, pIn, pOut);

   // One frame of the fade done; at the end every channel is set exactly to its target
   if (converged == 0U) {
      if (pKerPrivArgs->maxRemainingFadeSamples > pKerPrivArgs->numSamples) {
         pKerPrivArgs->maxRemainingFadeSamples -= pKerPrivArgs->numSamples;
      }
      else {
         pKerPrivArgs->maxRemainingFadeSamples = 0U;
         AUDIOLIB_gainNChSmoothing_snapToTarget(pKerPrivArgs);
      }
   }

   return status;
}
