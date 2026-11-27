// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayNChannel_priv.h"
#include <cfloat> // FLT_MAX
#include <cmath>
#include <cstring> // memset, memcpy: cl7x does not pull these in through <cmath>

int32_t AUDIOLIB_smoothedDelayNChannel_getHandleSize(AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs)
{
   (void) pKerInitArgs; /* the handle has a fixed size; the delay rows are in the caller's pDelay */

   int32_t privBufSize = (int32_t) sizeof(AUDIOLIB_smoothedDelayNChannel_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_init_checkParams(AUDIOLIB_kernelHandle                          handle,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_init_checkParams \n");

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
      else if ((pKerInitArgs->mode != AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) &&
               (pKerInitArgs->mode != AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR)) {
         status = AUDIOLIB_ERR_NOT_IMPLEMENTED;
      }
      else if (pKerInitArgs->interleave > AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if (pKerInitArgs->samplingRate <= 0) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if (pKerInitArgs->maxDelay > (uint32_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   uint32_t numChannels = 0U;
   uint32_t numSamples  = 0U;
   if (status == AUDIOLIB_SUCCESS) {
      /* Channels = dim_x when interleaved, else dim_y. Only a per-channel delay is applied, so the
       * output grid matches the input grid. Guards the fixed-size per-channel arrays. */
      const bool interleaved = (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
      numChannels            = interleaved ? bufParamsIn->dim_x : bufParamsIn->dim_y;
      numSamples             = interleaved ? bufParamsIn->dim_y : bufParamsIn->dim_x;
      if ((numChannels == 0U) || (numChannels > AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS) ||
          (numSamples == 0U)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((bufParamsIn->dim_x != bufParamsOut->dim_x) || (bufParamsIn->dim_y != bufParamsOut->dim_y)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else {
         /* Nothing to do here */
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* Delay buffer: one row per channel, of the stride the delay mode needs (see the header). */
      const uint64_t elemSize    = (uint64_t) AUDIOLIB_sizeof(bufParamsDelay->data_type);
      const uint64_t strideElems = (uint64_t) bufParamsDelay->stride_y / elemSize;
      const uint64_t maxDelay    = (uint64_t) pKerInitArgs->maxDelay;
      if ((bufParamsDelay->dim_y < numChannels) || (((uint64_t) bufParamsDelay->stride_y % elemSize) != 0U)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if (pKerInitArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
         /* Linear: [history of maxDelay | frame of numSamples] */
         if (strideElems < (maxDelay + (uint64_t) numSamples)) {
            status = AUDIOLIB_ERR_INVALID_DIMENSION;
         }
      }
      else {
         /* Circular: a power-of-two ring of at least 512 bytes holding the history and the frame. */
         if ((strideElems < (uint64_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_RING_MIN_ELEMS) ||
             ((strideElems & (strideElems - 1U)) != 0U) || (strideElems < (maxDelay + (uint64_t) numSamples))) {
            status = AUDIOLIB_ERR_INVALID_DIMENSION;
         }
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* The scratch size is reported as int32_t bytes: the weight table (numSamples rounded up to a
         quad of vectors) and, interleaved, the output staging rows, one row of numSamples per channel,
         numChannels rounded up to whole vectors (as delayNChannel). */
      const uint64_t elemSize    = (uint64_t) AUDIOLIB_sizeof(bufParamsIn->data_type);
      const uint64_t lanes       = (uint64_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES / elemSize;
      const uint64_t outRows     = AUDIOLIB_ceilingDiv((uint64_t) numChannels, lanes) * lanes;
      const uint64_t weightElems = AUDIOLIB_ceilingDiv((uint64_t) numSamples, 4U * lanes) * 4U * lanes;
      if (((weightElems + (outRows * (uint64_t) numSamples)) * elemSize) > (uint64_t) INT32_MAX) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayNChannel_init_checkParams: %d\n", status);

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                                const void *restrict pIn,
                                                                const void *restrict pDelay,
                                                                const void *restrict pOut,
                                                                const void *restrict pScratch)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_exec_checkParams \n");

   if ((handle == NULL) || (pIn == NULL) || (pDelay == NULL) || (pOut == NULL) || (pScratch == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      /* Circular: SE circular addressing wraps inside a block aligned to its size, so every ring
       * (one row of strideDelayElements) must start at a multiple of its size. */
      const AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (const AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;
      const uintptr_t ringBytes = (uintptr_t) pKerPrivArgs->strideDelayElements * (uintptr_t) pKerPrivArgs->elemSize;
      if ((pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) &&
          (((uintptr_t) pDelay & (ringBytes - 1U)) != 0U)) {
         status = AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES;
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_init(AUDIOLIB_kernelHandle                          handle,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsIn,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsDelay,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsOut,
                                                    const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_init \n");

   if ((pKerPrivArgs == NULL) || (bufParamsIn == NULL) || (bufParamsDelay == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* No fade running and fade powers of 0: all zero bit patterns. */
      memset(pKerPrivArgs, 0, sizeof(AUDIOLIB_smoothedDelayNChannel_PrivArgs));

      pKerPrivArgs->mode                = pKerInitArgs->mode;
      pKerPrivArgs->interleave          = pKerInitArgs->interleave;
      pKerPrivArgs->samplingRate        = pKerInitArgs->samplingRate;
      pKerPrivArgs->maxDelay            = (int32_t) pKerInitArgs->maxDelay;
      pKerPrivArgs->delayBuffSize       = bufParamsDelay->stride_y / AUDIOLIB_sizeof(bufParamsDelay->data_type);
      pKerPrivArgs->strideInElements    = bufParamsIn->stride_y / AUDIOLIB_sizeof(bufParamsIn->data_type);
      pKerPrivArgs->strideOutElements   = bufParamsOut->stride_y / AUDIOLIB_sizeof(bufParamsOut->data_type);
      pKerPrivArgs->strideDelayElements = bufParamsDelay->stride_y / AUDIOLIB_sizeof(bufParamsDelay->data_type);
      pKerPrivArgs->elemSize            = (uint32_t) AUDIOLIB_sizeof(bufParamsIn->data_type);
      pKerPrivArgs->coeff               = 1.0;
      pKerPrivArgs->fadingDone          = 1U;
      pKerPrivArgs->targetPending       = 0U;

      if (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_y;
         pKerPrivArgs->numChannels = bufParamsIn->dim_x;
      }
      else {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_x;
         pKerPrivArgs->numChannels = bufParamsIn->dim_y;
      }

      /* Bound numChannels against the fixed-size per-channel arrays before indexing them. */
      if (pKerPrivArgs->numChannels > AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      const uint32_t numChannels = pKerPrivArgs->numChannels;

      /* Delay 0 until set() is called */
      for (uint32_t ch = 0; ch < numChannels; ch++) {
         pKerPrivArgs->prevDelay[ch]    = 0;
         pKerPrivArgs->currentDelay[ch] = 0;
         pKerPrivArgs->targetDelay[ch]  = 0;
      }

      /* Delay rows: linear [history of maxDelay | frame], the frame at maxDelay, no wrap;
         circular rings of strideDelayElements, the frame starting at ring position 0. */
      if (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) {
         pKerPrivArgs->writeIdx  = 0;
         pKerPrivArgs->delayMask = (uint32_t) pKerPrivArgs->strideDelayElements - 1U;
      }
      else {
         pKerPrivArgs->writeIdx  = pKerPrivArgs->maxDelay;
         pKerPrivArgs->delayMask = ~0U;
      }

      /* Scratch: the frame's weight table, numSamples rounded up to a quad of vectors, then
         (interleaved) de-interleaved output staging rows, one row of numSamples per channel,
         numChannels rounded up to whole vectors, as the transposed output read covers whole blocks of
         lanes (as delayNChannel). */
      const uint64_t lanes       = (uint64_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES / (uint64_t) pKerPrivArgs->elemSize;
      const uint64_t weightElems = AUDIOLIB_ceilingDiv((uint64_t) pKerPrivArgs->numSamples, 4U * lanes) * 4U * lanes;
      const uint64_t outRows     = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED)
                                       ? (AUDIOLIB_ceilingDiv((uint64_t) numChannels, lanes) * lanes)
                                       : 0U;
      const uint64_t scratchBytes =
          (weightElems + (outRows * (uint64_t) pKerPrivArgs->numSamples)) * (uint64_t) pKerPrivArgs->elemSize;
      if (scratchBytes > (uint64_t) INT32_MAX) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      pKerPrivArgs->weightElems = (int32_t) weightElems;
      pKerPrivArgs->outRows     = (int32_t) outRows;
      pKerPrivArgs->scratchSize = (uint32_t) scratchBytes;

      /* The delay mode and the data format are fixed at init, so exec never tests them. */
      const bool circular = (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR);
      if (status != AUDIOLIB_SUCCESS) {
         /* Nothing to do here: scratch size error */
      }
      else if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
         if (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
            }
            else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
            }
            else {
               status = AUDIOLIB_ERR_INVALID_TYPE;
            }
         }
         else {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_exec_cn<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
            }
            else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_exec_cn<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
            }
            else {
               status = AUDIOLIB_ERR_INVALID_TYPE;
            }
         }
      }
      else {
         if (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
               status = AUDIOLIB_smoothedDelayNChannel_interleave_init_ci<float>(handle, bufParamsIn, bufParamsDelay,
                                                                                 bufParamsOut, pKerInitArgs);
            }
            else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
               status = AUDIOLIB_smoothedDelayNChannel_interleave_init_ci<double>(handle, bufParamsIn, bufParamsDelay,
                                                                                 bufParamsOut, pKerInitArgs);
            }
            else {
               status = AUDIOLIB_ERR_INVALID_TYPE;
            }
         }
         else {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
               status = AUDIOLIB_smoothedDelayNChannel_init_ci<float>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                                      pKerInitArgs);
            }
            else if (bufParamsIn->data_type == AUDIOLIB_FLOAT64) {
               pKerPrivArgs->execute =
                   circular ? AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>
                            : AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>;
               status = AUDIOLIB_smoothedDelayNChannel_init_ci<double>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                                      pKerInitArgs);
            }
            else {
               status = AUDIOLIB_ERR_INVALID_TYPE;
            }
         }
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayNChannel_init func status: %d\n", status);

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_set(AUDIOLIB_kernelHandle                   handle,
                                                   AUDIOLIB_smoothedDelayNChannel_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs->delay == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (!((pKerSetArgs->smoothingTime >= 0.0f) && (pKerSetArgs->smoothingTime <= FLT_MAX))) {
      /* Negated comparison so that NaN is rejected too; +inf would give k = 0, a fade that never ends. */
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      /* Nothing to do here */
   }

   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   /* The per-channel arrays hold MAX_NUM_CHANNELS entries; init() bounds numChannels, checked again
      here so that every loop below is bounded. */
   if ((status == AUDIOLIB_SUCCESS) &&
       (pKerPrivArgs->numChannels > (uint32_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS)) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }

   if (status == AUDIOLIB_SUCCESS) {
      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         /* Delays are sample counts in [0, maxDelay]; anything longer is rejected, not clamped. */
         if (pKerSetArgs->delay[ch] > (uint32_t) pKerPrivArgs->maxDelay) {
            status = AUDIOLIB_ERR_INVALID_VALUE;
         }
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      memcpy(&pKerPrivArgs->setArgs, pKerSetArgs, sizeof(AUDIOLIB_smoothedDelayNChannel_SetArgs));

      /* One-pole coefficient, k = 1 - exp(-1 / (fs * tau)); tau = 0 gives k = 1 (switch in one sample). */
      pKerPrivArgs->coeff = 1.0;
      if (pKerSetArgs->smoothingTime > 0.0f) {
         pKerPrivArgs->coeff = 1.0 - exp(-1.0 / (((double) pKerPrivArgs->samplingRate *
                                                  (double) pKerSetArgs->smoothingTime) / 1000.0));
      }

      /* Optimized kernel: closed-form powers of c = 1 - k in double precision: per lane c^(l+1),
         and c^L, c^(4L), c^N. c is formed in the kernel's data type, as the natural C kernel does. */
      const bool     isDouble = (pKerPrivArgs->elemSize == (uint32_t) sizeof(double));
      const uint32_t lanes    = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES / pKerPrivArgs->elemSize;
      const double   fadeBase = isDouble ? (1.0 - pKerPrivArgs->coeff)
                                         : (double) (1.0f - (float) pKerPrivArgs->coeff);
      for (uint32_t lane = 0; lane < lanes; lane++) {
         const double lanePow = pow(fadeBase, (double) (lane + 1U));
         if (isDouble) {
            ((double *) pKerPrivArgs->fadeLanePow)[lane] = lanePow;
         }
         else {
            ((float *) pKerPrivArgs->fadeLanePow)[lane] = (float) lanePow;
         }
      }
      pKerPrivArgs->fadeVecStep  = pow(fadeBase, (double) lanes);
      pKerPrivArgs->fadeQuadStep = pow(fadeBase, 4.0 * (double) lanes);
      pKerPrivArgs->fadeFramePow = pow(fadeBase, (double) pKerPrivArgs->numSamples);

      // The fade starts from the running delays; smoothingTime 0 applies the target delays at once.
      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         pKerPrivArgs->targetDelay[ch] = (int32_t) pKerSetArgs->delay[ch];
         if (pKerSetArgs->smoothingTime <= 0.0f) {
            pKerPrivArgs->prevDelay[ch]    = (int32_t) pKerSetArgs->delay[ch];
            pKerPrivArgs->currentDelay[ch] = (int32_t) pKerSetArgs->delay[ch];
         }
      }
      // A channel off its target delay: starts the shared fade (no fade running) or is pending (fade running)
      bool changed = false;
      for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
         changed = changed || (pKerPrivArgs->targetDelay[ch] != pKerPrivArgs->currentDelay[ch]);
      }
      pKerPrivArgs->targetPending = 0U;

      if (pKerSetArgs->smoothingTime <= 0.0f) {
         pKerPrivArgs->oldWeight  = 0.0;
         pKerPrivArgs->fadingDone = 1U;
      }
      else if (pKerPrivArgs->fadingDone != 0U) {
         // No fade running: the shared fade starts from the next frame
         if (changed) {
            for (uint32_t ch = 0; ch < pKerPrivArgs->numChannels; ch++) {
               pKerPrivArgs->prevDelay[ch]    = pKerPrivArgs->currentDelay[ch];
               pKerPrivArgs->currentDelay[ch] = pKerPrivArgs->targetDelay[ch];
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

AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_get(AUDIOLIB_kernelHandle                   handle,
                                                   AUDIOLIB_smoothedDelayNChannel_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_smoothedDelayNChannel_SetArgs));
   }

   return status;
}

int32_t AUDIOLIB_smoothedDelayNChannel_getScratchSize(AUDIOLIB_kernelHandle handle)
{
   int32_t scratchSize = -1;

   if (handle != NULL) {
      AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;
      scratchSize                                           = (int32_t) pKerPrivArgs->scratchSize;
   }
   return scratchSize;
}

AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_exec(AUDIOLIB_kernelHandle handle,
                                    void *restrict pIn,
                                    void *restrict pDelay,
                                    void *restrict pOut,
                                    void *restrict pScratch)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_exec \n");

   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pDelay, pOut, pScratch);

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_smoothedDelayNChannel_exec function with return status: %d\n", status);

   return status;
}
