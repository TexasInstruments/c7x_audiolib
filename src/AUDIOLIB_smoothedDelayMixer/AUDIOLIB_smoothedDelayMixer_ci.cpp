// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_smoothedDelayMixer_priv.h"

/*
 * bufPblock slots:
 *   SE0 / SA0  planar input into the delay rows
 *   SE1        one delayed tap of one input channel, along its delay row
 *        SA1   the scratch tap row (cross-fade)
 *   SE2 / SA2  Linear Delay: left shift of the delay rows (end of frame)
 *   SE3 / SA3  interleaved input into the delay rows, whole tiles of eleCount sample rows
 *   SE4 / SA4  interleaved input into the delay rows, the partial last tile
 *   SE5 / SA5  interleaved output: output staging rows (scratch) to the output buffer
 *   SE6        one row read linearly: the scratch tap row, or an output row read back to add to it
 * init_ci fills the slots 0, 1, 2, 6; interleave_init_ci fills 1 to 6 (no SE0 / SA0).
 */
#define SE_PARAM_BASE (0x0000)
#define SE_SE0_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SE1_PARAM_OFFSET (SE_SE0_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE2_PARAM_OFFSET (SE_SE1_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE3_PARAM_OFFSET (SE_SE2_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE4_PARAM_OFFSET (SE_SE3_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE5_PARAM_OFFSET (SE_SE4_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE6_PARAM_OFFSET (SE_SE5_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA0_PARAM_OFFSET (SE_SE6_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PARAM_OFFSET (SE_SA0_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA2_PARAM_OFFSET (SE_SA1_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA3_PARAM_OFFSET (SE_SA2_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA4_PARAM_OFFSET (SE_SA3_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA5_PARAM_OFFSET (SE_SA4_PARAM_OFFSET + SA_PARAM_SIZE)

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_init_ci(AUDIOLIB_kernelHandle         handle,
                                                               const AUDIOLIB_bufParams2D_t *bufParamsIn,
                                                               const AUDIOLIB_bufParams2D_t *bufParamsDelay,
                                                               const AUDIOLIB_bufParams2D_t *bufParamsOut,
                                                               const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_interleave_init_ci \n");

   (void) bufParamsOut; /* sizes were stored in the handle by init() */
   (void) pKerInitArgs;

   uint32_t mode                = pKerPrivArgs->mode;
   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  inChannels          = (int32_t) pKerPrivArgs->inChannels;
   int32_t  outChannels         = (int32_t) pKerPrivArgs->outChannels;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  outLanes            = (outChannels < eleCount) ? outChannels : eleCount;
   int32_t  numOutBlocks        = AUDIOLIB_ceilingDiv(outChannels, eleCount);
   uint8_t *pBlock              = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamDelay        = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamRow          = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamRow          = __gen_SA_TEMPLATE_v1();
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
   seParamRow.ELETYPE          = SE_ELETYPE;
   seParamRow.VECLEN           = SE_VECLEN;
   seParamSlide.ELETYPE        = SE_ELETYPE;
   seParamSlide.VECLEN         = SE_VECLEN;
   seParamInterleave.ELETYPE   = SE_ELETYPE;
   seParamInterleave.VECLEN    = SE_VECLEN;
   seParamInterleaveT.ELETYPE  = SE_ELETYPE;
   seParamInterleaveT.VECLEN   = SE_VECLEN;
   seParamDeinterleave.ELETYPE = SE_ELETYPE;
   seParamDeinterleave.VECLEN  = SE_VECLEN;

   saParamRow.VECLEN          = SA_VECLEN;
   saParamSlide.VECLEN        = SA_VECLEN;
   saParamInterleave.VECLEN   = SA_VECLEN;
   saParamInterleaveT.VECLEN  = SA_VECLEN;
   saParamDeinterleave.VECLEN = SA_VECLEN;

   /* One tap of one input channel, numSamples samples along its delay row. */
   seParamDelay.DIMFMT = __SE_DIMFMT_1D;
   seParamDelay.ICNT0  = numSamples;

   /* The scratch tap row and the output rows are never in a ring, so they get their own linear template. */
   seParamRow.DIMFMT = __SE_DIMFMT_1D;
   seParamRow.ICNT0  = numSamples;
   saParamRow.DIMFMT = __SA_DIMFMT_1D;
   saParamRow.ICNT0  = numSamples;

   /* The transpose granule is the element size (as delayNChannel). */
   const __SE_TRANSPOSE seTranspose =
       (bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? __SE_TRANSPOSE_64BIT : __SE_TRANSPOSE_32BIT;
   seParamInterleave.TRANSPOSE   = seTranspose;
   seParamInterleaveT.TRANSPOSE  = seTranspose;
   seParamDeinterleave.TRANSPOSE = seTranspose;

   /* Interleaved input into the delay rows, whole tiles of eleCount sample rows: one vector is one
      channel for eleCount consecutive samples. ICNT2 (tiles) is set per segment in exec. */
   seParamInterleave.DIMFMT = __SE_DIMFMT_3D;
   seParamInterleave.ICNT0  = inChannels;
   seParamInterleave.ICNT1  = eleCount;
   seParamInterleave.DIM1   = strideInElements;
   seParamInterleave.ICNT2  = 1;
   seParamInterleave.DIM2   = eleCount * strideInElements;
   saParamInterleave.DIMFMT = __SA_DIMFMT_3D;
   saParamInterleave.ICNT0  = eleCount;
   saParamInterleave.ICNT1  = inChannels;
   saParamInterleave.DIM1   = strideDelayElements;
   saParamInterleave.ICNT2  = 1;
   saParamInterleave.DIM2   = eleCount;

   /* Interleaved input, the partial last tile of tailRows < eleCount sample rows: one vector per
      channel; ICNT1 / ICNT0 = tailRows is set in exec, so the SA predicate masks the other lanes. */
   seParamInterleaveT.DIMFMT = __SE_DIMFMT_2D;
   seParamInterleaveT.ICNT0  = inChannels;
   seParamInterleaveT.ICNT1  = 1;
   seParamInterleaveT.DIM1   = strideInElements;
   saParamInterleaveT.DIMFMT = __SA_DIMFMT_2D;
   saParamInterleaveT.ICNT0  = 1;
   saParamInterleaveT.ICNT1  = inChannels;
   saParamInterleaveT.DIM1   = strideDelayElements;

   /* Output staging rows -> interleaved output buffer by transpose; DECDIM masks the channels past
      outChannels of the last block of lanes. */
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
   saParamDeinterleave.DECDIM1_WIDTH = outChannels;

   // Linear Delay Parameters
   if (mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
      /* Left shift: in every delay row, samples [numSamples, numSamples + maxDelay) move to
         [0, maxDelay). Not used when maxDelay is 0. */
      seParamSlide.DIMFMT = __SE_DIMFMT_2D;
      seParamSlide.ICNT0  = (maxDelay > 0) ? maxDelay : 1;
      seParamSlide.ICNT1  = inChannels;
      seParamSlide.DIM1   = strideDelayElements;
      saParamSlide.DIMFMT = __SA_DIMFMT_2D;
      saParamSlide.ICNT0  = seParamSlide.ICNT0;
      saParamSlide.ICNT1  = inChannels;
      saParamSlide.DIM1   = strideDelayElements;
   }
   // Circular Delay Parameters
   else if (mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) {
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
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET) = seParamRow;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = saParamRow;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET) = saParamSlide;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET) = saParamInterleave;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA4_PARAM_OFFSET) = saParamInterleaveT;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA5_PARAM_OFFSET) = saParamDeinterleave;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_init_ci<float>(AUDIOLIB_kernelHandle                       handle,
                                                      const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                                      const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                                      const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                                      const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_init_ci<double>(AUDIOLIB_kernelHandle                       handle,
                                                       const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                                       const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                                       const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                                       const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_init_ci(AUDIOLIB_kernelHandle                       handle,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                                    const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_init_ci \n");

   (void) bufParamsIn; /* sizes were stored in the handle by init() */
   (void) bufParamsOut;
   (void) pKerInitArgs;

   uint32_t mode                = pKerPrivArgs->mode;
   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  inChannels          = (int32_t) pKerPrivArgs->inChannels;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   uint8_t *pBlock              = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamIn    = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamIn    = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamDelay = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamRow   = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamRow   = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamSlide = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamSlide = __gen_SA_TEMPLATE_v1();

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
   seParamRow.ELETYPE   = SE_ELETYPE;
   seParamRow.VECLEN    = SE_VECLEN;
   seParamSlide.ELETYPE = SE_ELETYPE;
   seParamSlide.VECLEN  = SE_VECLEN;

   saParamIn.VECLEN    = SA_VECLEN;
   saParamRow.VECLEN   = SA_VECLEN;
   saParamSlide.VECLEN = SA_VECLEN;

   /* Input channel rows -> delay rows, all channels in one 2D stream. ICNT0 is set per segment in
      exec (Circular: the frame is split where it crosses the ring's end). */
   seParamIn.DIMFMT = __SE_DIMFMT_2D;
   seParamIn.ICNT0  = numSamples;
   seParamIn.ICNT1  = inChannels;
   seParamIn.DIM1   = strideInElements;
   saParamIn.DIMFMT = __SA_DIMFMT_2D;
   saParamIn.ICNT0  = numSamples;
   saParamIn.ICNT1  = inChannels;
   saParamIn.DIM1   = strideDelayElements;

   /* One tap of one input channel, numSamples samples along its delay row. */
   seParamDelay.DIMFMT = __SE_DIMFMT_1D;
   seParamDelay.ICNT0  = numSamples;

   /* The scratch tap row and the output rows are never in a ring, so they get their own linear template. */
   seParamRow.DIMFMT = __SE_DIMFMT_1D;
   seParamRow.ICNT0  = numSamples;
   saParamRow.DIMFMT = __SA_DIMFMT_1D;
   saParamRow.ICNT0  = numSamples;

   // Linear Delay Parameters
   if (mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
      /* Left shift: in every delay row, samples [numSamples, numSamples + maxDelay) move to
         [0, maxDelay). Not used when maxDelay is 0. */
      seParamSlide.DIMFMT = __SE_DIMFMT_2D;
      seParamSlide.ICNT0  = (maxDelay > 0) ? maxDelay : 1;
      seParamSlide.ICNT1  = inChannels;
      seParamSlide.DIM1   = strideDelayElements;
      saParamSlide.DIMFMT = __SA_DIMFMT_2D;
      saParamSlide.ICNT0  = seParamSlide.ICNT0;
      saParamSlide.ICNT1  = inChannels;
      saParamSlide.DIM1   = strideDelayElements;
   }
   // Circular Delay Parameters
   else if (mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) {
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
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET) = seParamRow;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET) = saParamIn;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = saParamRow;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET) = saParamSlide;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_init_ci<float>(AUDIOLIB_kernelHandle                       handle,
                                           const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                           const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                           const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                           const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_init_ci<double>(AUDIOLIB_kernelHandle                       handle,
                                            const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                            const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                            const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                            const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

/* Copy rows: SE0 reads through seParam, SA0 stores through saParam. pDst is not restrict: the Linear slide
   copies inside one delay row, safe only because the stores trail the reads (dst below src). */
template <typename dataType>
/* Forced: every copy site keeps its own pipelined loop, with no call or template copy on the stack. */
static inline __attribute__((always_inline)) void AUDIOLIB_smoothedDelayMixer_rowCopy_ci(const dataType  *pSrc,
                                                                                         __SE_TEMPLATE_v1 seParam,
                                                                                         __SA_TEMPLATE_v1 saParam,
                                                                                         dataType        *pDst,
                                                                                         int32_t          nVecs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   __SE0_OPEN(pSrc, seParam);
   __SA0_OPEN(saParam);
#pragma MUST_ITERATE(1, , 1)
   for (int32_t counter = 0; counter < nVecs; counter++) {
      vec     rowVec   = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpredOut = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addrOut  = c7x::strm_agen<0, vec>::get_adv(pDst);
      __vstore_pred(vpredOut, addrOut, rowVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();
}

/* Planar input frame into the delay rows at writeIdx. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_writePlanar_ci(uint8_t *pBlock,
                                                              dataType *restrict pInLocal,
                                                              dataType *restrict pDelayLocal,
                                                              int32_t numSamples,
                                                              int32_t numChannels,
                                                              int32_t delayBuffSize,
                                                              int32_t writeIdx)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;

   __SE_TEMPLATE_v1 seParamIn = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamIn = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET);

   /* The frame at writeIdx, Circular: split where it crosses the ring's end (Linear: the row holds
      the whole frame after maxDelay, loopWriteCnt2 is 0). */
   int32_t loopWriteCnt1 = ((delayBuffSize - writeIdx) < numSamples) ? (delayBuffSize - writeIdx) : numSamples;
   int32_t loopWriteCnt2 = numSamples - loopWriteCnt1;

   // At least one vector: init checks numSamples, inChannels >= 1, and loopWriteCnt1 >= 1 in both modes
   seParamIn.ICNT0 = loopWriteCnt1;
   saParamIn.ICNT0 = loopWriteCnt1;
   AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(pInLocal, seParamIn, saParamIn, &pDelayLocal[writeIdx],
                                                    numChannels * AUDIOLIB_ceilingDiv(loopWriteCnt1, eleCount));

   if (loopWriteCnt2 > 0) {
      seParamIn.ICNT0 = loopWriteCnt2;
      saParamIn.ICNT0 = loopWriteCnt2;
      AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pInLocal[loopWriteCnt1], seParamIn, saParamIn, pDelayLocal,
                                                       numChannels * AUDIOLIB_ceilingDiv(loopWriteCnt2, eleCount));
   }
}

/* Interleaved input frame into the delay rows at writeIdx, converting interleaved -> one row per channel. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_writeInterleaved_ci(uint8_t *pBlock,
                                                                   dataType *restrict pInLocal,
                                                                   dataType *restrict pDelayLocal,
                                                                   int32_t numSamples,
                                                                   int32_t numChannels,
                                                                   int32_t strideInElements,
                                                                   int32_t delayBuffSize,
                                                                   int32_t writeIdx)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;

   int32_t seg;

   // split the frame into two parts if it wraps past the end of the circular delay buffer
   //  (Linear: never wraps, so part 2 is empty)
   int32_t loopWriteCnt1 = ((delayBuffSize - writeIdx) < numSamples) ? (delayBuffSize - writeIdx) : numSamples;
   int32_t loopWriteCnt2 = numSamples - loopWriteCnt1;

   // Current segment: its sample rows, its first input element and its first delay row element
   int32_t segRows     = loopWriteCnt1;
   int32_t segInOffset = 0;
   int32_t segDelayIdx = writeIdx;

   for (seg = 0; seg < 2; seg++) {
      int32_t numTiles = segRows / eleCount;              // full blocks of eleCount samples
      int32_t tailRows = segRows - (numTiles * eleCount); // samples left after the full blocks

      // Full blocks: the SE transpose turns eleCount interleaved samples into one vector per channel
      if (numTiles > 0) {
         __SE_TEMPLATE_v1 seParamInterleave = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE3_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamInterleave = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET);

         seParamInterleave.ICNT2 = numTiles;
         saParamInterleave.ICNT2 = numTiles;
         AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pInLocal[segInOffset], seParamInterleave, saParamInterleave,
                                                          &pDelayLocal[segDelayIdx], numTiles * numChannels);
      }

      // Last partial block: same transpose, the unused lanes are masked off
      if (tailRows > 0) {
         __SE_TEMPLATE_v1 seParamInterleaveT = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE4_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamInterleaveT = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA4_PARAM_OFFSET);

         seParamInterleaveT.ICNT1 = tailRows;
         saParamInterleaveT.ICNT0 = tailRows;
         AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(
             &pInLocal[segInOffset + (numTiles * eleCount * strideInElements)], seParamInterleaveT, saParamInterleaveT,
             &pDelayLocal[segDelayIdx + (numTiles * eleCount)], numChannels);
      }

      // Second segment: the rest of the frame from the start of the ring (Linear: empty)
      segRows     = loopWriteCnt2;
      segInOffset = loopWriteCnt1 * strideInElements;
      segDelayIdx = 0;
   }
}

/* table[t] = weight0 lane * c^(t - lane): four vectors are built in parallel so the multiplies don't wait
   on each other. Holds the fade weight, shared by every path whose delay moves. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_powTable_ci(dataType *restrict pTable,
                                                           typename c7x::make_full_vector<dataType>::type weight0,
                                                           dataType                                       vecStepS,
                                                           dataType                                       quadStepS,
                                                           int32_t                                        numQuads)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   vec vecStep              = (vec) vecStepS;
   vec quadStep             = (vec) quadStepS;
   vec weight1              = weight0 * vecStep;
   vec weight2              = weight1 * vecStep;
   vec weight3              = weight2 * vecStep;
   vec *restrict pWeightVec = (vec *) pTable;

   // Store the weights into the scratch table, four vectors at a time
#pragma MUST_ITERATE(1, , 1)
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
}

/* Fade one path from its old tap to its new tap: out = new + w * (old - new), written to pDst. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_crossFade_ci(const dataType *pOld,
                                                            const dataType *pNew,
                                                            dataType *restrict pWeightLocal,
                                                            dataType *restrict pDst,
                                                            __SE_TEMPLATE_v1 seParamDelay,
                                                            __SA_TEMPLATE_v1 saParamOut,
                                                            int32_t          nVecs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   vec     delayVec, oldVec, newVec;
   vec    *addrOut;
   __vpred vpredOut;

   vec *restrict pWeightVec = (vec *) pWeightLocal;

   __SA1_OPEN(saParamOut);
   // SE0 reads this path's samples at the old delay, SE1 at the new delay
   __SE0_OPEN(pOld, seParamDelay);
   __SE1_OPEN(pNew, seParamDelay);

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
#pragma MUST_ITERATE(0, 3, 1)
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
   __SA1_CLOSE();
}

/* One output vector of one path. ACCUMULATE: every path after an output's first adds to the partial sum
   (read back by SE1 from the row that SA0 is not storing to), so the output rows need no zero fill. */
template <typename dataType, bool ACCUMULATE>
/* Forced: a call left in the mix loops would stop them from software-pipelining. */
static inline __attribute__((always_inline)) void
AUDIOLIB_smoothedDelayMixer_mixVec_ci(dataType *restrict pDst, typename c7x::make_full_vector<dataType>::type gainVec)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   vec mixVec = c7x::strm_eng<0, vec>::get_adv() * gainVec;
   if (ACCUMULATE) {
      mixVec = mixVec + c7x::strm_eng<1, vec>::get_adv();
   }
   __vpred vpredOut = c7x::strm_agen<0, vec>::get_vpred();
   vec    *addrOut  = c7x::strm_agen<0, vec>::get_adv(pDst);
   __vstore_pred(vpredOut, addrOut, mixVec);
}

/* One path whose gain holds for the whole frame. With the tap straight from the delay row this is the
   fused steady loop: read the tap, multiply by the gain, store or add into the output row. */
template <typename dataType, bool ACCUMULATE>
static inline void AUDIOLIB_smoothedDelayMixer_mixDirect_ci(const dataType  *pSrc,
                                                            __SE_TEMPLATE_v1 seParamSrc,
                                                            const dataType  *pPrev,
                                                            __SE_TEMPLATE_v1 seParamRow,
                                                            dataType *restrict pDst,
                                                            __SA_TEMPLATE_v1 saParamDst,
                                                            dataType         gain,
                                                            int32_t          nVecs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const vec gainVec = (vec) gain;

   __SE0_OPEN(pSrc, seParamSrc);
   if (ACCUMULATE) {
      // Opened per path: the open's fence makes the previous path's stores to this row visible
      __SE1_OPEN(pPrev, seParamRow);
   }
   __SA0_OPEN(saParamDst);

#pragma MUST_ITERATE(1, , 1)
   for (int32_t counter = 0; counter < nVecs; counter++) {
      AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, gainVec);
   }

   __SE0_CLOSE();
   if (ACCUMULATE) {
      __SE1_CLOSE();
   }
   __SA0_CLOSE();
}

/* One path whose gain moves this frame: g[t] = target + (gain0 - target) * c^(t+1). The decay is kept in
   four register chains (as gainNChTrimSmoothing), so each chain's multiply has a whole quad to complete. */
template <typename dataType, bool ACCUMULATE>
static inline void AUDIOLIB_smoothedDelayMixer_mixRamp_ci(const dataType  *pSrc,
                                                          __SE_TEMPLATE_v1 seParamSrc,
                                                          const dataType  *pPrev,
                                                          __SE_TEMPLATE_v1 seParamRow,
                                                          dataType *restrict pDst,
                                                          __SA_TEMPLATE_v1                               saParamDst,
                                                          typename c7x::make_full_vector<dataType>::type lanePow,
                                                          dataType                                       vecStepS,
                                                          dataType                                       quadStepS,
                                                          dataType                                       gainTarget,
                                                          dataType                                       gainDelta,
                                                          int32_t                                        nVecs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const vec     vTarget      = (vec) gainTarget;
   const vec     vecStep      = (vec) vecStepS;
   const vec     quadStep     = (vec) quadStepS;
   const int32_t numFullQuads = nVecs / 4;
   const int32_t numLeft      = nVecs - (4 * numFullQuads);

   /* Four independent decay chains (gain0 - target) * c^(t + 1), one per vector of a group; lane l of
      vector j starts at c^(l + 1) * c^(jL). */
   vec vDecay0 = ((vec) gainDelta) * lanePow;
   vec vDecay1 = vDecay0 * vecStep;
   vec vDecay2 = vDecay1 * vecStep;
   vec vDecay3 = vDecay2 * vecStep;

   __SE0_OPEN(pSrc, seParamSrc);
   if (ACCUMULATE) {
      // Opened per path: the open's fence makes the previous path's stores to this row visible
      __SE1_OPEN(pPrev, seParamRow);
   }
   __SA0_OPEN(saParamDst);

   // Guarded: a row shorter than four vectors has no full quad, and MUST_ITERATE(1) would run the body once
   if (numFullQuads > 0) {
#pragma MUST_ITERATE(1, , 1)
      for (int32_t grp = 0; grp < numFullQuads; grp++) {
         AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay0 + vTarget);
         AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay1 + vTarget);
         AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay2 + vTarget);
         AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay3 + vTarget);

         vDecay0 = vDecay0 * quadStep;
         vDecay1 = vDecay1 * quadStep;
         vDecay2 = vDecay2 * quadStep;
         vDecay3 = vDecay3 * quadStep;
      }
   }

   /* The 0-3 vectors past the last full quad; their chains already sit on them. Not a padded quad: the tap
      stream ends at nVecs and the frame-wide SA0 would move into the next path's row. */
   if (numLeft > 0) {
      AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay0 + vTarget);
   }
   if (numLeft > 1) {
      AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay1 + vTarget);
   }
   if (numLeft > 2) {
      AUDIOLIB_smoothedDelayMixer_mixVec_ci<dataType, ACCUMULATE>(pDst, vDecay2 + vTarget);
   }

   __SE0_CLOSE();
   if (ACCUMULATE) {
      __SE1_CLOSE();
   }
   __SA0_CLOSE();
}

