// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayMixer_priv.h"
#include <cfloat> // FLT_MAX
#include <cmath>
#include <cstring> // memset, memcpy: cl7x does not pull these in through <cmath>

int32_t AUDIOLIB_smoothedDelayMixer_getHandleSize(AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   (void) pKerInitArgs; /* the handle has a fixed size; the delay rows are in the caller's pDelay */

   int32_t privBufSize = (int32_t) sizeof(AUDIOLIB_smoothedDelayMixer_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_init_checkParams(AUDIOLIB_kernelHandle                       handle,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                             const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_init_checkParams \n");

   if ((handle == NULL) || (bufParamsIn == NULL) || (bufParamsDelay == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      if (((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) ||
          (bufParamsIn->data_type != bufParamsOut->data_type) ||
          (bufParamsDelay->data_type != bufParamsOut->data_type)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if ((pKerInitArgs->mode != AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) &&
               (pKerInitArgs->mode != AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR)) {
         status = AUDIOLIB_ERR_NOT_IMPLEMENTED;
      }
      else if (pKerInitArgs->interleave > AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if (pKerInitArgs->samplingRate <= 0) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if (pKerInitArgs->maxDelay > (uint32_t) AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   uint32_t inChannels  = 0U;
   uint32_t outChannels = 0U;
   uint32_t numSamples  = 0U;
   if (status == AUDIOLIB_SUCCESS) {
      /* Channels = dim_x when interleaved, else dim_y. Guards the fixed-size per-path arrays. */
      const bool interleaved = (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
      inChannels             = interleaved ? bufParamsIn->dim_x : bufParamsIn->dim_y;
      outChannels            = interleaved ? bufParamsOut->dim_x : bufParamsOut->dim_y;
      numSamples             = interleaved ? bufParamsIn->dim_y : bufParamsIn->dim_x;
      const uint32_t outSamples = interleaved ? bufParamsOut->dim_y : bufParamsOut->dim_x;
      if ((inChannels == 0U) || (inChannels > AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS) ||
          (outChannels == 0U) || (outChannels > AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS) ||
          (numSamples == 0U) || (outSamples != numSamples)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* Delay buffer: one row per input channel, of the stride the delay mode needs (see the header). */
      const uint64_t elemSize    = (uint64_t) AUDIOLIB_sizeof(bufParamsDelay->data_type);
      const uint64_t strideElems = (uint64_t) bufParamsDelay->stride_y / elemSize;
      const uint64_t maxDelay    = (uint64_t) pKerInitArgs->maxDelay;
      if ((bufParamsDelay->dim_y < inChannels) || (((uint64_t) bufParamsDelay->stride_y % elemSize) != 0U)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if (pKerInitArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
         /* Linear: [history of maxDelay | frame of numSamples] */
         if (strideElems < (maxDelay + (uint64_t) numSamples)) {
            status = AUDIOLIB_ERR_INVALID_DIMENSION;
         }
      }
      else {
         /* Circular: a power-of-two ring of at least 512 bytes holding the history and the frame. */
         if ((strideElems < (uint64_t) AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS) ||
             ((strideElems & (strideElems - 1U)) != 0U) || (strideElems < (maxDelay + (uint64_t) numSamples))) {
            status = AUDIOLIB_ERR_INVALID_DIMENSION;
         }
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayMixer_init_checkParams: %d\n", status);

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                             const void *restrict  pIn,
                                                             const void *restrict  pDelay,
                                                             const void *restrict  pOut,
                                                             const void *restrict  pScratch)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_exec_checkParams \n");

   if ((handle == NULL) || (pIn == NULL) || (pDelay == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      /* Circular: the optimized kernels wrap inside a block aligned to its size, so every ring
       * (one row of strideDelayElements) must start at a multiple of its size. */
      const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (const AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;
      const uintptr_t ringBytes = (uintptr_t) pKerPrivArgs->strideDelayElements * (uintptr_t) pKerPrivArgs->elemSize;
      /* Only the optimized kernel has a scratch; the natural C kernel accepts NULL. */
      if ((pKerPrivArgs->scratchSize > 0U) && (pScratch == NULL)) {
         status = AUDIOLIB_ERR_NULL_POINTER;
      }
      else if ((pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) &&
               (((uintptr_t) pDelay & (ringBytes - 1U)) != 0U)) {
         status = AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES;
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

/* Optimized kernel: scratch layout, then the execute function and the SE/SA templates. */
static AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_initOptimized(AUDIOLIB_kernelHandle                       handle,
                                                                 const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                                                 const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                                                 const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                                                 const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   /* Scratch: the fade weight table (numSamples rounded up to a quad of vectors),
      one tap row, then (interleaved) one output staging row per output channel, rounded up to whole
      vectors of rows as the transposed output read covers whole blocks of lanes, then the ping row (the
      second row of the ping-pong accumulate). */
   const bool     interleaved = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
   const uint64_t numSamples  = (uint64_t) pKerPrivArgs->numSamples;
   // Lanes from the element type, not VEC_BYTES / elemSize: the ceilingDiv divisors below are never 0
   const uint64_t lanes       = (pKerPrivArgs->elemSize == (uint32_t) sizeof(double))
                                    ? (uint64_t) AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F64
                                    : (uint64_t) AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F32;
   const uint64_t weightElems = AUDIOLIB_ceilingDiv(numSamples, 4U * lanes) * 4U * lanes;
   const uint64_t tapElems    = AUDIOLIB_ceilingDiv(numSamples, lanes) * lanes;
   const uint64_t outRows =
       interleaved ? (AUDIOLIB_ceilingDiv((uint64_t) pKerPrivArgs->outChannels, lanes) * lanes) : 0U;
   const uint64_t scratchBytes =
       (weightElems + tapElems + (outRows * numSamples) + tapElems) * (uint64_t) pKerPrivArgs->elemSize;

   if (scratchBytes > (uint64_t) INT32_MAX) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }
   else {
      pKerPrivArgs->weightElems = (int32_t) weightElems;
      pKerPrivArgs->tapElems    = (int32_t) tapElems;
      pKerPrivArgs->outRows     = (int32_t) outRows;
      pKerPrivArgs->scratchSize = (uint32_t) scratchBytes;

      const bool circular = (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR);
      if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
         if (interleaved) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
            status = AUDIOLIB_smoothedDelayMixer_interleave_init_ci<float>(handle, bufParamsIn, bufParamsDelay,
                                                                           bufParamsOut, pKerInitArgs);
         }
         else {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
            status = AUDIOLIB_smoothedDelayMixer_init_ci<float>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                                pKerInitArgs);
         }
      }
      else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
         if (interleaved) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
            status = AUDIOLIB_smoothedDelayMixer_interleave_init_ci<double>(handle, bufParamsIn, bufParamsDelay,
                                                                            bufParamsOut, pKerInitArgs);
         }
         else {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
            status = AUDIOLIB_smoothedDelayMixer_init_ci<double>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                                 pKerInitArgs);
         }
      }
      else {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_init(AUDIOLIB_kernelHandle                       handle,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsIn,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsDelay,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsOut,
                                                 const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_init \n");

   if ((pKerPrivArgs == NULL) || (bufParamsIn == NULL) || (bufParamsDelay == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* No fade running, delay 0 and gain 0 on every path: all zero bit patterns. */
      memset(pKerPrivArgs, 0, sizeof(AUDIOLIB_smoothedDelayMixer_PrivArgs));

      pKerPrivArgs->mode                = pKerInitArgs->mode;
      pKerPrivArgs->interleave          = pKerInitArgs->interleave;
      pKerPrivArgs->samplingRate        = pKerInitArgs->samplingRate;
      pKerPrivArgs->maxDelay            = (int32_t) pKerInitArgs->maxDelay;
      pKerPrivArgs->delayBuffSize       = bufParamsDelay->stride_y / AUDIOLIB_sizeof(bufParamsDelay->data_type);
      pKerPrivArgs->strideInElements    = bufParamsIn->stride_y / AUDIOLIB_sizeof(bufParamsIn->data_type);
      pKerPrivArgs->strideOutElements   = bufParamsOut->stride_y / AUDIOLIB_sizeof(bufParamsOut->data_type);
      pKerPrivArgs->strideDelayElements = bufParamsDelay->stride_y / AUDIOLIB_sizeof(bufParamsDelay->data_type);
      pKerPrivArgs->elemSize            = (uint32_t) AUDIOLIB_sizeof(bufParamsIn->data_type);
      pKerPrivArgs->coeffDelay          = 1.0;
      pKerPrivArgs->coeffGain           = 1.0;
      pKerPrivArgs->fadingDone          = 1U;
      pKerPrivArgs->targetPending       = 0U;

      if (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_y;
         pKerPrivArgs->inChannels  = bufParamsIn->dim_x;
         pKerPrivArgs->outChannels = bufParamsOut->dim_x;
      }
      else {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_x;
         pKerPrivArgs->inChannels  = bufParamsIn->dim_y;
         pKerPrivArgs->outChannels = bufParamsOut->dim_y;
      }

      /* Bound the channels against the fixed-size per-path arrays before indexing them. */
      if ((pKerPrivArgs->inChannels > AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS) ||
          (pKerPrivArgs->outChannels > AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* Delay rows: linear [history of maxDelay | frame], the frame at maxDelay, no wrap;
         circular rings of strideDelayElements, the frame starting at ring position 0. */
      if (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) {
         pKerPrivArgs->writeIdx  = 0;
         pKerPrivArgs->delayMask = (uint32_t) pKerPrivArgs->strideDelayElements - 1U;
      }
      else {
         pKerPrivArgs->writeIdx  = pKerPrivArgs->maxDelay;
         pKerPrivArgs->delayMask = ~0U;
      }

      /* The delay mode and the data format are fixed at init, so exec never tests them. */
      const bool circular = (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR);
      if (pKerInitArgs->funcStyle != AUDIOLIB_FUNCTION_NATC) {
         status = AUDIOLIB_smoothedDelayMixer_initOptimized(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                            pKerInitArgs);
      }
      else if (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
         }
         else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
         }
         else {
            status = AUDIOLIB_ERR_INVALID_TYPE;
         }
      }
      else {
         if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
         }
         else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
            pKerPrivArgs->execute =
                circular ? AUDIOLIB_smoothedDelayMixer_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>
                         : AUDIOLIB_smoothedDelayMixer_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>;
         }
         else {
            status = AUDIOLIB_ERR_INVALID_TYPE;
         }
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayMixer_init func status: %d\n", status);

   return status;
}

/* Optimized kernel: closed-form powers of c = 1 - k in double precision: per lane c^(l+1), and c^L, c^(4L), c^N.
   c is formed in the kernel's data type, as the natural C kernel does. */
static void AUDIOLIB_smoothedDelayMixer_closedFormPowers(const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                         double                                      coeff,
                                                         uint8_t                                    *pLanePow,
                                                         double                                     *pVecStep,
                                                         double                                     *pQuadStep,
                                                         double                                     *pFramePow)
{
   const bool     isDouble = (pKerPrivArgs->elemSize == (uint32_t) sizeof(double));
   const uint32_t lanes    = isDouble ? AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F64 : AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F32;
   const double   base    = isDouble ? (1.0 - coeff) : (double) (1.0f - (float) coeff);
   for (uint32_t lane = 0; lane < lanes; lane++) {
      const double lanePow = pow(base, (double) (lane + 1U));
      if (isDouble) {
         ((double *) pLanePow)[lane] = lanePow;
      }
      else {
         ((float *) pLanePow)[lane] = (float) lanePow;
      }
   }
   *pVecStep  = pow(base, (double) lanes);
   *pQuadStep = pow(base, 4.0 * (double) lanes);
   *pFramePow = pow(base, (double) pKerPrivArgs->numSamples);
}

/* One-pole coefficient, k = 1 - exp(-1 / (fs * tau)); tau = 0 gives k = 1 (switch in one sample).
   fs is checked here too, not only in init, so the divisor is visibly non-zero. */
static double AUDIOLIB_smoothedDelayMixer_onePoleCoeff(int32_t samplingRate, float timeMs)
{
   double coeff = 1.0;
   if ((timeMs > 0.0f) && (samplingRate > 0)) {
      coeff = 1.0 - exp(-1.0 / (((double) samplingRate * (double) timeMs) / 1000.0));
   }
   return coeff;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_set(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_smoothedDelayMixer_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if ((pKerSetArgs->delay == NULL) || (pKerSetArgs->gain == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (!((pKerSetArgs->smoothingTimeDelay >= 0.0f) && (pKerSetArgs->smoothingTimeDelay <= FLT_MAX)) ||
            !((pKerSetArgs->smoothingTimeGain >= 0.0f) && (pKerSetArgs->smoothingTimeGain <= FLT_MAX))) {
      /* Negated comparison so that NaN is rejected too; +inf would give k = 0, a fade that never ends. */
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      /* Nothing to do here */
   }

   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   /* The per-path arrays hold MAX_NUM_PATHS entries; init() bounds the channels, checked again
      here so that every loop below is bounded. */
   if ((status == AUDIOLIB_SUCCESS) &&
       ((pKerPrivArgs->inChannels > (uint32_t) AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS) ||
        (pKerPrivArgs->outChannels > (uint32_t) AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS))) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }

   const uint32_t numPaths = (status == AUDIOLIB_SUCCESS) ? (pKerPrivArgs->inChannels * pKerPrivArgs->outChannels) : 0U;

   if (status == AUDIOLIB_SUCCESS) {
      for (uint32_t p = 0; (p < numPaths) && (status == AUDIOLIB_SUCCESS); p++) {
         /* Delays are sample counts in [0, maxDelay]; anything longer is rejected, not clamped. */
         if (pKerSetArgs->delay[p] > (uint32_t) pKerPrivArgs->maxDelay) {
            status = AUDIOLIB_ERR_INVALID_VALUE;
         }
         if (!(fabsf(pKerSetArgs->gain[p]) <= FLT_MAX)) {
            status = AUDIOLIB_ERR_INVALID_VALUE;
         }
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      memcpy(&pKerPrivArgs->setArgs, pKerSetArgs, sizeof(AUDIOLIB_smoothedDelayMixer_SetArgs));

      pKerPrivArgs->coeffDelay =
          AUDIOLIB_smoothedDelayMixer_onePoleCoeff(pKerPrivArgs->samplingRate, pKerSetArgs->smoothingTimeDelay);
      pKerPrivArgs->coeffGain =
          AUDIOLIB_smoothedDelayMixer_onePoleCoeff(pKerPrivArgs->samplingRate, pKerSetArgs->smoothingTimeGain);

      AUDIOLIB_smoothedDelayMixer_closedFormPowers(pKerPrivArgs, pKerPrivArgs->coeffDelay, pKerPrivArgs->fadeLanePow,
                                                   &pKerPrivArgs->fadeVecStep, &pKerPrivArgs->fadeQuadStep,
                                                   &pKerPrivArgs->fadeFramePow);
      AUDIOLIB_smoothedDelayMixer_closedFormPowers(pKerPrivArgs, pKerPrivArgs->coeffGain, pKerPrivArgs->gainLanePow,
                                                   &pKerPrivArgs->gainVecStep, &pKerPrivArgs->gainQuadStep,
                                                   &pKerPrivArgs->gainFramePow);

      // The gains move from the running gains; smoothingTimeGain 0 applies the target gains at once.
      for (uint32_t p = 0; p < numPaths; p++) {
         pKerPrivArgs->targetGain[p] = (double) pKerSetArgs->gain[p];
         if (pKerSetArgs->smoothingTimeGain <= 0.0f) {
            pKerPrivArgs->currentGain[p] = (double) pKerSetArgs->gain[p];
         }
      }

      // The fade starts from the running delays; smoothingTimeDelay 0 applies the target delays at once.
      for (uint32_t p = 0; p < numPaths; p++) {
         pKerPrivArgs->targetDelay[p] = (int32_t) pKerSetArgs->delay[p];
         if (pKerSetArgs->smoothingTimeDelay <= 0.0f) {
            pKerPrivArgs->prevDelay[p]    = (int32_t) pKerSetArgs->delay[p];
            pKerPrivArgs->currentDelay[p] = (int32_t) pKerSetArgs->delay[p];
         }
      }
      // A path off its target delay: starts the shared fade (no fade running) or is pending (fade running)
      bool changed = false;
      for (uint32_t p = 0; p < numPaths; p++) {
         changed = changed || (pKerPrivArgs->targetDelay[p] != pKerPrivArgs->currentDelay[p]);
      }
      pKerPrivArgs->targetPending = 0U;

      if (pKerSetArgs->smoothingTimeDelay <= 0.0f) {
         pKerPrivArgs->oldWeight  = 0.0;
         pKerPrivArgs->fadingDone = 1U;
      }
      else if (pKerPrivArgs->fadingDone != 0U) {
         // No fade running: the shared fade starts from the next frame
         if (changed) {
            for (uint32_t p = 0; p < numPaths; p++) {
               pKerPrivArgs->prevDelay[p]    = pKerPrivArgs->currentDelay[p];
               pKerPrivArgs->currentDelay[p] = pKerPrivArgs->targetDelay[p];
            }
            pKerPrivArgs->oldWeight  = 1.0;
            pKerPrivArgs->fadingDone = 0U;
         }
      }
      else {
         /* A fade runs: the new target waits, its fade starts in exec when the running one ends */
         pKerPrivArgs->targetPending = changed ? 1U : 0U;
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_get(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_smoothedDelayMixer_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_smoothedDelayMixer_SetArgs));
   }

   return status;
}

int32_t AUDIOLIB_smoothedDelayMixer_getScratchSize(AUDIOLIB_kernelHandle handle)
{
   int32_t scratchSize = -1;

   if (handle != NULL) {
      const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (const AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;
      scratchSize = (int32_t) pKerPrivArgs->scratchSize; /* 0 for the natural C kernel */
   }
   return scratchSize;
}

AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_exec(AUDIOLIB_kernelHandle handle,
                                 void *restrict        pIn,
                                 void *restrict        pDelay,
                                 void *restrict        pOut,
                                 void *restrict        pScratch)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_exec \n");

   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pDelay, pOut, pScratch);

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayMixer_exec function with return status: %d\n", status);

   return status;
}
