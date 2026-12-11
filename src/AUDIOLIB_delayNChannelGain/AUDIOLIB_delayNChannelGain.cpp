// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_delayNChannelGain_priv.h"
#include <algorithm> // std::max
#include <cstring>   // memset: cl7x does not pull it in otherwise

int32_t AUDIOLIB_delayNChannelGain_getHandleSize(AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs)
{
   int32_t privBufSize = -1;

   /* The private arguments, then the ramp table: one double per sample covers both data types. */
   if ((pKerInitArgs != NULL) && (pKerInitArgs->numSamples <= AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_SAMPLES)) {
      privBufSize =
          AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET + ((int32_t) pKerInitArgs->numSamples * (int32_t) sizeof(double));
   }
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_init_checkParams(AUDIOLIB_kernelHandle                      handle,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                            const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_init_checkParams \n");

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
      else if ((pKerInitArgs->mode != AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR) &&
               (pKerInitArgs->mode != AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR)) {
         status = AUDIOLIB_ERR_NOT_IMPLEMENTED;
      }
      else if (pKerInitArgs->interleave > AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   uint32_t numChannels = 0U;
   uint32_t numSamples  = 0U;
   uint64_t maxDelay    = 0U;
   if (status == AUDIOLIB_SUCCESS) {
      /* Channels = dim_x when interleaved, else dim_y. Only a per-channel delay and gain are applied, so the
       * output grid matches the input grid. Guards the fixed-size per-channel arrays. */
      const bool     interleaved = (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
      const uint64_t elemSize    = ((bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? 8U : 4U); // float or double here
      const uint64_t rowIn       = (uint64_t) bufParamsIn->dim_x; /* elements of one row, either layout */
      numChannels                = interleaved ? bufParamsIn->dim_x : bufParamsIn->dim_y;
      numSamples                 = interleaved ? bufParamsIn->dim_y : bufParamsIn->dim_x;
      if ((numChannels == 0U) || (numChannels > AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS) || (numSamples == 0U) ||
          (numSamples != pKerInitArgs->numSamples) || (numSamples > AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_SAMPLES)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((bufParamsIn->dim_x != bufParamsOut->dim_x) || (bufParamsIn->dim_y != bufParamsOut->dim_y)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((bufParamsIn->stride_y < 0) || (bufParamsOut->stride_y < 0) ||
               ((uint64_t) bufParamsIn->stride_y < (rowIn * elemSize)) ||
               ((uint64_t) bufParamsOut->stride_y < (rowIn * elemSize)) ||
               (((uint64_t) bufParamsIn->stride_y % elemSize) != 0U) ||
               (((uint64_t) bufParamsOut->stride_y % elemSize) != 0U)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else {
         for (uint32_t ch = 0; ch < numChannels; ch++) {
            maxDelay = std::max(maxDelay, (uint64_t) pKerInitArgs->delaySize[ch]);
         }
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* Delay buffer: one row per channel, of the stride the delay mode needs (see the header). */
      const uint64_t elemSize    = ((bufParamsDelay->data_type == AUDIOLIB_FLOAT64) ? 8U : 4U);
      const uint64_t strideBytes = (uint64_t) (uint32_t) bufParamsDelay->stride_y;
      const uint64_t strideElems = strideBytes / elemSize;
      if ((bufParamsDelay->stride_y <= 0) || (bufParamsDelay->dim_y < numChannels) ||
          ((strideBytes % elemSize) != 0U) || (strideElems < (maxDelay + (uint64_t) numSamples))) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((pKerInitArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) &&
               ((strideBytes < (uint64_t) AUDIOLIB_DELAYNCHANNELGAIN_RING_MIN_BYTES) ||
                ((strideBytes & (strideBytes - 1U)) != 0U))) {
         /* Circular: a power-of-two ring of at least 512 bytes holding the history and the frame. */
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else {
         /* Nothing to do here */
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* Interleaved: output staging rows, one row of numSamples per channel, numChannels rounded up to whole
         vectors, as the transposed read covers whole blocks of lanes. Reported as int32_t bytes. */
      const uint64_t elemSize = ((bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? 8U : 4U);
      const uint64_t lanes    = (uint64_t) __C7X_VEC_SIZE_BYTES__ / elemSize;
      const uint64_t outRows  = AUDIOLIB_ceilingDiv((uint64_t) numChannels, lanes) * lanes;
      if ((outRows * (uint64_t) numSamples * elemSize) > (uint64_t) INT32_MAX) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_delayNChannelGain_init_checkParams: %d\n", status);

   return status;
}

int32_t AUDIOLIB_delayNChannelGain_getScratchSize(AUDIOLIB_kernelHandle handle)
{
   int32_t scratchBytes = -1;

   if (handle != NULL) {
      scratchBytes = ((const AUDIOLIB_delayNChannelGain_PrivArgs *) handle)->scratchBytes;
   }
   return scratchBytes;
}

AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                            const void *restrict pIn,
                                                            const void *restrict pGain,
                                                            const void *restrict pGainStart,
                                                            const void *restrict pDelay,
                                                            const void *restrict pOut,
                                                            const void *restrict pScratch)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_exec_checkParams \n");

   if ((handle == NULL) || (pIn == NULL) || (pGain == NULL) || (pGainStart == NULL) || (pDelay == NULL) ||
       (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      const AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (const AUDIOLIB_delayNChannelGain_PrivArgs *) handle;
      /* Circular: SE circular addressing wraps inside a block aligned to its size, so every ring (one row of
       * stride_y bytes) must start at a multiple of its size. */
      if ((pScratch == NULL) && (pKerPrivArgs->scratchBytes > 0)) {
         status = AUDIOLIB_ERR_NULL_POINTER;
      }
      else if ((pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) &&
               (((uintptr_t) pDelay & ((uintptr_t) pKerPrivArgs->ringBytes - 1U)) != 0U)) {
         status = AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES;
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_init(AUDIOLIB_kernelHandle                      handle,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsIn,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsDelay,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsOut,
                                                const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_init \n");

   if ((pKerPrivArgs == NULL) || (bufParamsIn == NULL) || (bufParamsDelay == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      memset(pKerPrivArgs, 0, sizeof(AUDIOLIB_delayNChannelGain_PrivArgs));

      const int32_t elemSize            = ((bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? 8 : 4);
      pKerPrivArgs->mode                = pKerInitArgs->mode;
      pKerPrivArgs->interleave          = pKerInitArgs->interleave;
      pKerPrivArgs->strideInElements    = bufParamsIn->stride_y / elemSize;
      pKerPrivArgs->strideOutElements   = bufParamsOut->stride_y / elemSize;
      pKerPrivArgs->strideDelayElements = bufParamsDelay->stride_y / elemSize;
      pKerPrivArgs->ringBytes           = bufParamsDelay->stride_y;

      if (pKerInitArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_y;
         pKerPrivArgs->numChannels = bufParamsIn->dim_x;
      }
      else {
         pKerPrivArgs->numSamples  = bufParamsIn->dim_x;
         pKerPrivArgs->numChannels = bufParamsIn->dim_y;
      }

      /* Bound numChannels against the fixed-size per-channel arrays before indexing them. */
      if (pKerPrivArgs->numChannels > AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      const uint32_t numChannels = pKerPrivArgs->numChannels;
      const int32_t  numSamples  = (int32_t) pKerPrivArgs->numSamples;
      const int32_t  elemSize    = ((bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? 8 : 4);
      const int32_t  lanes       = (int32_t) __C7X_VEC_SIZE_BYTES__ / elemSize;

      uint32_t maxDelay   = 0U;
      uint32_t equalDelay = 1U;
      for (uint32_t ch = 0; ch < numChannels; ch++) {
         pKerPrivArgs->delaySize[ch] = pKerInitArgs->delaySize[ch];
         maxDelay                    = std::max(maxDelay, pKerInitArgs->delaySize[ch]);
         equalDelay                  = equalDelay & (uint32_t) (pKerInitArgs->delaySize[ch] == pKerInitArgs->delaySize[0]);
      }
      pKerPrivArgs->maxDelay   = (int32_t) maxDelay;
      pKerPrivArgs->equalDelay = equalDelay;

      /* Delay rows: linear [history of D_max | frame], the frame at column D_max, no wrap, nothing advances;
         circular rings of strideDelayElements, the frame starting at ring position 0 and advancing. */
      if (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) {
         pKerPrivArgs->writeIdx      = 0;
         pKerPrivArgs->delayBuffSize = pKerPrivArgs->strideDelayElements;
         pKerPrivArgs->delayMask     = (uint32_t) pKerPrivArgs->strideDelayElements - 1U;
         pKerPrivArgs->slideVecs     = 0;
         pKerPrivArgs->slideOffset   = 0;
      }
      else {
         pKerPrivArgs->writeIdx      = (int32_t) maxDelay;
         pKerPrivArgs->delayBuffSize = (int32_t) maxDelay + numSamples;
         pKerPrivArgs->delayMask     = ~0U;
         pKerPrivArgs->slideVecs     = (int32_t) numChannels * (int32_t) AUDIOLIB_ceilingDiv(maxDelay, (uint32_t) lanes);
         pKerPrivArgs->slideOffset   = (maxDelay > 0U) ? numSamples : 0;
      }

      /* Scratch (interleaved): output rows, numChannels rounded up to whole vectors, of numSamples each. */
      pKerPrivArgs->scratchBytes =
          (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED)
              ? ((int32_t) AUDIOLIB_ceilingDiv(numChannels, (uint32_t) lanes) * lanes * numSamples * elemSize)
              : 0;

      /* The ramp (n + 1) / N, computed in double and rounded once to the data type. */
      uint8_t *pRamp = (uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET;
      if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
         float *pRampFloat = (float *) pRamp;
         for (int32_t n = 0; n < numSamples; n++) {
            pRampFloat[n] = (float) ((double) (n + 1) / (double) numSamples);
         }
      }
      else {
         double *pRampDouble = (double *) pRamp;
         for (int32_t n = 0; n < numSamples; n++) {
            pRampDouble[n] = (double) (n + 1) / (double) numSamples;
         }
      }

      /* Equal delays over more than one channel: all channels are read in one loop; otherwise one read stream per
         channel. Loki AM62D, both read variants on every equal-delay test case: the one-loop read is faster from 2
         channels on (by up to 2806 cycles at 64 channels) or at most 35 cycles (3 %) slower on long float rows; with
         1 channel the per-channel read is 27-33 cycles faster. */
      const bool oneLoop = (equalDelay != 0U) && (numChannels > 1U);

      /* The data type, data format and read variant are fixed at init, so exec never tests them. */
      const bool interleaved = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
      const bool circular    = (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR);
      const bool isFloat     = (bufParamsIn->data_type == AUDIOLIB_FLOAT32);
      if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
         if (isFloat) {
            pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_exec_cn<float>;
         }
         else {
            pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_exec_cn<double>;
         }
      }
      else {
         /* data type -> data format -> delay mode -> one-loop or per-channel read */
         if (isFloat) {
            if (interleaved) {
               if (circular) {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci<float>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci<float>;
                  }
               }
               else {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci<float>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci<float>;
                  }
               }
            }
            else {
               if (circular) {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarCircular_exec_ci<float>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci<float>;
                  }
               }
               else {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarLinear_exec_ci<float>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci<float>;
                  }
               }
            }
         }
         else {
            if (interleaved) {
               if (circular) {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci<double>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci<double>;
                  }
               }
               else {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci<double>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci<double>;
                  }
               }
            }
            else {
               if (circular) {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarCircular_exec_ci<double>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci<double>;
                  }
               }
               else {
                  if (oneLoop) {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarLinear_exec_ci<double>;
                  }
                  else {
                     pKerPrivArgs->execute = AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci<double>;
                  }
               }
            }
         }

         if (isFloat) {
            status = AUDIOLIB_delayNChannelGain_init_ci<float>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                               pKerInitArgs);
         }
         else {
            status = AUDIOLIB_delayNChannelGain_init_ci<double>(handle, bufParamsIn, bufParamsDelay, bufParamsOut,
                                                                pKerInitArgs);
         }
      }
   }

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_delayNChannelGain_init func status: %d\n", status);

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_exec(AUDIOLIB_kernelHandle handle,
                                void *restrict pIn,
                                void *restrict pGain,
                                void *restrict pGainStart,
                                void *restrict pDelay,
                                void *restrict pOut,
                                void *restrict pScratch)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_exec \n");

   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pGain, pGainStart, pDelay, pOut, pScratch);

   AUDIOLIB_DEBUGPRINTFN(0, "Exiting AUDIOLIB_delayNChannelGain_exec function with return status: %d\n", status);

   return status;
}
