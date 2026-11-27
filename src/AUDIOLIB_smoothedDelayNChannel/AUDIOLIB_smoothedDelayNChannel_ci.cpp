// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayNChannel_priv.h"

/*
 * bufPblock slots:
 *   SE0 / SA0  input into the delay rows (de-interleaved)
 *   SE1 / SA1  one tap of one channel / the output rows of every channel
 *   SE2 / SA2  Linear Delay: left shift of the delay rows (end of frame)
 *   SE3 / SA3  interleaved input into the delay rows, whole tiles of eleCount sample rows
 *        SA3  de-interleaved, Linear Delay steady frame: one part of one output row
 *   SE4 / SA4  interleaved input into the delay rows, the partial last tile
 *   SE5 / SA5  interleaved output: output rows (scratch) to the output buffer
 */
#define SE_PARAM_BASE (0x0000)
#define SE_SE0_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SE1_PARAM_OFFSET (SE_SE0_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE2_PARAM_OFFSET (SE_SE1_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE3_PARAM_OFFSET (SE_SE2_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE4_PARAM_OFFSET (SE_SE3_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE5_PARAM_OFFSET (SE_SE4_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA0_PARAM_OFFSET (SE_SE5_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PARAM_OFFSET (SE_SA0_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA2_PARAM_OFFSET (SE_SA1_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA3_PARAM_OFFSET (SE_SA2_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA4_PARAM_OFFSET (SE_SA3_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA5_PARAM_OFFSET (SE_SA4_PARAM_OFFSET + SA_PARAM_SIZE)