/* Provisional steady-gain rule, pending the user's decision (design notes): exact equality keeps a held
   gain within rounding of the natural C recurrence. */
static inline bool AUDIOLIB_smoothedDelayMixer_gainSteady(const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                          int32_t                                     p)
{
   return pKerPrivArgs->currentGain[p] == pKerPrivArgs->targetGain[p];
}

/* Frame end of a fade: from the weight at the frame's end, keep fading, start the pending fade or go steady. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_fadeEnd_ci(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                          int32_t                               numPaths)
{
   typedef c7x::make_full_vector<int32_t>::type intVec; /* per-path delays at the fade end */
   const int32_t                                intEleCount = c7x::element_count_of<intVec>::value;

   int32_t i;

   dataType startWeight = (dataType) pKerPrivArgs->oldWeight;

   // work out the weight at the end of this frame, to carry into the next frame
   dataType endWeight = startWeight * (dataType) pKerPrivArgs->fadeFramePow;

   // Weight is small enough: this fade is finished
   if (endWeight <= (dataType) AUDIOLIB_SMOOTHEDDELAYMIXER_FADE_DONE_THRESHOLD) {
      // A new delay was set during the fade: start the next fade (old = current, current = target)
      if (pKerPrivArgs->targetPending != 0U) {
         // Shift the delays for all paths, one vector of paths at a time
         int32_t *restrict pPrevDelay    = pKerPrivArgs->prevDelay;
         int32_t *restrict pCurrentDelay = pKerPrivArgs->currentDelay;
         int32_t *restrict pTargetDelay  = pKerPrivArgs->targetDelay;
#pragma MUST_ITERATE(1, , 1)
         for (i = 0; i < numPaths; i += intEleCount) {
            __vpred vpredCh = __mask_int((uint32_t) AUDIOLIB_min(numPaths - i, intEleCount));
            // Masked like the stores: the last vector must not read past numPaths
            intVec curDelay = __vload_pred(vpredCh, (intVec *) &pCurrentDelay[i]);
            intVec tgtDelay = __vload_pred(vpredCh, (intVec *) &pTargetDelay[i]);
            __vstore_pred(vpredCh, (intVec *) &pPrevDelay[i], curDelay);
            __vstore_pred(vpredCh, (intVec *) &pCurrentDelay[i], tgtDelay);
         }
         pKerPrivArgs->targetPending = 0U;
         endWeight                   = (dataType) 1.0; // next fade starts fully on the old delay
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

/* The gain of the frame's last sample, carried into the next frame. Called right after the path's ramp: each
   path is mixed once per frame, so no later loop of this frame reads the frame-start gain again. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_gainFrameEnd(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                            int32_t                               p,
                                                            dataType                              gainTarget,
                                                            dataType                              gainDelta)
{
   pKerPrivArgs->currentGain[p] = AUDIOLIB_smoothedDelayMixer_gainSettle(
       (double) (gainTarget + (gainDelta * (dataType) pKerPrivArgs->gainFramePow)), pKerPrivArgs->targetGain[p]);
}

/* One path's mix into its destination row: a held gain is a plain multiply, a moving gain a ramp. The first
   input of an output stores its result, the others add to the partial sum in pPrev (no zero fill). */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_mixPath_ci(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                          int32_t                               p,
                                                          int32_t                               i,
                                                          const dataType                       *pSrc,
                                                          __SE_TEMPLATE_v1                      seParamSrc,
                                                          const dataType                       *pPrev,
                                                          __SE_TEMPLATE_v1                      seParamRow,
                                                          dataType *restrict pDst,
                                                          __SA_TEMPLATE_v1 saParamRow,
                                                          int32_t          nVecs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   if (AUDIOLIB_smoothedDelayMixer_gainSteady(pKerPrivArgs, p)) {
      const dataType gain = (dataType) pKerPrivArgs->currentGain[p];
      if (i == 0) {
         AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, false>(pSrc, seParamSrc, pPrev, seParamRow, pDst,
                                                                   saParamRow, gain, nVecs);
      }
      else {
         AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, true>(pSrc, seParamSrc, pPrev, seParamRow, pDst, saParamRow,
                                                                  gain, nVecs);
      }
   }
   else {
      const vec      gainLanePow  = *stov_ptr(vec, (dataType *) pKerPrivArgs->gainLanePow);
      const dataType gainVecStep  = (dataType) pKerPrivArgs->gainVecStep;
      const dataType gainQuadStep = (dataType) pKerPrivArgs->gainQuadStep;
      const dataType gainTarget   = (dataType) pKerPrivArgs->targetGain[p];
      const dataType gainDelta    = (dataType) pKerPrivArgs->currentGain[p] - gainTarget;
      if (i == 0) {
         AUDIOLIB_smoothedDelayMixer_mixRamp_ci<dataType, false>(pSrc, seParamSrc, pPrev, seParamRow, pDst, saParamRow,
                                                                 gainLanePow, gainVecStep, gainQuadStep, gainTarget,
                                                                 gainDelta, nVecs);
      }
      else {
         AUDIOLIB_smoothedDelayMixer_mixRamp_ci<dataType, true>(pSrc, seParamSrc, pPrev, seParamRow, pDst, saParamRow,
                                                                gainLanePow, gainVecStep, gainQuadStep, gainTarget,
                                                                gainDelta, nVecs);
      }
      AUDIOLIB_smoothedDelayMixer_gainFrameEnd<dataType>(pKerPrivArgs, p, gainTarget, gainDelta);
   }
}

/* Frame with no delay moving (fadingDone): every tap is read straight from its delay row.
   Ping-pong: the last input stores to the output row, the one before to the ping row, and so on back, so
   SE1 always reads a row that SA0 is not storing to. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_directDelayMix_ci(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                                 dataType *restrict pDelayLocal,
                                                                 dataType *restrict pOutRows,
                                                                 int32_t outRowStride,
                                                                 dataType *restrict pPingLocal,
                                                                 int32_t writeIdx)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   const int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   const int32_t  inChannels          = (int32_t) pKerPrivArgs->inChannels;
   const int32_t  outChannels         = (int32_t) pKerPrivArgs->outChannels;
   const int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   const uint32_t delayMask           = pKerPrivArgs->delayMask;
   const int32_t  nVecs               = AUDIOLIB_ceilingDiv(numSamples, eleCount); // vectors per row

   const __SE_TEMPLATE_v1 seParamDelay = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
   const __SE_TEMPLATE_v1 seParamRow   = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET);
   const __SA_TEMPLATE_v1 saParamRow   = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

   for (int32_t m = 0; m < outChannels; m++) {
      dataType *pOutRow = &pOutRows[m * outRowStride];

      for (int32_t i = 0; i < inChannels; i++) {
         const int32_t p        = AUDIOLIB_smoothedDelayMixer_pathIdx(m, inChannels, i);
         const bool    dstIsOut = (((inChannels - 1 - i) & 1) == 0);
         dataType     *pDst     = dstIsOut ? pOutRow : pPingLocal;
         dataType     *pPrev    = dstIsOut ? pPingLocal : pOutRow;

         const int32_t   newIdx = (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->currentDelay[p]) & delayMask);
         const dataType *pSrc   = &pDelayLocal[(i * strideDelayElements) + newIdx];

         AUDIOLIB_smoothedDelayMixer_mixPath_ci<dataType>(pKerPrivArgs, p, i, pSrc, seParamDelay, pPrev, seParamRow,
                                                          pDst, saParamRow, nVecs);
      }
   }
}

/* True when no delay fade runs and every gain is steady: each tap is then read from the history and the
   input row directly, so the frame never has to go into the delay row. */
static inline bool AUDIOLIB_smoothedDelayMixer_directLinearOk(const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs)
{
   bool ok = (pKerPrivArgs->fadingDone != 0U);

   if (ok) {
      const int32_t numPaths   = (int32_t) (pKerPrivArgs->inChannels * pKerPrivArgs->outChannels);
      const double *pCurGain   = pKerPrivArgs->currentGain;
      const double *pTgtGain   = pKerPrivArgs->targetGain;
      int32_t       numBlocked = 0;

      // Counted with no early exit so the scan pipelines: it runs on every Linear frame, over all paths
#pragma MUST_ITERATE(1, , 1)
      for (int32_t p = 0; p < numPaths; p++) {
         numBlocked += (pCurGain[p] == pTgtGain[p]) ? 0 : 1;
      }
      ok = (numBlocked == 0);
   }
   return ok;
}

/* Per-loop overheads of perfEst (stream open, loop prolog/epilog), estimates to be calibrated on EVM. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD (20U)
#define AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_FRAME_OVERHEAD (60U)

void AUDIOLIB_smoothedDelayMixer_perfEst(AUDIOLIB_kernelHandle handle,
                                         uint64_t             *archCycles,
                                         uint64_t             *estCycles,
                                         uint64_t              dataType)
{
   const AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (const AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   uint64_t operationCycles = 0U;
   uint64_t overheadCycles  = AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_FRAME_OVERHEAD;

   const uint64_t numSamples  = (uint64_t) pKerPrivArgs->numSamples;
   const uint64_t inChannels  = (uint64_t) pKerPrivArgs->inChannels;
   const uint64_t outChannels = (uint64_t) pKerPrivArgs->outChannels;
   const uint64_t numPaths    = inChannels * outChannels;
   const uint64_t maxDelay    = (uint64_t) pKerPrivArgs->maxDelay;
   // Chosen, not VEC_BYTES / sizeof: the divisors below are never 0
   const uint64_t vecLen = (dataType == (uint64_t) AUDIOLIB_FLOAT64) ? (uint64_t) AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F64
                                                                       : (uint64_t) AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F32;
   const uint64_t nVecs  = AUDIOLIB_ceilingDiv(numSamples, vecLen);

   const bool linear      = (pKerPrivArgs->mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR);
   const bool interleaved = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
   const bool fading      = (pKerPrivArgs->fadingDone == 0U);

   if (linear && (!interleaved) && AUDIOLIB_smoothedDelayMixer_directLinearOk(pKerPrivArgs)) {
      // Direct Linear: each tap in up to two parts (history, input), ii 1 per vector, one part may add a vector
      operationCycles += numPaths * (nVecs + 1U);
      overheadCycles += 2U * numPaths * AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;

      // History: shift of the old samples that stay, then the newest input samples
      if (maxDelay > numSamples) {
         operationCycles += inChannels * AUDIOLIB_ceilingDiv(maxDelay - numSamples, vecLen);
         overheadCycles += AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;
      }
      if (maxDelay > 0U) {
         operationCycles += inChannels * AUDIOLIB_ceilingDiv((maxDelay < numSamples) ? maxDelay : numSamples, vecLen);
         overheadCycles += AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;
      }
   }
   else {
      // Input frame into the delay rows, ii 1 per vector (a circular frame may split in two)
      operationCycles += inChannels * nVecs;
      overheadCycles += (linear ? 1U : 2U) * AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;

      if (fading) {
         // Weight table, ii 4 per quad of vectors; cross-fade of every path whose delay moves, ii 1 per vector
         uint64_t numFading = 0U;
         for (uint64_t p = 0U; p < numPaths; p++) {
            numFading += (pKerPrivArgs->prevDelay[p] != pKerPrivArgs->currentDelay[p]) ? 1U : 0U;
         }
         operationCycles += 4U * AUDIOLIB_ceilingDiv(numSamples, 4U * vecLen);
         operationCycles += numFading * nVecs;
         overheadCycles += (1U + numFading) * AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;
      }

      // Mix of every path into its output row (held gain or ramp), ii 1 per vector
      operationCycles += numPaths * nVecs;
      overheadCycles += numPaths * AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;

      // Linear: left shift of the delay rows, ii 1 per vector
      if (linear && (maxDelay > 0U)) {
         operationCycles += inChannels * AUDIOLIB_ceilingDiv(maxDelay, vecLen);
         overheadCycles += AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;
      }

      // Interleaved: output rows back to the interleaved output, ii 1 per vector
      if (interleaved) {
         operationCycles += numSamples * AUDIOLIB_ceilingDiv(outChannels, vecLen);
         overheadCycles += AUDIOLIB_SMOOTHEDDELAYMIXER_PERF_LOOP_OVERHEAD;
      }
   }

   *estCycles  = operationCycles + overheadCycles;
   *archCycles = operationCycles;
}

/* Linear history for the next frame when the frame never went into the delay row: the newest maxDelay
   samples of [history | input] move to the row start. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_historyFromInput_ci(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                                   dataType *restrict pInLocal,
                                                                   dataType *restrict pDelayLocal)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   const int32_t numSamples = (int32_t) pKerPrivArgs->numSamples;
   const int32_t inChannels = (int32_t) pKerPrivArgs->inChannels;
   const int32_t maxDelay   = pKerPrivArgs->maxDelay;

   if (maxDelay > 0) {
      __SE_TEMPLATE_v1 seParam = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET);
      __SA_TEMPLATE_v1 saParam = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET);

      // A history longer than a frame: the old samples that stay shift left first
      if (maxDelay > numSamples) {
         seParam.ICNT0 = maxDelay - numSamples;
         saParam.ICNT0 = seParam.ICNT0;
         AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pDelayLocal[numSamples], seParam, saParam, pDelayLocal,
                                                          inChannels *
                                                              AUDIOLIB_ceilingDiv(maxDelay - numSamples, eleCount));
      }

      // The newest input samples fill the end of the history
      const int32_t newest = AUDIOLIB_min(maxDelay, numSamples);
      seParam.ICNT0        = newest;
      seParam.DIM1         = pKerPrivArgs->strideInElements;
      saParam.ICNT0        = newest;
      AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pInLocal[numSamples - newest], seParam, saParam,
                                                       &pDelayLocal[maxDelay - newest],
                                                       inChannels * AUDIOLIB_ceilingDiv(newest, eleCount));
   }
}

/* Frame with a delay fade running: a path whose delay moves is cross-faded into the tap row first, the
   others read their tap straight from the delay row. */
template <typename dataType>
static inline void AUDIOLIB_smoothedDelayMixer_fadeMix_ci(AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs,
                                                          dataType *restrict pDelayLocal,
                                                          dataType *restrict pOutRows,
                                                          int32_t outRowStride,
                                                          dataType *restrict pPingLocal,
                                                          dataType *restrict pWeightLocal,
                                                          dataType *restrict pTapLocal,
                                                          int32_t writeIdx)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   const int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   const int32_t  inChannels          = (int32_t) pKerPrivArgs->inChannels;
   const int32_t  outChannels         = (int32_t) pKerPrivArgs->outChannels;
   const int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   const uint32_t delayMask           = pKerPrivArgs->delayMask;
   const int32_t  numQuads            = AUDIOLIB_ceilingDiv(numSamples, 4 * eleCount);
   const int32_t  nVecs               = AUDIOLIB_ceilingDiv(numSamples, eleCount); // vectors per row

   const __SE_TEMPLATE_v1 seParamDelay = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
   const __SE_TEMPLATE_v1 seParamRow   = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET);
   const __SA_TEMPLATE_v1 saParamRow   = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

   // The fade weight table is shared by all paths and built at the first path that needs it
   bool weightReady = false;

   for (int32_t m = 0; m < outChannels; m++) {
      dataType *pOutRow = &pOutRows[m * outRowStride];

      for (int32_t i = 0; i < inChannels; i++) {
         const int32_t p        = AUDIOLIB_smoothedDelayMixer_pathIdx(m, inChannels, i);
         dataType     *pRowIn   = &pDelayLocal[i * strideDelayElements];
         const bool    dstIsOut = (((inChannels - 1 - i) & 1) == 0);
         dataType     *pDst     = dstIsOut ? pOutRow : pPingLocal;
         dataType     *pPrev    = dstIsOut ? pPingLocal : pOutRow;

         // Path source: the cross-faded taps in the scratch while this path's delay moves; else the tap
         // straight from the delay row (equal delays fade to new + w * 0, the same samples)
         const int32_t    newIdx     = (int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->currentDelay[p]) & delayMask);
         const dataType  *pSrc       = &pRowIn[newIdx];
         __SE_TEMPLATE_v1 seParamSrc = seParamDelay;
         if (pKerPrivArgs->prevDelay[p] != pKerPrivArgs->currentDelay[p]) {
            if (!weightReady) {
               // w[t] = w0 * c^(t+1), the same for every path
               dataType startWeight = (dataType) pKerPrivArgs->oldWeight;
               vec      weight0     = (vec) startWeight * *stov_ptr(vec, (dataType *) pKerPrivArgs->fadeLanePow);
               AUDIOLIB_smoothedDelayMixer_powTable_ci<dataType>(pWeightLocal, weight0,
                                                                 (dataType) pKerPrivArgs->fadeVecStep,
                                                                 (dataType) pKerPrivArgs->fadeQuadStep, numQuads);
               weightReady = true;
            }
            AUDIOLIB_smoothedDelayMixer_crossFade_ci<dataType>(
                &pRowIn[(int32_t) ((uint32_t) (writeIdx - pKerPrivArgs->prevDelay[p]) & delayMask)], pSrc, pWeightLocal,
                pTapLocal, seParamDelay, saParamRow, nVecs);
            pSrc       = pTapLocal;
            seParamSrc = seParamRow;
         }

         AUDIOLIB_smoothedDelayMixer_mixPath_ci<dataType>(pKerPrivArgs, p, i, pSrc, seParamSrc, pPrev, seParamRow, pDst,
                                                          saParamRow, nVecs);
      }
   }
}

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_planar_exec_ci(AUDIOLIB_kernelHandle handle,
                                                           void *restrict pIn,
                                                           void *restrict pDelay,
                                                           void *restrict pOut,
                                                           void *restrict pScratch)
{
   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_planar_exec_ci \n");

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   // Scratch layout: [ fade weight table | tap row | ping row ]
   dataType *restrict pInLocal     = (dataType *) pIn;
   dataType *restrict pOutLocal    = (dataType *) pOut;
   dataType *restrict pDelayLocal  = (dataType *) pDelay;
   dataType *restrict pWeightLocal = (dataType *) pScratch;
   dataType *restrict pTapLocal    = pWeightLocal + pKerPrivArgs->weightElems;
   dataType *restrict pPingLocal   = pTapLocal + pKerPrivArgs->tapElems;

   // Frame and buffer sizes saved in init
   int32_t  numSamples        = (int32_t) pKerPrivArgs->numSamples;
   int32_t  inChannels        = (int32_t) pKerPrivArgs->inChannels;
   int32_t  outChannels       = (int32_t) pKerPrivArgs->outChannels;
   int32_t  strideOutElements = pKerPrivArgs->strideOutElements;
   int32_t  delayBuffSize     = (int32_t) pKerPrivArgs->delayBuffSize;
   int32_t  maxDelay          = pKerPrivArgs->maxDelay;
   int32_t  writeIdx          = pKerPrivArgs->writeIdx;
   uint32_t delayMask         = pKerPrivArgs->delayMask;

   // Linear, no delay fade and steady gains: read the taps from the history and the input
   if ((MODE == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) && AUDIOLIB_smoothedDelayMixer_directLinearOk(pKerPrivArgs)) {
      const int32_t strideInElements    = pKerPrivArgs->strideInElements;
      const int32_t strideDelayElements = pKerPrivArgs->strideDelayElements;

      __SE_TEMPLATE_v1 seParamTap = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
      __SE_TEMPLATE_v1 seParamRow = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET);
      __SA_TEMPLATE_v1 saParamRow = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

      for (int32_t m = 0; m < outChannels; m++) {
         dataType *pOutRow = &pOutLocal[m * strideOutElements];

         for (int32_t i = 0; i < inChannels; i++) {
            const int32_t p        = AUDIOLIB_smoothedDelayMixer_pathIdx(m, inChannels, i);
            const bool    dstIsOut = (((inChannels - 1 - i) & 1) == 0);
            dataType     *pDst     = dstIsOut ? pOutRow : pPingLocal;
            dataType     *pPrev    = dstIsOut ? pPingLocal : pOutRow;

            // The first min(delay, numSamples) samples come from the history, the rest from the input row
            const int32_t  delay   = pKerPrivArgs->currentDelay[p];
            const int32_t  histLen = AUDIOLIB_min(delay, numSamples);
            const int32_t  inLen   = numSamples - histLen;
            const dataType gain    = (dataType) pKerPrivArgs->currentGain[p];

            /* Every gain is steady here: a plain multiply, the first input stores and the others add. Tap, ping-pong
               row and store all take the part's length; an empty part is skipped (the mix loop is MUST_ITERATE(1)). */
            if (histLen > 0) {
               const dataType *pSrc  = &pDelayLocal[(i * strideDelayElements) + (maxDelay - delay)];
               const int32_t   nVecs = AUDIOLIB_ceilingDiv(histLen, eleCount);
               seParamTap.ICNT0      = histLen;
               seParamRow.ICNT0      = histLen;
               saParamRow.ICNT0      = histLen;
               if (i == 0) {
                  AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, false>(pSrc, seParamTap, pPrev, seParamRow, pDst,
                                                                            saParamRow, gain, nVecs);
               }
               else {
                  AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, true>(pSrc, seParamTap, pPrev, seParamRow, pDst,
                                                                           saParamRow, gain, nVecs);
               }
            }
            if (inLen > 0) {
               const dataType *pSrc  = &pInLocal[i * strideInElements];
               const int32_t   nVecs = AUDIOLIB_ceilingDiv(inLen, eleCount);
               seParamTap.ICNT0      = inLen;
               seParamRow.ICNT0      = inLen;
               saParamRow.ICNT0      = inLen;
               if (i == 0) {
                  AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, false>(
                      pSrc, seParamTap, &pPrev[histLen], seParamRow, &pDst[histLen], saParamRow, gain, nVecs);
               }
               else {
                  AUDIOLIB_smoothedDelayMixer_mixDirect_ci<dataType, true>(
                      pSrc, seParamTap, &pPrev[histLen], seParamRow, &pDst[histLen], saParamRow, gain, nVecs);
               }
            }
         }
      }

      AUDIOLIB_smoothedDelayMixer_historyFromInput_ci<dataType>(pKerPrivArgs, pInLocal, pDelayLocal);
   }
   else {
      // write the new input frame into the delay rows, one row per input channel
      AUDIOLIB_smoothedDelayMixer_writePlanar_ci<dataType>(pBlock, pInLocal, pDelayLocal, numSamples, inChannels,
                                                           delayBuffSize, writeIdx);

      // mix every output row from the delayed taps of all inputs
      if (pKerPrivArgs->fadingDone != 0U) {
         AUDIOLIB_smoothedDelayMixer_directDelayMix_ci<dataType>(pKerPrivArgs, pDelayLocal, pOutLocal,
                                                                 strideOutElements, pPingLocal, writeIdx);
      }
      else {
         AUDIOLIB_smoothedDelayMixer_fadeMix_ci<dataType>(pKerPrivArgs, pDelayLocal, pOutLocal, strideOutElements,
                                                          pPingLocal, pWeightLocal, pTapLocal, writeIdx);
         AUDIOLIB_smoothedDelayMixer_fadeEnd_ci<dataType>(pKerPrivArgs, outChannels * inChannels);
      }

      // get the delay buffer ready for the next frame
      //  Linear: shift every channel row left by numSamples, so the newest maxDelay samples become the history
      if (MODE == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
         if (maxDelay > 0) {
            __SE_TEMPLATE_v1 seParamSlide = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET);
            __SA_TEMPLATE_v1 saParamSlide = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET);
            AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pDelayLocal[numSamples], seParamSlide, saParamSlide,
                                                             pDelayLocal,
                                                             inChannels * AUDIOLIB_ceilingDiv(maxDelay, eleCount));
         }
      }
      // Circular: no shifting, just move the write position forward by one frame (wraps with the mask)
      else {
         pKerPrivArgs->writeIdx = (int32_t) ((uint32_t) (writeIdx + numSamples) & delayMask);
      }
   }

   return status;
}