/* Per-loop overheads of perfEst (stream open, loop prolog/epilog), estimates to be calibrated on EVM. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD (20U)
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_FRAME_OVERHEAD (60U)

void AUDIOLIB_smoothedDelayNChannel_perfEst(AUDIOLIB_kernelHandle handle,
                                            uint64_t             *archCycles,
                                            uint64_t             *estCycles,
                                            uint64_t              dataType)
{
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   uint64_t smoothedDelayNChannelOperationCycles = 0;
   uint64_t smoothedDelayNChannelOverheadCycles  = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_FRAME_OVERHEAD;

   uint64_t numSamples  = pKerPrivArgs->numSamples;
   uint64_t numChannels = pKerPrivArgs->numChannels;
   uint64_t maxDelay    = (uint64_t) pKerPrivArgs->maxDelay;
   uint64_t vecLen      = (uint64_t) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES / (uint64_t) AUDIOLIB_sizeof(dataType);
   uint64_t nVecs       = AUDIOLIB_ceilingDiv(numSamples, vecLen);

   /* Fading frame: a fade runs (started by set()) */
   bool fading = (pKerPrivArgs->fadingDone == 0U);

   /* Linear Delay, de-interleaved, steady frame: the output is copied straight from the history and
      the input (up to two parts per channel), then the history is updated (shift and input copy). */
   bool directSteady = (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) &&
                       (pKerPrivArgs->interleave != AUDIOLIB_DATA_FORMAT_INTERLEAVED) && (!fading);
   if (directSteady) {
      smoothedDelayNChannelOperationCycles += numChannels * (nVecs + 1U);
      smoothedDelayNChannelOverheadCycles += 2U * numChannels * AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
      smoothedDelayNChannelOperationCycles += numChannels * AUDIOLIB_ceilingDiv(maxDelay, vecLen);
      smoothedDelayNChannelOverheadCycles += 2U * AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
   }
   else {
      // Copy data from pIn buffer to pDelay buffer: ii 1 per vector
      smoothedDelayNChannelOperationCycles += numChannels * nVecs;
      smoothedDelayNChannelOverheadCycles += AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;

      if (fading) {
         // Weight table: ii 4 per quad of vectors; cross-fade: ii 4 per quad (1 per vector) and channel
         smoothedDelayNChannelOperationCycles += 4U * AUDIOLIB_ceilingDiv(numSamples, 4U * vecLen);
         smoothedDelayNChannelOperationCycles += numChannels * nVecs;
         smoothedDelayNChannelOverheadCycles += numChannels * AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
      }
      else {
         // Copy data from pDelay buffer to pOut buffer: ii 1 per vector and channel
         smoothedDelayNChannelOperationCycles += numChannels * nVecs;
         smoothedDelayNChannelOverheadCycles += numChannels * AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
      }

      // Linear Delay: left shift of the delay rows, ii 1 per vector
      if ((pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) && (maxDelay > 0U)) {
         smoothedDelayNChannelOperationCycles += numChannels * AUDIOLIB_ceilingDiv(maxDelay, vecLen);
         smoothedDelayNChannelOverheadCycles += AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
      }

      // Interleave Output Buffer: ii 1 per vector
      if (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
         smoothedDelayNChannelOperationCycles += numSamples * AUDIOLIB_ceilingDiv(numChannels, vecLen);
         smoothedDelayNChannelOverheadCycles += AUDIOLIB_SMOOTHEDDELAYNCHANNEL_PERF_LOOP_OVERHEAD;
      }
   }

   *estCycles  = smoothedDelayNChannelOperationCycles + smoothedDelayNChannelOverheadCycles;
   *archCycles = smoothedDelayNChannelOperationCycles;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_init_ci(AUDIOLIB_kernelHandle                          handle,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                  const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_interleave_init_ci \n");

   (void) bufParamsOut; /* sizes were stored in the handle by init() */
   (void) pKerInitArgs;

   uint32_t mode                = pKerPrivArgs->mode;
   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  outLanes            = (numChannels < eleCount) ? numChannels : eleCount;
   int32_t  numOutBlocks        = AUDIOLIB_ceilingDiv(numChannels, eleCount);
   uint8_t *pBlock              = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamDelay        = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamOut          = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamSlide        = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamSlide        = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamInterleave   = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamInterleave   = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamInterleaveT  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamInterleaveT  = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamDeinterleave = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamDeinterleave = __gen_SA_TEMPLATE_v1();

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<vec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<vec>::value;
   __SA_VECLEN  SA_VECLEN  = c7x::sa_veclen<vec>::value;

   /**********************************************************************/
   /* Prepare SE/SA template                                             */
   /**********************************************************************/
   seParamDelay.ELETYPE        = SE_ELETYPE;
   seParamDelay.VECLEN         = SE_VECLEN;
   seParamSlide.ELETYPE        = SE_ELETYPE;
   seParamSlide.VECLEN         = SE_VECLEN;
   seParamInterleave.ELETYPE   = SE_ELETYPE;
   seParamInterleave.VECLEN    = SE_VECLEN;
   seParamInterleaveT.ELETYPE  = SE_ELETYPE;
   seParamInterleaveT.VECLEN   = SE_VECLEN;
   seParamDeinterleave.ELETYPE = SE_ELETYPE;
   seParamDeinterleave.VECLEN  = SE_VECLEN;

   saParamOut.VECLEN          = SA_VECLEN;
   saParamSlide.VECLEN        = SA_VECLEN;
   saParamInterleave.VECLEN   = SA_VECLEN;
   saParamInterleaveT.VECLEN  = SA_VECLEN;
   saParamDeinterleave.VECLEN = SA_VECLEN;

   /* The transpose granule is the element size (as delayNChannel). */
   const __SE_TRANSPOSE seTranspose =
       (bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? __SE_TRANSPOSE_64BIT : __SE_TRANSPOSE_32BIT;
   seParamInterleave.TRANSPOSE   = seTranspose;
   seParamInterleaveT.TRANSPOSE  = seTranspose;
   seParamDeinterleave.TRANSPOSE = seTranspose;

   /* Interleaved input into the delay rows, whole tiles of eleCount sample rows: one vector is one
      channel for eleCount consecutive samples. ICNT2 (tiles) is set per segment in exec. */
   seParamInterleave.DIMFMT = __SE_DIMFMT_3D;
   seParamInterleave.ICNT0  = numChannels;
   seParamInterleave.ICNT1  = eleCount;
   seParamInterleave.DIM1   = strideInElements;
   seParamInterleave.ICNT2  = 1;
   seParamInterleave.DIM2   = eleCount * strideInElements;
   saParamInterleave.DIMFMT = __SA_DIMFMT_3D;
   saParamInterleave.ICNT0  = eleCount;
   saParamInterleave.ICNT1  = numChannels;
   saParamInterleave.DIM1   = strideDelayElements;
   saParamInterleave.ICNT2  = 1;
   saParamInterleave.DIM2   = eleCount;

   /* Interleaved input, the partial last tile of tailRows < eleCount sample rows: one vector per
      channel; ICNT1 / ICNT0 = tailRows is set in exec, so the SA predicate masks the other lanes. */
   seParamInterleaveT.DIMFMT = __SE_DIMFMT_2D;
   seParamInterleaveT.ICNT0  = numChannels;
   seParamInterleaveT.ICNT1  = 1;
   seParamInterleaveT.DIM1   = strideInElements;
   saParamInterleaveT.DIMFMT = __SA_DIMFMT_2D;
   saParamInterleaveT.ICNT0  = 1;
   saParamInterleaveT.ICNT1  = numChannels;
   saParamInterleaveT.DIM1   = strideDelayElements;

   /* One tap of one channel, numSamples samples along its delay row. */
   seParamDelay.DIMFMT = __SE_DIMFMT_1D;
   seParamDelay.ICNT0  = numSamples;

   /* The taps go into de-interleaved output rows in the scratch, one row of numSamples per channel. */
   saParamOut.DIMFMT = __SA_DIMFMT_2D;
   saParamOut.ICNT0  = numSamples;
   saParamOut.ICNT1  = numChannels;
   saParamOut.DIM1   = numSamples;

   /* Output rows -> interleaved output buffer by transpose; DECDIM masks the channels past
      numChannels of the last block of lanes. */
   seParamDeinterleave.DIMFMT        = __SE_DIMFMT_3D;
   seParamDeinterleave.ICNT0         = numSamples;
   seParamDeinterleave.ICNT1         = outLanes;
   seParamDeinterleave.DIM1          = numSamples;
   seParamDeinterleave.ICNT2         = numOutBlocks;
   seParamDeinterleave.DIM2          = eleCount * numSamples;
   saParamDeinterleave.DIMFMT        = __SA_DIMFMT_3D;
   saParamDeinterleave.ICNT0         = outLanes;
   saParamDeinterleave.ICNT1         = numSamples;
   saParamDeinterleave.DIM1          = strideOutElements;
   saParamDeinterleave.ICNT2         = numOutBlocks;
   saParamDeinterleave.DIM2          = eleCount;
   saParamDeinterleave.DECDIM1       = __SA_DECDIM_DIM2;
   saParamDeinterleave.DECDIM1_WIDTH = numChannels;

   // Linear Delay Parameters
   if (mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
      /* Left shift: in every delay row, samples [numSamples, numSamples + maxDelay) move to
         [0, maxDelay). Not used when maxDelay is 0. */
      seParamSlide.DIMFMT = __SE_DIMFMT_2D;
      seParamSlide.ICNT0  = (maxDelay > 0) ? maxDelay : 1;
      seParamSlide.ICNT1  = numChannels;
      seParamSlide.DIM1   = strideDelayElements;
      saParamSlide.DIMFMT = __SA_DIMFMT_2D;
      saParamSlide.ICNT0  = seParamSlide.ICNT0;
      saParamSlide.ICNT1  = numChannels;
      saParamSlide.DIM1   = strideDelayElements;
   }
   // Circular Delay Parameters
   else if (mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) {
      /* Determine Circular Delay Buffer size.
       * CB size = 2^(encoding + 9) bytes up to 16 MB, beyond that 2^(CBK0 + CBK1 + 10) bytes. */
      /* 64-bit and bounded: the ring (stride_y bytes) is at most 2^31 bytes, encoding 22. */
      uint64_t       cbSize       = 512U;
      uint32_t       encCbSize    = 0U;
      const uint64_t totBlockSize = (uint64_t) bufParamsDelay->stride_y;
      while ((totBlockSize > cbSize) && (encCbSize < 31U)) {
         encCbSize++;
         cbSize <<= 1U;
      }
      if (encCbSize <= 15U) {
         seParamDelay.CBK0 = encCbSize;
         seParamDelay.AM0  = __SE_AM_CIRC_CBK0;
      }
      else {
         seParamDelay.CBK0 = 15U;
         seParamDelay.CBK1 = encCbSize - 16U;
         seParamDelay.AM0  = __SE_AM_CIRC_CBK1;
      }
   }
   else {
      status = AUDIOLIB_ERR_NOT_IMPLEMENTED;
   }

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET) = seParamDelay;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET) = seParamSlide;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE3_PARAM_OFFSET) = seParamInterleave;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE4_PARAM_OFFSET) = seParamInterleaveT;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE5_PARAM_OFFSET) = seParamDeinterleave;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = saParamOut;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET) = saParamSlide;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET) = saParamInterleave;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA4_PARAM_OFFSET) = saParamInterleaveT;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA5_PARAM_OFFSET) = saParamDeinterleave;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_init_ci<float>(AUDIOLIB_kernelHandle                          handle,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                         const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_init_ci<double>(AUDIOLIB_kernelHandle                          handle,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                         const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                         const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_init_ci(AUDIOLIB_kernelHandle                          handle,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                       const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_init_ci \n");

   (void) bufParamsIn;  /* sizes were stored in the handle by init() */
   (void) bufParamsOut;
   (void) pKerInitArgs;

   uint32_t mode                = pKerPrivArgs->mode;
   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   uint8_t *pBlock              = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamIn    = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamIn    = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamDelay = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamOut   = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamSlide = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamSlide = __gen_SA_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamCopy  = __gen_SA_TEMPLATE_v1();

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<vec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<vec>::value;
   __SA_VECLEN  SA_VECLEN  = c7x::sa_veclen<vec>::value;

   /**********************************************************************/
   /* Prepare SE/SA template                                             */
   /**********************************************************************/
   seParamIn.ELETYPE    = SE_ELETYPE;
   seParamIn.VECLEN     = SE_VECLEN;
   seParamDelay.ELETYPE = SE_ELETYPE;
   seParamDelay.VECLEN  = SE_VECLEN;
   seParamSlide.ELETYPE = SE_ELETYPE;
   seParamSlide.VECLEN  = SE_VECLEN;

   saParamIn.VECLEN    = SA_VECLEN;
   saParamOut.VECLEN   = SA_VECLEN;
   saParamSlide.VECLEN = SA_VECLEN;
   saParamCopy.VECLEN  = SA_VECLEN;

   /* Input channel rows -> delay rows, all channels in one 2D stream. ICNT0 is set per segment in
      exec (Circular: the frame is split where it crosses the ring's end). */
   seParamIn.DIMFMT = __SE_DIMFMT_2D;
   seParamIn.ICNT0  = numSamples;
   seParamIn.ICNT1  = numChannels;
   seParamIn.DIM1   = strideInElements;
   saParamIn.DIMFMT = __SA_DIMFMT_2D;
   saParamIn.ICNT0  = numSamples;
   saParamIn.ICNT1  = numChannels;
   saParamIn.DIM1   = strideDelayElements;

   /* One tap of one channel, numSamples samples along its delay row. */
   seParamDelay.DIMFMT = __SE_DIMFMT_1D;
   seParamDelay.ICNT0  = numSamples;

   /* The taps go straight into the output rows; one 2D SA over all channels, so its predicate masks
      each row's last vector. */
   saParamOut.DIMFMT = __SA_DIMFMT_2D;
   saParamOut.ICNT0  = numSamples;
   saParamOut.ICNT1  = numChannels;
   saParamOut.DIM1   = strideOutElements;

   /* Linear Delay, steady frame: one part of one output row (from the history or from the input);
      ICNT0 is set per part in exec. */
   saParamCopy.DIMFMT = __SA_DIMFMT_1D;
   saParamCopy.ICNT0  = numSamples;

   // Linear Delay Parameters
   if (mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
      /* Left shift: in every delay row, samples [numSamples, numSamples + maxDelay) move to
         [0, maxDelay). Not used when maxDelay is 0. */
      seParamSlide.DIMFMT = __SE_DIMFMT_2D;
      seParamSlide.ICNT0  = (maxDelay > 0) ? maxDelay : 1;
      seParamSlide.ICNT1  = numChannels;
      seParamSlide.DIM1   = strideDelayElements;
      saParamSlide.DIMFMT = __SA_DIMFMT_2D;
      saParamSlide.ICNT0  = seParamSlide.ICNT0;
      saParamSlide.ICNT1  = numChannels;
      saParamSlide.DIM1   = strideDelayElements;
   }
   // Circular Delay Parameters
   else if (mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) {
      /* Determine Circular Delay Buffer size.
       * CB size = 2^(encoding + 9) bytes up to 16 MB, beyond that 2^(CBK0 + CBK1 + 10) bytes. */
      /* 64-bit and bounded: the ring (stride_y bytes) is at most 2^31 bytes, encoding 22. */
      uint64_t       cbSize       = 512U;
      uint32_t       encCbSize    = 0U;
      const uint64_t totBlockSize = (uint64_t) bufParamsDelay->stride_y;
      while ((totBlockSize > cbSize) && (encCbSize < 31U)) {
         encCbSize++;
         cbSize <<= 1U;
      }
      if (encCbSize <= 15U) {
         seParamDelay.CBK0 = encCbSize;
         seParamDelay.AM0  = __SE_AM_CIRC_CBK0;
      }
      else {
         seParamDelay.CBK0 = 15U;
         seParamDelay.CBK1 = encCbSize - 16U;
         seParamDelay.AM0  = __SE_AM_CIRC_CBK1;
      }
   }
   else {
      status = AUDIOLIB_ERR_NOT_IMPLEMENTED;
   }

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET) = seParamIn;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET) = seParamDelay;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET) = seParamSlide;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET) = saParamIn;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = saParamOut;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET) = saParamSlide;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET) = saParamCopy;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_init_ci<float>(AUDIOLIB_kernelHandle                          handle,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                              const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_init_ci<double>(AUDIOLIB_kernelHandle                          handle,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                              const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                              const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/* Fade from the old delay to the new delay for one frame.
   For every sample: out = new + w * (old - new), where "old" is read at prevDelay, "new" at
   currentDelay, and w falls from 1 towards 0 over the fade. The result is written to pDst. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayNChannel_fade_ci(AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs,
                                                          dataType *restrict pDelayLocal,
                                                          dataType *restrict pWeightLocal,
                                                          dataType *restrict pDst,
                                                          __SE_TEMPLATE_v1 seParamDelay,
                                                          __SA_TEMPLATE_v1 saParamOut,
                                                          int32_t          numSamples,
                                                          int32_t          numChannels,
                                                          int32_t          nVecs,
                                                          int32_t          strideDelayElements,
                                                          int32_t          writeIdx,
                                                          uint32_t         delayMask)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;
   typedef c7x::make_full_vector<int32_t>::type intVec; /* per-channel delays at the fade end */
   const int32_t intEleCount = c7x::element_count_of<intVec>::value;

   int32_t i;

   vec     delayVec, oldVec, newVec;
   vec    *addrOut;
   __vpred vpredOut;

   // Step 1: build the fade weight w for every sample of this frame (same for all channels)
   // w[t] = w0 * c^(t+1); four vectors are built in parallel so the multiplies don't wait on each other
   dataType      startWeight = (dataType) pKerPrivArgs->oldWeight;
   int32_t       numQuads    = AUDIOLIB_ceilingDiv(numSamples, 4 * eleCount);
   dataType      vecStepS    = (dataType) pKerPrivArgs->fadeVecStep;
   dataType      quadStepS   = (dataType) pKerPrivArgs->fadeQuadStep;
   vec           vecStep     = (vec) vecStepS;
   vec           quadStep    = (vec) quadStepS;
   vec           weight0     = (vec) startWeight * *stov_ptr(vec, (dataType *) pKerPrivArgs->fadeLanePow);
   vec           weight1     = weight0 * vecStep;
   vec           weight2     = weight1 * vecStep;
   vec           weight3     = weight2 * vecStep;
   vec *restrict pWeightVec  = (vec *) pWeightLocal;

   // Store the weights into the scratch table, four vectors at a time
   for (int32_t counter = 0; counter < numQuads; counter++) {
      pWeightVec[(4 * counter) + 0] = weight0;
      pWeightVec[(4 * counter) + 1] = weight1;
      pWeightVec[(4 * counter) + 2] = weight2;
      pWeightVec[(4 * counter) + 3] = weight3;
      weight0                       = weight0 * quadStep;
      weight1                       = weight1 * quadStep;
      weight2                       = weight2 * quadStep;
      weight3                       = weight3 * quadStep;
   }

   // Step 2: blend the old and new delayed samples of each channel: out = new + w * (old - new)
   __SA1_OPEN(saParamOut);
   for (i = 0; i < numChannels; i++) {
      // SE0 reads this channel's samples at the old delay
      __SE0_OPEN(&pDelayLocal[i * strideDelayElements +
                              (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->prevDelay[i]) & delayMask)],
                 seParamDelay);
      // SE1 reads this channel's samples at the new delay
      __SE1_OPEN(&pDelayLocal[i * strideDelayElements +
                              (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->currentDelay[i]) & delayMask)],
                 seParamDelay);

      // Main loop: four vectors per iteration (unrolled so the loop runs at one vector per cycle)
      for (int32_t counter = 0; counter < (nVecs / 4); counter++) {
         oldVec   = c7x::strm_eng<0, vec>::get_adv();
         newVec   = c7x::strm_eng<1, vec>::get_adv();
         delayVec = newVec + (pWeightVec[(4 * counter) + 0] * (oldVec - newVec));
         vpredOut = c7x::strm_agen<1, vec>::get_vpred();
         addrOut  = c7x::strm_agen<1, vec>::get_adv(pDst);
         __vstore_pred(vpredOut, addrOut, delayVec);

         oldVec   = c7x::strm_eng<0, vec>::get_adv();
         newVec   = c7x::strm_eng<1, vec>::get_adv();
         delayVec = newVec + (pWeightVec[(4 * counter) + 1] * (oldVec - newVec));
         vpredOut = c7x::strm_agen<1, vec>::get_vpred();
         addrOut  = c7x::strm_agen<1, vec>::get_adv(pDst);
         __vstore_pred(vpredOut, addrOut, delayVec);

         oldVec   = c7x::strm_eng<0, vec>::get_adv();
         newVec   = c7x::strm_eng<1, vec>::get_adv();
         delayVec = newVec + (pWeightVec[(4 * counter) + 2] * (oldVec - newVec));
         vpredOut = c7x::strm_agen<1, vec>::get_vpred();
         addrOut  = c7x::strm_agen<1, vec>::get_adv(pDst);
         __vstore_pred(vpredOut, addrOut, delayVec);

         oldVec   = c7x::strm_eng<0, vec>::get_adv();
         newVec   = c7x::strm_eng<1, vec>::get_adv();
         delayVec = newVec + (pWeightVec[(4 * counter) + 3] * (oldVec - newVec));
         vpredOut = c7x::strm_agen<1, vec>::get_vpred();
         addrOut  = c7x::strm_agen<1, vec>::get_adv(pDst);
         __vstore_pred(vpredOut, addrOut, delayVec);
      }
      // Leftover loop: the remaining 0-3 vectors that did not fill a group of four
      for (int32_t counter = 4 * (nVecs / 4); counter < nVecs; counter++) {
         oldVec   = c7x::strm_eng<0, vec>::get_adv();
         newVec   = c7x::strm_eng<1, vec>::get_adv();
         delayVec = newVec + (pWeightVec[counter] * (oldVec - newVec));
         vpredOut = c7x::strm_agen<1, vec>::get_vpred();
         addrOut  = c7x::strm_agen<1, vec>::get_adv(pDst);
         __vstore_pred(vpredOut, addrOut, delayVec);
      }
      __SE0_CLOSE();
      __SE1_CLOSE();
   }
   __SA1_CLOSE();

   // work out the weight at the end of this frame, to carry into the next frame
   dataType endWeight = startWeight * (dataType) pKerPrivArgs->fadeFramePow;

   // Weight is small enough: this fade is finished
   if (endWeight <= (dataType) AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_DONE_THRESHOLD) {
      // A new delay was set during the fade: start the next fade (old = current, current = target)
      if (pKerPrivArgs->targetPending != 0U) {
         // Shift the delays for all channels, one vector of channels at a time
         int32_t *restrict pPrevDelay    = pKerPrivArgs->prevDelay;
         int32_t *restrict pCurrentDelay = pKerPrivArgs->currentDelay;
         int32_t *restrict pTargetDelay  = pKerPrivArgs->targetDelay;
         for (i = 0; i < numChannels; i += intEleCount) {
            __vpred vpredCh  = __mask_int((uint32_t) AUDIOLIB_min(numChannels - i, intEleCount));
            intVec  curDelay = *(intVec *) &pCurrentDelay[i];
            intVec  tgtDelay = *(intVec *) &pTargetDelay[i];
            __vstore_pred(vpredCh, (intVec *) &pPrevDelay[i], curDelay);
            __vstore_pred(vpredCh, (intVec *) &pCurrentDelay[i], tgtDelay);
         }
         pKerPrivArgs->targetPending = 0U;
         endWeight                   = (dataType) 1.0;   // next fade starts fully on the old delay
      }
      // No new delay waiting: go back to the steady (non-fading) path
      else {
         endWeight                = (dataType) 0.0;
         pKerPrivArgs->fadingDone = 1U;
      }
   }

   // Save the weight so the next frame continues the fade from here
   pKerPrivArgs->oldWeight = (double) endWeight;
}

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pDelay,
                                                                  void *restrict pOut,
                                                                  void *restrict pScratch)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci \n");

   // The SE/SA templates prepared in init are loaded next to the pass that uses them

   // Scratch layout: [ fade weight table | output rows (one row per channel) ]
   dataType *restrict pInLocal      = (dataType *) pIn;
   dataType *restrict pOutLocal     = (dataType *) pOut;
   dataType *restrict pDelayLocal   = (dataType *) pDelay;
   dataType *restrict pWeightLocal  = (dataType *) pScratch;
   dataType *restrict pScratchLocal = pWeightLocal + pKerPrivArgs->weightElems;

   // Frame and buffer sizes saved in init
   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  delayBuffSize       = (int32_t) pKerPrivArgs->delayBuffSize;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   uint32_t delayMask           = pKerPrivArgs->delayMask;

   int32_t i, seg;
   int32_t nVecs = 0;

   vec     inVec, delayVec;
   vec    *addrDelay, *addrOut;
   __vpred vpredDelay, vpredOut;

   //split the frame into two parts if it wraps past the end of the circular delay buffer
   // (Linear: never wraps, so part 2 is empty)
   int32_t loopWriteCnt1 = ((delayBuffSize - writeIdx) < numSamples) ? (delayBuffSize - writeIdx) : numSamples;
   int32_t loopWriteCnt2 = numSamples - loopWriteCnt1;

   // Current segment: its sample rows, its first input element and its first delay row element
   int32_t segRows     = loopWriteCnt1;
   int32_t segInOffset = 0;
   int32_t segDelayIdx = writeIdx;

   //write the new input frame into the delay buffer, converting interleaved -> one row per channel
   for (seg = 0; seg < 2; seg++) {
      int32_t numTiles = segRows / eleCount;              // full blocks of eleCount samples
      int32_t tailRows = segRows - (numTiles * eleCount); // samples left after the full blocks

      // Full blocks: the SE transpose turns eleCount interleaved samples into one vector per channel
      if (numTiles > 0) {
         __SE_TEMPLATE_v1 seParamInterleave = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE3_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamInterleave = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET);

         nVecs                   = numTiles * numChannels;
         seParamInterleave.ICNT2 = numTiles;
         saParamInterleave.ICNT2 = numTiles;

         __SE0_OPEN(&pInLocal[segInOffset], seParamInterleave);
         __SA0_OPEN(saParamInterleave);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            inVec      = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[segDelayIdx]);
            __vstore_pred(vpredDelay, addrDelay, inVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }

      // Last partial block: same transpose, the unused lanes are masked off
      if (tailRows > 0) {
         __SE_TEMPLATE_v1 seParamInterleaveT = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE4_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamInterleaveT = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA4_PARAM_OFFSET);

         seParamInterleaveT.ICNT1 = tailRows;
         saParamInterleaveT.ICNT0 = tailRows;

         __SE0_OPEN(&pInLocal[segInOffset + (numTiles * eleCount * strideInElements)], seParamInterleaveT);
         __SA0_OPEN(saParamInterleaveT);
         for (int32_t counter = 0; counter < numChannels; counter++) {
            inVec      = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[segDelayIdx + (numTiles * eleCount)]);
            __vstore_pred(vpredDelay, addrDelay, inVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }

      // Second segment: the rest of the frame from the start of the ring (Linear: empty)
      segRows     = loopWriteCnt2;
      segInOffset = loopWriteCnt1 * strideInElements;
      segDelayIdx = 0;
   }

   // read the delayed samples of each channel into the output rows in the scratch
   nVecs = AUDIOLIB_ceilingDiv(numSamples, eleCount);   // vectors per channel row

   __SE_TEMPLATE_v1 seParamDelay = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamOut   = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

   // Not fading: plain copy of each channel, delayed by its current delay
   if (pKerPrivArgs->fadingDone != 0U) {
      __SA1_OPEN(saParamOut);
      for (i = 0; i < numChannels; i++) {
         // Start reading this channel currentDelay samples behind the write position
         __SE0_OPEN(&pDelayLocal[i * strideDelayElements +
                                 (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->currentDelay[i]) & delayMask)],
                    seParamDelay);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            delayVec = c7x::strm_eng<0, vec>::get_adv();
            vpredOut = c7x::strm_agen<1, vec>::get_vpred();
            addrOut  = c7x::strm_agen<1, vec>::get_adv(pScratchLocal);
            __vstore_pred(vpredOut, addrOut, delayVec);
         }
         __SE0_CLOSE();
      }
      __SA1_CLOSE();
   }
   // Fading: blend from the old delay to the new delay (see the fade helper above)
   else {
      AUDIOLIB_smoothedDelayNChannel_fade_ci<dataType>(pKerPrivArgs, pDelayLocal, pWeightLocal, pScratchLocal, seParamDelay,
                                                       saParamOut, numSamples, numChannels, nVecs,
                                                       strideDelayElements, writeIdx, delayMask);
   }

   //interleave the output rows back into the output buffer (SE transpose, extra channels masked)
   __SE_TEMPLATE_v1 seParamDeinterleave = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE5_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamDeinterleave = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA5_PARAM_OFFSET);

   nVecs = numSamples * AUDIOLIB_ceilingDiv(numChannels, eleCount);
   __SE0_OPEN(pScratchLocal, seParamDeinterleave);
   __SA0_OPEN(saParamDeinterleave);
   for (int32_t counter = 0; counter < nVecs; counter++) {
      inVec    = c7x::strm_eng<0, vec>::get_adv();
      vpredOut = c7x::strm_agen<0, vec>::get_vpred();
      addrOut  = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(vpredOut, addrOut, inVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();

   //get the delay buffer ready for the next frame
   // Linear: shift every channel row left by numSamples, so the newest maxDelay samples become the history
   if (MODE == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
      if (maxDelay > 0) {
         __SE_TEMPLATE_v1 seParamSlide = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamSlide = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET);

         nVecs = numChannels * AUDIOLIB_ceilingDiv(maxDelay, eleCount);
         __SE0_OPEN(&pDelayLocal[numSamples], seParamSlide);
         __SA0_OPEN(saParamSlide);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            delayVec   = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
            __vstore_pred(vpredDelay, addrDelay, delayVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }
   }
   // Circular: no shifting, just move the write position forward by one frame (wraps with the mask)
   else {
      pKerPrivArgs->writeIdx = (int32_t) ((uint32_t) (writeIdx + numSamples) & delayMask);
   }

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pIn,
                                                              void *restrict pDelay,
                                                              void *restrict pOut,
                                                              void *restrict pScratch)
{
   AUDIOLIB_STATUS                          status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayNChannel_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayNChannel_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayNChannel_planar_exec_ci \n");

   __SE_TEMPLATE_v1 seParamIn    = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET);
   __SE_TEMPLATE_v1 seParamDelay = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
   __SE_TEMPLATE_v1 seParamSlide = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamIn    = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamOut   = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamSlide = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamCopy  = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET);

   dataType *restrict pInLocal     = (dataType *) pIn;
   dataType *restrict pOutLocal    = (dataType *) pOut;
   dataType *restrict pDelayLocal  = (dataType *) pDelay;
   dataType *restrict pWeightLocal = (dataType *) pScratch;

   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  delayBuffSize       = (int32_t) pKerPrivArgs->delayBuffSize;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   uint32_t delayMask           = pKerPrivArgs->delayMask;

   int32_t i;
   int32_t nVecs = 0;
   int32_t chDelay, chDelayDiff;

   vec     inVec, delayVec;
   vec    *addrDelay, *addrOut;
   __vpred vpredDelay, vpredOut;

   // Linear Delay Implementation, steady frame: as delayNChannel, the output is copied straight from the
   // history and the pIn buffer (no staging of the frame), then the history is updated
   if ((MODE == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) && (pKerPrivArgs->fadingDone != 0U)) {
      for (i = 0; i < numChannels; i++) {
         chDelay = pKerPrivArgs->currentDelay[i];

         if (chDelay <= numSamples) {
            // Copy data from pDelay buffer to pOut buffer
            nVecs = AUDIOLIB_ceilingDiv(chDelay, eleCount);
            if (nVecs > 0) {
               seParamDelay.ICNT0 = chDelay;
               saParamCopy.ICNT0  = chDelay;

               __SE0_OPEN(&pDelayLocal[i * strideDelayElements + (maxDelay - chDelay)], seParamDelay);
               __SA0_OPEN(saParamCopy);
               for (int32_t counter = 0; counter < nVecs; counter++) {
                  delayVec = c7x::strm_eng<0, vec>::get_adv();

                  vpredOut = c7x::strm_agen<0, vec>::get_vpred();
                  addrOut  = c7x::strm_agen<0, vec>::get_adv(&pOutLocal[i * strideOutElements]);
                  __vstore_pred(vpredOut, addrOut, delayVec);
               }
               __SE0_CLOSE();
               __SA0_CLOSE();
            }

            // Copy data from pIn buffer to pOut buffer
            chDelayDiff = numSamples - chDelay;
            nVecs       = AUDIOLIB_ceilingDiv(chDelayDiff, eleCount);
            if (nVecs > 0) {
               seParamDelay.ICNT0 = chDelayDiff;
               saParamCopy.ICNT0  = chDelayDiff;

               __SE0_OPEN(&pInLocal[i * strideInElements], seParamDelay);
               __SA0_OPEN(saParamCopy);
               for (int32_t counter = 0; counter < nVecs; counter++) {
                  inVec = c7x::strm_eng<0, vec>::get_adv();

                  vpredOut = c7x::strm_agen<0, vec>::get_vpred();
                  addrOut  = c7x::strm_agen<0, vec>::get_adv(&pOutLocal[i * strideOutElements + chDelay]);
                  __vstore_pred(vpredOut, addrOut, inVec);
               }
               __SE0_CLOSE();
               __SA0_CLOSE();
            }
         }
         else {
            // Copy data from pDelay buffer to pOut buffer
            nVecs              = AUDIOLIB_ceilingDiv(numSamples, eleCount);
            seParamDelay.ICNT0 = numSamples;
            saParamCopy.ICNT0  = numSamples;

            __SE0_OPEN(&pDelayLocal[i * strideDelayElements + (maxDelay - chDelay)], seParamDelay);
            __SA0_OPEN(saParamCopy);
            for (int32_t counter = 0; counter < nVecs; counter++) {
               delayVec = c7x::strm_eng<0, vec>::get_adv();

               vpredOut = c7x::strm_agen<0, vec>::get_vpred();
               addrOut  = c7x::strm_agen<0, vec>::get_adv(&pOutLocal[i * strideOutElements]);
               __vstore_pred(vpredOut, addrOut, delayVec);
            }
            __SE0_CLOSE();
            __SA0_CLOSE();
         }
      }


      // History: the last maxDelay samples of [history | frame], all channels in one 2D stream each
      if (maxDelay > numSamples) {
         // Left Shift the delay rows by numSamples
         nVecs              = numChannels * AUDIOLIB_ceilingDiv(maxDelay - numSamples, eleCount);
         seParamSlide.ICNT0 = maxDelay - numSamples;
         saParamSlide.ICNT0 = maxDelay - numSamples;

         __SE0_OPEN(&pDelayLocal[numSamples], seParamSlide);
         __SA0_OPEN(saParamSlide);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            delayVec   = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
            __vstore_pred(vpredDelay, addrDelay, delayVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();

         // Copy data from pIn buffer to the end of the history
         nVecs           = numChannels * AUDIOLIB_ceilingDiv(numSamples, eleCount);
         seParamIn.ICNT0 = numSamples;
         saParamIn.ICNT0 = numSamples;

         __SE0_OPEN(pInLocal, seParamIn);
         __SA0_OPEN(saParamIn);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            inVec      = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[maxDelay - numSamples]);
            __vstore_pred(vpredDelay, addrDelay, inVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }
      else if (maxDelay > 0) {
         // Copy the last maxDelay samples of the pIn buffer to the history
         nVecs           = numChannels * AUDIOLIB_ceilingDiv(maxDelay, eleCount);
         seParamIn.ICNT0 = maxDelay;
         saParamIn.ICNT0 = maxDelay;

         __SE0_OPEN(&pInLocal[numSamples - maxDelay], seParamIn);
         __SA0_OPEN(saParamIn);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            inVec      = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
            __vstore_pred(vpredDelay, addrDelay, inVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }
      else {
         /* maxDelay 0: no history */
      }
   }
   // Fading frame (both modes) and Circular Delay: the frame is written into the delay rows and
   // every tap is read from there
   else {
      /* The frame at writeIdx, Circular: split where it crosses the ring's end (Linear: the row holds
         the whole frame after maxDelay, loopWriteCnt2 is 0). */
      int32_t loopWriteCnt1 = ((delayBuffSize - writeIdx) < numSamples) ? (delayBuffSize - writeIdx) : numSamples;
      int32_t loopWriteCnt2 = numSamples - loopWriteCnt1;

      // Copy data from pIn buffer to pDelay buffer at writeIdx
      nVecs           = numChannels * AUDIOLIB_ceilingDiv(loopWriteCnt1, eleCount);
      seParamIn.ICNT0 = loopWriteCnt1;
      saParamIn.ICNT0 = loopWriteCnt1;

      __SE0_OPEN(pInLocal, seParamIn);
      __SA0_OPEN(saParamIn);
      for (int32_t counter = 0; counter < nVecs; counter++) {
         inVec      = c7x::strm_eng<0, vec>::get_adv();
         vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
         addrDelay  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[writeIdx]);
         __vstore_pred(vpredDelay, addrDelay, inVec);
      }
      __SE0_CLOSE();
      __SA0_CLOSE();

      if (loopWriteCnt2 > 0) {
         nVecs           = numChannels * AUDIOLIB_ceilingDiv(loopWriteCnt2, eleCount);
         seParamIn.ICNT0 = loopWriteCnt2;
         saParamIn.ICNT0 = loopWriteCnt2;

         __SE0_OPEN(&pInLocal[loopWriteCnt1], seParamIn);
         __SA0_OPEN(saParamIn);
         for (int32_t counter = 0; counter < nVecs; counter++) {
            inVec      = c7x::strm_eng<0, vec>::get_adv();
            vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
            addrDelay  = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
            __vstore_pred(vpredDelay, addrDelay, inVec);
         }
         __SE0_CLOSE();
         __SA0_CLOSE();
      }

      nVecs = AUDIOLIB_ceilingDiv(numSamples, eleCount);

      if (pKerPrivArgs->fadingDone != 0U) {
         // Copy data from pDelay buffer to pOut buffer, delayed by currentDelay
         __SA1_OPEN(saParamOut);
         for (i = 0; i < numChannels; i++) {
            __SE0_OPEN(&pDelayLocal[i * strideDelayElements +
                                    (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->currentDelay[i]) & delayMask)],
                       seParamDelay);
            for (int32_t counter = 0; counter < nVecs; counter++) {
               delayVec = c7x::strm_eng<0, vec>::get_adv();
               vpredOut = c7x::strm_agen<1, vec>::get_vpred();
               addrOut  = c7x::strm_agen<1, vec>::get_adv(pOutLocal);
               __vstore_pred(vpredOut, addrOut, delayVec);
            }
            __SE0_CLOSE();
         }
         __SA1_CLOSE();
      }
      else {
         AUDIOLIB_smoothedDelayNChannel_fade_ci<dataType>(pKerPrivArgs, pDelayLocal, pWeightLocal, pOutLocal, seParamDelay,
                                                          saParamOut, numSamples, numChannels, nVecs,
                                                          strideDelayElements, writeIdx, delayMask);
      }


      // Linear Delay Implementation
      if (MODE == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR) {
         // Left Shift the delay rows by numSamples: the last maxDelay samples become the history
         if (maxDelay > 0) {
            nVecs = numChannels * AUDIOLIB_ceilingDiv(maxDelay, eleCount);
            __SE0_OPEN(&pDelayLocal[numSamples], seParamSlide);
            __SA0_OPEN(saParamSlide);
            for (int32_t counter = 0; counter < nVecs; counter++) {
               delayVec   = c7x::strm_eng<0, vec>::get_adv();
               vpredDelay = c7x::strm_agen<0, vec>::get_vpred();
               addrDelay  = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
               __vstore_pred(vpredDelay, addrDelay, delayVec);
            }
            __SE0_CLOSE();
            __SA0_CLOSE();
         }
      }
      // Circular Delay Implementation
      else {
         pKerPrivArgs->writeIdx = (int32_t) ((uint32_t) (writeIdx + numSamples) & delayMask);
      }
   }

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pDelay, void *restrict pOut, void *restrict pScratch);