template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_exec_ci(AUDIOLIB_kernelHandle handle,
                                                               void *restrict pIn,
                                                               void *restrict pDelay,
                                                               void *restrict pOut,
                                                               void *restrict pScratch)
{
   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_smoothedDelayMixer_interleave_exec_ci \n");

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_smoothedDelayMixer_PrivArgs *pKerPrivArgs = (AUDIOLIB_smoothedDelayMixer_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;
   uint8_t                                               *pBlock   = pKerPrivArgs->bufPblock;

   // Scratch layout: [ fade weight table | tap row | output staging rows | ping row ]
   dataType *restrict pInLocal     = (dataType *) pIn;
   dataType *restrict pOutLocal    = (dataType *) pOut;
   dataType *restrict pDelayLocal  = (dataType *) pDelay;
   dataType *restrict pWeightLocal = (dataType *) pScratch;
   dataType *restrict pTapLocal    = pWeightLocal + pKerPrivArgs->weightElems;
   dataType *restrict pStageLocal  = pTapLocal + pKerPrivArgs->tapElems;
   dataType *restrict pPingLocal   = pStageLocal + (pKerPrivArgs->outRows * (int32_t) pKerPrivArgs->numSamples);

   // Frame and buffer sizes saved in init
   int32_t  numSamples       = (int32_t) pKerPrivArgs->numSamples;
   int32_t  inChannels       = (int32_t) pKerPrivArgs->inChannels;
   int32_t  outChannels      = (int32_t) pKerPrivArgs->outChannels;
   int32_t  strideInElements = pKerPrivArgs->strideInElements;
   int32_t  delayBuffSize    = (int32_t) pKerPrivArgs->delayBuffSize;
   int32_t  maxDelay         = pKerPrivArgs->maxDelay;
   int32_t  writeIdx         = pKerPrivArgs->writeIdx;
   uint32_t delayMask        = pKerPrivArgs->delayMask;

   // write the new input frame into the delay rows, one row per input channel
   AUDIOLIB_smoothedDelayMixer_writeInterleaved_ci<dataType>(pBlock, pInLocal, pDelayLocal, numSamples, inChannels,
                                                             strideInElements, delayBuffSize, writeIdx);

   // mix every output row from the delayed taps of all inputs
   if (pKerPrivArgs->fadingDone != 0U) {
      AUDIOLIB_smoothedDelayMixer_directDelayMix_ci<dataType>(pKerPrivArgs, pDelayLocal, pStageLocal, numSamples,
                                                              pPingLocal, writeIdx);
   }
   else {
      AUDIOLIB_smoothedDelayMixer_fadeMix_ci<dataType>(pKerPrivArgs, pDelayLocal, pStageLocal, numSamples, pPingLocal,
                                                       pWeightLocal, pTapLocal, writeIdx);
      AUDIOLIB_smoothedDelayMixer_fadeEnd_ci<dataType>(pKerPrivArgs, outChannels * inChannels);
   }

   // interleave the output rows back into the output buffer (SE transpose, extra channels masked)
   __SE_TEMPLATE_v1 seParamDeinterleave = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE5_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamDeinterleave = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA5_PARAM_OFFSET);

   AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(pStageLocal, seParamDeinterleave, saParamDeinterleave, pOutLocal,
                                                    numSamples * AUDIOLIB_ceilingDiv(outChannels, eleCount));

   // get the delay buffer ready for the next frame
   //  Linear: shift every channel row left by numSamples, so the newest maxDelay samples become the history
   if (MODE == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR) {
      if (maxDelay > 0) {
         __SE_TEMPLATE_v1 seParamSlide = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET);
         __SA_TEMPLATE_v1 saParamSlide = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET);
         AUDIOLIB_smoothedDelayMixer_rowCopy_ci<dataType>(&pDelayLocal[numSamples], seParamSlide, saParamSlide,
                                                          pDelayLocal,
                                                          inChannels * AUDIOLIB_ceilingDiv(maxDelay, eleCount));
      }
   }
   // Circular: no shifting, just move the write position forward by one frame (wraps with the mask)
   else {
      pKerPrivArgs->writeIdx = (int32_t) ((uint32_t) (writeIdx + numSamples) & delayMask);
   }

   return status;
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pDelay,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_planar_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_planar_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<float, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_exec_ci<double, AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pDelay,
    void *restrict pOut,
    void *restrict pScratch);
