// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_gainNChSmoothing_priv.h"

// Masked store of one output vector; read the predicate before advancing the SA
template <typename vec, typename dataType>
static inline void AUDIOLIB_gainNChSmoothing_storeSA0(dataType *restrict pOut, vec vOut)
{
   __vpred pred = c7x::strm_agen<0, vec>::get_vpred();
   vec    *addr = c7x::strm_agen<0, vec>::get_adv(pOut);
   __vstore_pred(pred, addr, vOut);
}

template <typename vec, typename dataType>
static inline void AUDIOLIB_gainNChSmoothing_storeSA1(dataType *restrict pOut, vec vOut)
{
   __vpred pred = c7x::strm_agen<1, vec>::get_vpred();
   vec    *addr = c7x::strm_agen<1, vec>::get_adv(pOut);
   __vstore_pred(pred, addr, vOut);
}

// Planar: first channel of the SE1/SA1 half; 0 for mono
static inline int32_t AUDIOLIB_gainNChSmoothing_planarOffB(int32_t numChannels, int32_t numPairs)
{
   return AUDIOLIB_min(numPairs, numChannels - 1);
}

void AUDIOLIB_gainNChSmoothing_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles)
{
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;

   const uint64_t numOuter    = (uint64_t) pKerPrivArgs->numOuter;
   const uint64_t numInner    = (uint64_t) pKerPrivArgs->numInner;
   const uint32_t converged   = (uint32_t) (pKerPrivArgs->maxRemainingFadeSamples == 0U);
   const uint32_t numChannels = pKerPrivArgs->numChannels;
   // The kernel the next exec() runs
   const pFxnAUDIOLIB_gainNChSmoothing_exec nextFxn = pKerPrivArgs->execute[converged];
   const uint8_t isBypass = (uint8_t) (nextFxn == AUDIOLIB_gainNChSmoothingBypass_exec_ci<float>);
   const uint8_t isPlanar = (uint8_t) (pKerPrivArgs->isInterleaved == 0U);
   const uint8_t isSmooth = (uint8_t) (pKerPrivArgs->setArgs.fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH);
   // Channel vectors updated at the end of a planar frame
   const uint64_t numChBlocks = (uint64_t) AUDIOLIB_ceilingDiv(numChannels, AUDIOLIB_GAINNCHSMOOTHING_LANES_F32);

   // Fade loops: 4 vectors per iteration at II 4. Bypass loop: 1 vector at II 1.
   const uint64_t fadeVecs   = numOuter * numInner * 4U;
   const uint64_t bypassVecs = (uint64_t) pKerPrivArgs->bypassIters;

   uint64_t overheadCycles;

   if (isBypass != 0U) {
      overheadCycles = 71U;
      *archCycles    = bypassVecs;
   }
   else if (isPlanar != 0U) {
      overheadCycles = (isSmooth != 0U) ? (114U + (numOuter * 29U) + (numChBlocks * 3U))
                                        : (106U + (numOuter * 27U) + (numChBlocks * 5U));
      *archCycles    = fadeVecs;
   }
   else {
      overheadCycles = (isSmooth != 0U) ? (74U + (numOuter * 30U)) : (74U + (numOuter * 33U));
      *archCycles    = fadeVecs;
   }

   // The frame in which the fade runs out also sets every channel to its target
   const uint32_t remaining = pKerPrivArgs->maxRemainingFadeSamples;
   if ((isBypass == 0U) && (remaining > 0U) && (remaining <= pKerPrivArgs->numSamples)) {
      overheadCycles += 6U + (numChBlocks * 2U);
   }

   *estCycles = *archCycles + overheadCycles;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_init_ci(AUDIOLIB_kernelHandle                     handle,
                                                  const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothing_init_ci");

   const int32_t numChannels       = (int32_t) pKerPrivArgs->numChannels;
   const int32_t numSamples        = (int32_t) pKerPrivArgs->numSamples;
   const int32_t strideInElements  = (int32_t) pKerPrivArgs->strideInElements;
   const int32_t strideOutElements = (int32_t) pKerPrivArgs->strideOutElements;

   __SE_TEMPLATE_v1 se0FadeParams = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa0FadeParams = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se0BypParams  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa0BypParams  = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se1BypParams  = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se1FadeParams = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa1FadeParams = __gen_SA_TEMPLATE_v1();

   se0FadeParams.ELETYPE = c7x::se_eletype<vec>::value;
   se0FadeParams.VECLEN  = c7x::se_veclen<vec>::value;
   sa0FadeParams.VECLEN  = c7x::sa_veclen<vec>::value;
   se0BypParams.ELETYPE  = c7x::se_eletype<vec>::value;
   se0BypParams.VECLEN   = c7x::se_veclen<vec>::value;
   sa0BypParams.VECLEN   = c7x::sa_veclen<vec>::value;
   se1BypParams.ELETYPE  = c7x::se_eletype<vec>::value;
   se1BypParams.VECLEN   = c7x::se_veclen<vec>::value;

   // Unity gain until set() is called
   for (int32_t i = 0; i < (int32_t) (AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS * eleCount); i++) {
      pKerPrivArgs->laneTarget[i] = 1.0f;
   }

   if (pKerInitArgs->isInterleaved != 0U) {
      // Interleaved: one channel per lane
      const int32_t numOuter = AUDIOLIB_ceilingDiv(numChannels, eleCount);

      // Rows padded to a multiple of 4; the SE/SA mask the extra rows
      const int32_t rowChains = AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS;
      const int32_t rowsPad   = AUDIOLIB_ceilingDiv(numSamples, rowChains) * rowChains;

      pKerPrivArgs->numOuter    = (uint32_t) numOuter;
      pKerPrivArgs->numInner    = (uint32_t) (rowsPad / AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS);
      pKerPrivArgs->bypassIters = (uint32_t) (numOuter * rowsPad);

      // dim0: channels of one row, dim1: rows (samples), dim2: channel blocks
      se0FadeParams.DIMFMT        = __SE_DIMFMT_3D;
      se0FadeParams.ICNT0         = eleCount;
      se0FadeParams.ICNT1         = rowsPad;
      se0FadeParams.DIM1          = strideInElements;
      se0FadeParams.ICNT2         = numOuter;
      se0FadeParams.DIM2          = eleCount;
      se0FadeParams.DECDIM1       = __SE_DECDIM_DIM2;
      se0FadeParams.DECDIM1_WIDTH = numChannels;
      se0FadeParams.DECDIM2       = __SE_DECDIM_DIM1;
      se0FadeParams.DECDIM2_WIDTH = numSamples * strideInElements;

      sa0FadeParams.DIMFMT        = __SA_DIMFMT_3D;
      sa0FadeParams.ICNT0         = eleCount;
      sa0FadeParams.ICNT1         = rowsPad;
      sa0FadeParams.DIM1          = strideOutElements;
      sa0FadeParams.ICNT2         = numOuter;
      sa0FadeParams.DIM2          = eleCount;
      sa0FadeParams.DECDIM1       = __SA_DECDIM_DIM2;
      sa0FadeParams.DECDIM1_WIDTH = numChannels;
      sa0FadeParams.DECDIM2       = __SA_DECDIM_DIM1;
      sa0FadeParams.DECDIM2_WIDTH = numSamples * strideOutElements;

      // Bypass: same data walk; SE1 repeats the target gains for every row
      se0BypParams = se0FadeParams;
      sa0BypParams = sa0FadeParams;

      se1BypParams.DIMFMT = __SE_DIMFMT_3D;
      se1BypParams.ICNT0  = eleCount;
      se1BypParams.ICNT1  = rowsPad;
      se1BypParams.DIM1   = 0;
      se1BypParams.ICNT2  = numOuter;
      se1BypParams.DIM2   = eleCount;
   }
   else {
      // Planar: channel pairs, rows padded to a multiple of 2 vectors
      const int32_t numPairs   = AUDIOLIB_ceilingDiv(numChannels, 2);
      const int32_t pairLen    = 2 * eleCount;
      const int32_t rowPad     = AUDIOLIB_ceilingDiv(numSamples, pairLen) * pairLen;
      const int32_t vecsPerRow = AUDIOLIB_ceilingDiv(numSamples, eleCount);

      pKerPrivArgs->numOuter    = (uint32_t) numPairs;
      pKerPrivArgs->numInner    = (uint32_t) (rowPad / pairLen);
      pKerPrivArgs->bypassIters = (uint32_t) (numChannels * vecsPerRow);
      for (int32_t l = 0; l < eleCount; l++) {
         pKerPrivArgs->laneOffset[l] = l;
      }

      // dim0: samples of one channel, dim1: first-half channels; DECDIM masks the padded samples
      se0FadeParams.DIMFMT        = __SE_DIMFMT_2D;
      se0FadeParams.ICNT0         = rowPad;
      se0FadeParams.ICNT1         = numPairs;
      se0FadeParams.DIM1          = strideInElements;
      se0FadeParams.DECDIM1       = __SE_DECDIM_DIM2;
      se0FadeParams.DECDIM1_WIDTH = numSamples;

      sa0FadeParams.DIMFMT        = __SA_DIMFMT_2D;
      sa0FadeParams.ICNT0         = rowPad;
      sa0FadeParams.ICNT1         = numPairs;
      sa0FadeParams.DIM1          = strideOutElements;
      sa0FadeParams.DECDIM1       = __SA_DECDIM_DIM2;
      sa0FadeParams.DECDIM1_WIDTH = numSamples;

      // Second half of the channels; for an odd count the missing last channel is masked
      const int32_t rowsB         = numChannels - AUDIOLIB_gainNChSmoothing_planarOffB(numChannels, numPairs);
      se1FadeParams               = se0FadeParams;
      se1FadeParams.DECDIM2       = __SE_DECDIM_DIM1;
      se1FadeParams.DECDIM2_WIDTH = rowsB * strideInElements;

      sa1FadeParams               = sa0FadeParams;
      sa1FadeParams.DECDIM2       = __SA_DECDIM_DIM1;
      sa1FadeParams.DECDIM2_WIDTH = rowsB * strideOutElements;

      // Bypass: all channels in one 2D
      se0BypParams.DIMFMT = __SE_DIMFMT_2D;
      se0BypParams.ICNT0  = numSamples;
      se0BypParams.ICNT1  = numChannels;
      se0BypParams.DIM1   = strideInElements;

      sa0BypParams.DIMFMT = __SA_DIMFMT_2D;
      sa0BypParams.ICNT0  = numSamples;
      sa0BypParams.ICNT1  = numChannels;
      sa0BypParams.DIM1   = strideOutElements;

      // SE1 repeats each channel's target gain across its row
      se1BypParams.DIMFMT = __SE_DIMFMT_3D;
      se1BypParams.ICNT0  = eleCount;
      se1BypParams.ICNT1  = vecsPerRow;
      se1BypParams.DIM1   = 0;
      se1BypParams.ICNT2  = numChannels;
      se1BypParams.DIM2   = eleCount;
   }

   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET)     = se0FadeParams;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET)     = sa0FadeParams;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_DATA_OFFSET) = se0BypParams;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_BYP_DATA_OFFSET) = sa0BypParams;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_GAIN_OFFSET) = se1BypParams;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_B_OFFSET)   = se1FadeParams;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_B_OFFSET)   = sa1FadeParams;

   return status;
}

// SYMMETRIC, interleaved: gain = gain0 * step^n; lanes that finished use the target
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSymmetric_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<int32_t>::type  ivec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothingLaneSymmetric_exec_ci");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   const int32_t numChannels = (int32_t) pKerPrivArgs->numChannels;
   const int32_t numOuter    = (int32_t) pKerPrivArgs->numOuter;
   const int32_t numInner    = (int32_t) pKerPrivArgs->numInner;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET);

   const ivec vK0       = (ivec) ((int32_t) 0);
   const ivec vK1       = (ivec) ((int32_t) 1);
   const ivec vK2       = (ivec) ((int32_t) 2);
   const ivec vK3       = (ivec) ((int32_t) 3);
   const ivec vKGroup   = (ivec) ((int32_t) 4);
   const ivec vFrameLen = (ivec) ((int32_t) pKerPrivArgs->numSamples);

   __SE0_OPEN(pInLocal, se0Params);
   __SA0_OPEN(sa0Params);

   for (int32_t blk = 0; blk < numOuter; blk++) {
      const int32_t chOff = blk * eleCount;

      const vec  vGain0  = *(const vec *) &pKerPrivArgs->currentGain[chOff];
      const ivec vRemain = *(const ivec *) &pKerPrivArgs->remainingFadeSamples[chOff];
      const vec  vTarget = *(const vec *) &pKerPrivArgs->laneTarget[chOff];
      const vec  vAdv    = *(const vec *) &pKerPrivArgs->rowAdv[chOff];

      // Four independent gain chains, one per row of the group
      vec  vRamp0 = vGain0 * (*(const vec *) &pKerPrivArgs->rowPow[0][chOff]);
      vec  vRamp1 = vGain0 * (*(const vec *) &pKerPrivArgs->rowPow[1][chOff]);
      vec  vRamp2 = vGain0 * (*(const vec *) &pKerPrivArgs->rowPow[2][chOff]);
      vec  vRamp3 = vGain0 * (*(const vec *) &pKerPrivArgs->rowPow[3][chOff]);
      ivec vRem   = vRemain;

      /* 7 + trip_cnt * 4 */
#pragma MUST_ITERATE(1, , 1)
      for (int32_t grp = 0; grp < numInner; grp++) {
         vec vIn0 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn1 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn2 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn3 = c7x::strm_eng<0, vec>::get_adv();

         vec vOut0 = vIn0 * __select(__cmp_gt_pred(vRem, vK0), vRamp0, vTarget);
         vec vOut1 = vIn1 * __select(__cmp_gt_pred(vRem, vK1), vRamp1, vTarget);
         vec vOut2 = vIn2 * __select(__cmp_gt_pred(vRem, vK2), vRamp2, vTarget);
         vec vOut3 = vIn3 * __select(__cmp_gt_pred(vRem, vK3), vRamp3, vTarget);

         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut0);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut1);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut2);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut3);

         vRamp0 = vRamp0 * vAdv;
         vRamp1 = vRamp1 * vAdv;
         vRamp2 = vRamp2 * vAdv;
         vRamp3 = vRamp3 * vAdv;
         vRem   = vRem - vKGroup;
      }

      // Save the gain and remaining fade samples for the next frame
      const vec vFramePow    = *(const vec *) &pKerPrivArgs->framePow[chOff];
      __vpred   pCh          = __mask_int((uint32_t) AUDIOLIB_min(numChannels - chOff, eleCount));
      __vpred   pStillFading = __cmp_gt_pred(vRemain, vFrameLen);
      vec       vGainEnd     = __select(pStillFading, vGain0 * vFramePow, vTarget);
      ivec      vRemainEnd   = __max(vRemain - vFrameLen, vK0);
      __vstore_pred(pCh, (vec *) &pKerPrivArgs->currentGain[chOff], vGainEnd);
      __vstore_pred(pCh, (ivec *) &pKerPrivArgs->remainingFadeSamples[chOff], vRemainEnd);
   }

   __SE0_CLOSE();
   __SA0_CLOSE();

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSymmetric_exec_ci<float>(AUDIOLIB_kernelHandle, void *restrict, void *restrict);

// SMOOTH, interleaved: gain = target + (gain0 - target) * coeff^(n + 1)
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSmooth_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothingLaneSmooth_exec_ci");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   const int32_t numChannels = (int32_t) pKerPrivArgs->numChannels;
   const int32_t numOuter    = (int32_t) pKerPrivArgs->numOuter;
   const int32_t numInner    = (int32_t) pKerPrivArgs->numInner;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET);

   // All channels share the same coeff, so one set of tables serves every block
   const vec vFramePow = *(const vec *) &pKerPrivArgs->framePow[0];
   const vec vAdv      = *(const vec *) &pKerPrivArgs->rowAdv[0];
   const vec vPow0     = *(const vec *) &pKerPrivArgs->rowPow[0][0];
   const vec vPow1     = *(const vec *) &pKerPrivArgs->rowPow[1][0];
   const vec vPow2     = *(const vec *) &pKerPrivArgs->rowPow[2][0];
   const vec vPow3     = *(const vec *) &pKerPrivArgs->rowPow[3][0];

   __SE0_OPEN(pInLocal, se0Params);
   __SA0_OPEN(sa0Params);

   for (int32_t blk = 0; blk < numOuter; blk++) {
      const int32_t chOff = blk * eleCount;

      const vec vGain0  = *(const vec *) &pKerPrivArgs->currentGain[chOff];
      const vec vTarget = *(const vec *) &pKerPrivArgs->laneTarget[chOff];
      const vec vScale  = vGain0 - vTarget;

      // Four independent decay chains, one per row of the group
      vec vDecay0 = vScale * vPow0;
      vec vDecay1 = vScale * vPow1;
      vec vDecay2 = vScale * vPow2;
      vec vDecay3 = vScale * vPow3;

      /* 7 + trip_cnt * 4 */
#pragma MUST_ITERATE(1, , 1)
      for (int32_t grp = 0; grp < numInner; grp++) {
         vec vIn0 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn1 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn2 = c7x::strm_eng<0, vec>::get_adv();
         vec vIn3 = c7x::strm_eng<0, vec>::get_adv();

         vec vOut0 = vIn0 * (vDecay0 + vTarget);
         vec vOut1 = vIn1 * (vDecay1 + vTarget);
         vec vOut2 = vIn2 * (vDecay2 + vTarget);
         vec vOut3 = vIn3 * (vDecay3 + vTarget);

         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut0);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut1);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut2);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut3);

         vDecay0 = vDecay0 * vAdv;
         vDecay1 = vDecay1 * vAdv;
         vDecay2 = vDecay2 * vAdv;
         vDecay3 = vDecay3 * vAdv;
      }

      // Save the gain for the next frame
      __vpred pCh      = __mask_int((uint32_t) AUDIOLIB_min(numChannels - chOff, eleCount));
      vec     vGainEnd = vTarget + (vScale * vFramePow);
      __vstore_pred(pCh, (vec *) &pKerPrivArgs->currentGain[chOff], vGainEnd);
   }

   __SE0_CLOSE();
   __SA0_CLOSE();

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSmooth_exec_ci<float>(AUDIOLIB_kernelHandle, void *restrict, void *restrict);

// SYMMETRIC, planar: two channels at a time (SE0/SA0 and SE1/SA1)
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSymmetric_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<int32_t>::type  ivec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothingPlanarSymmetric_exec_ci");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   const int32_t numChannels       = (int32_t) pKerPrivArgs->numChannels;
   const int32_t numPairs          = (int32_t) pKerPrivArgs->numOuter;
   const int32_t numInner          = (int32_t) pKerPrivArgs->numInner;
   const int32_t strideInElements  = (int32_t) pKerPrivArgs->strideInElements;
   const int32_t strideOutElements = (int32_t) pKerPrivArgs->strideOutElements;

   const int32_t chOffB = AUDIOLIB_gainNChSmoothing_planarOffB(numChannels, numPairs);
   dataType     *pInB   = pInLocal + (chOffB * strideInElements);
   dataType     *pOutB  = pOutLocal + (chOffB * strideOutElements);

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_B_OFFSET);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_B_OFFSET);

   const ivec vK0      = (ivec) ((int32_t) 0);
   const ivec vK1      = (ivec) ((int32_t) eleCount);
   const ivec vKPair   = (ivec) ((int32_t) (2 * eleCount));
   const ivec vLaneOff = *(const ivec *) &pKerPrivArgs->laneOffset[0];

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInB, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);

   const float *restrict targetGain = pKerPrivArgs->targetGain;
   float *restrict currentGain      = pKerPrivArgs->currentGain;

   for (int32_t pairIdx = 0; pairIdx < numPairs; pairIdx++) {
      const int32_t chA = pairIdx;
      const int32_t chB = chOffB + pairIdx;

      const dataType gainA   = (dataType) currentGain[chA];
      const dataType targetA = (dataType) targetGain[chA];
      const int32_t  remainA = pKerPrivArgs->remainingFadeSamples[chA];
      const dataType blkPowA = (dataType) pKerPrivArgs->blockPow[chA];
      const vec      vLanePA = *(const vec *) &pKerPrivArgs->lanePow[chA][0];

      const dataType gainB   = (dataType) currentGain[chB];
      const dataType targetB = (dataType) targetGain[chB];
      const int32_t  remainB = pKerPrivArgs->remainingFadeSamples[chB];
      const dataType blkPowB = (dataType) pKerPrivArgs->blockPow[chB];
      const vec      vLanePB = *(const vec *) &pKerPrivArgs->lanePow[chB][0];

      // Lane l of vector v holds sample v*L + l
      vec       vRampA0  = ((vec) gainA) * vLanePA;
      vec       vRampA1  = ((vec) (gainA * blkPowA)) * vLanePA;
      vec       vRampB0  = ((vec) gainB) * vLanePB;
      vec       vRampB1  = ((vec) (gainB * blkPowB)) * vLanePB;
      const vec vAdvA    = (vec) (blkPowA * blkPowA);
      const vec vAdvB    = (vec) (blkPowB * blkPowB);
      const vec vTargetA = (vec) targetA;
      const vec vTargetB = (vec) targetB;
      // Per-lane fade samples left, used to switch finished lanes to the target
      ivec vRemA = ((ivec) remainA) - vLaneOff;
      ivec vRemB = ((ivec) remainB) - vLaneOff;

      /* 6 + trip_cnt * 4 */
#pragma MUST_ITERATE(1, , 1)
      for (int32_t grp = 0; grp < numInner; grp++) {
         vec vInA0 = c7x::strm_eng<0, vec>::get_adv();
         vec vInA1 = c7x::strm_eng<0, vec>::get_adv();
         vec vInB0 = c7x::strm_eng<1, vec>::get_adv();
         vec vInB1 = c7x::strm_eng<1, vec>::get_adv();

         vec vOutA0 = vInA0 * __select(__cmp_gt_pred(vRemA, vK0), vRampA0, vTargetA);
         vec vOutA1 = vInA1 * __select(__cmp_gt_pred(vRemA, vK1), vRampA1, vTargetA);
         vec vOutB0 = vInB0 * __select(__cmp_gt_pred(vRemB, vK0), vRampB0, vTargetB);
         vec vOutB1 = vInB1 * __select(__cmp_gt_pred(vRemB, vK1), vRampB1, vTargetB);

         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOutA0);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOutA1);
         AUDIOLIB_gainNChSmoothing_storeSA1<vec, dataType>(pOutB, vOutB0);
         AUDIOLIB_gainNChSmoothing_storeSA1<vec, dataType>(pOutB, vOutB1);

         vRampA0 = vRampA0 * vAdvA;
         vRampA1 = vRampA1 * vAdvA;
         vRampB0 = vRampB0 * vAdvB;
         vRampB1 = vRampB1 * vAdvB;
         vRemA   = vRemA - vKPair;
         vRemB   = vRemB - vKPair;
      }
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   const ivec    vFrameLen   = (ivec) ((int32_t) pKerPrivArgs->numSamples);
   const int32_t numChBlocks = AUDIOLIB_ceilingDiv(numChannels, eleCount);
   /* 9 + trip_cnt * 5 */
   for (int32_t blk = 0; blk < numChBlocks; blk++) {
      const int32_t chOff        = blk * eleCount;
      const vec     vGain0       = *(const vec *) &currentGain[chOff];
      const vec     vTarget      = *(const vec *) &targetGain[chOff];
      const ivec    vRemain      = *(const ivec *) &pKerPrivArgs->remainingFadeSamples[chOff];
      const vec     vFramePow    = *(const vec *) &pKerPrivArgs->framePow[chOff];
      __vpred       pCh          = __mask_int((uint32_t) AUDIOLIB_min(numChannels - chOff, eleCount));
      __vpred       pStillFading = __cmp_gt_pred(vRemain, vFrameLen);
      vec           vGainEnd     = __select(pStillFading, vGain0 * vFramePow, vTarget);
      ivec          vRemainEnd   = __max(vRemain - vFrameLen, vK0);
      __vstore_pred(pCh, (vec *) &pKerPrivArgs->currentGain[chOff], vGainEnd);
      __vstore_pred(pCh, (ivec *) &pKerPrivArgs->remainingFadeSamples[chOff], vRemainEnd);
   }

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSymmetric_exec_ci<float>(AUDIOLIB_kernelHandle, void *restrict, void *restrict);

// SMOOTH, planar: two channels at a time (SE0/SA0 and SE1/SA1)
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSmooth_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothingPlanarSmooth_exec_ci");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   const int32_t numChannels       = (int32_t) pKerPrivArgs->numChannels;
   const int32_t numPairs          = (int32_t) pKerPrivArgs->numOuter;
   const int32_t numInner          = (int32_t) pKerPrivArgs->numInner;
   const int32_t strideInElements  = (int32_t) pKerPrivArgs->strideInElements;
   const int32_t strideOutElements = (int32_t) pKerPrivArgs->strideOutElements;

   const int32_t chOffB = AUDIOLIB_gainNChSmoothing_planarOffB(numChannels, numPairs);
   dataType     *pInB   = pInLocal + (chOffB * strideInElements);
   dataType     *pOutB  = pOutLocal + (chOffB * strideOutElements);

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_B_OFFSET);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_B_OFFSET);

   const vec      vLanePow = *(const vec *) &pKerPrivArgs->lanePow[0][0];
   const dataType blockPow = (dataType) pKerPrivArgs->blockPow[0];
   const vec      vAdv     = (vec) (blockPow * blockPow);

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInB, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);

   const float *restrict targetGain = pKerPrivArgs->targetGain;
   float *restrict currentGain      = pKerPrivArgs->currentGain;

   for (int32_t pairIdx = 0; pairIdx < numPairs; pairIdx++) {
      const int32_t chA = pairIdx;
      const int32_t chB = chOffB + pairIdx;

      const dataType targetA = (dataType) targetGain[chA];
      const dataType scaleA  = ((dataType) currentGain[chA]) - targetA;
      const dataType targetB = (dataType) targetGain[chB];
      const dataType scaleB  = ((dataType) currentGain[chB]) - targetB;

      // Lane l of vector v holds sample v*L + l
      vec       vDecayA0 = ((vec) scaleA) * vLanePow;
      vec       vDecayA1 = ((vec) (scaleA * blockPow)) * vLanePow;
      vec       vDecayB0 = ((vec) scaleB) * vLanePow;
      vec       vDecayB1 = ((vec) (scaleB * blockPow)) * vLanePow;
      const vec vTargetA = (vec) targetA;
      const vec vTargetB = (vec) targetB;

      /* 7 + trip_cnt * 4 */
#pragma MUST_ITERATE(1, , 1)
      for (int32_t grp = 0; grp < numInner; grp++) {
         vec vInA0 = c7x::strm_eng<0, vec>::get_adv();
         vec vInA1 = c7x::strm_eng<0, vec>::get_adv();
         vec vInB0 = c7x::strm_eng<1, vec>::get_adv();
         vec vInB1 = c7x::strm_eng<1, vec>::get_adv();

         vec vOutA0 = vInA0 * (vDecayA0 + vTargetA);
         vec vOutA1 = vInA1 * (vDecayA1 + vTargetA);
         vec vOutB0 = vInB0 * (vDecayB0 + vTargetB);
         vec vOutB1 = vInB1 * (vDecayB1 + vTargetB);

         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOutA0);
         AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOutA1);
         AUDIOLIB_gainNChSmoothing_storeSA1<vec, dataType>(pOutB, vOutB0);
         AUDIOLIB_gainNChSmoothing_storeSA1<vec, dataType>(pOutB, vOutB1);

         vDecayA0 = vDecayA0 * vAdv;
         vDecayA1 = vDecayA1 * vAdv;
         vDecayB0 = vDecayB0 * vAdv;
         vDecayB1 = vDecayB1 * vAdv;
      }
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   const int32_t numChBlocks = AUDIOLIB_ceilingDiv(numChannels, eleCount);
   const vec     vFramePow   = *(const vec *) &pKerPrivArgs->framePow[0];
   /* 15 + trip_cnt * 3 */
   for (int32_t blk = 0; blk < numChBlocks; blk++) {
      const int32_t chOff    = blk * eleCount;
      const vec     vGain0   = *(const vec *) &currentGain[chOff];
      const vec     vTarget  = *(const vec *) &targetGain[chOff];
      __vpred       pCh      = __mask_int((uint32_t) AUDIOLIB_min(numChannels - chOff, eleCount));
      vec           vGainEnd = vTarget + ((vGain0 - vTarget) * vFramePow);
      __vstore_pred(pCh, (vec *) &currentGain[chOff], vGainEnd);
   }

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSmooth_exec_ci<float>(AUDIOLIB_kernelHandle, void *restrict, void *restrict);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingBypass_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;
   uint8_t                            *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_gainNChSmoothingBypass_exec_ci");

   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pOutLocal   = (dataType *) pOut;
   const dataType *restrict pGain = (const dataType *) &pKerPrivArgs->laneTarget[0];

   const int32_t nVecs = (int32_t) pKerPrivArgs->bypassIters;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_DATA_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SA_BYP_DATA_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_GAIN_OFFSET);

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pGain, se1Params);
   __SA0_OPEN(sa0Params);

   /* 4 + trip_cnt * 1 */
#pragma MUST_ITERATE(1, , 1)
   for (int32_t vecIdx = 0; vecIdx < nVecs; vecIdx++) {
      vec vIn   = c7x::strm_eng<0, vec>::get_adv();
      vec vGain = c7x::strm_eng<1, vec>::get_adv();
      vec vOut  = vIn * vGain;
      AUDIOLIB_gainNChSmoothing_storeSA0<vec, dataType>(pOutLocal, vOut);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingBypass_exec_ci<float>(AUDIOLIB_kernelHandle, void *restrict, void *restrict);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_set_ci(AUDIOLIB_kernelHandle               handle,
                                                 uint8_t                             fadeType,
                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pRampFxn,
                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pConvergedFxn)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_STATUS                     status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_PrivArgs *pKerPrivArgs = (AUDIOLIB_gainNChSmoothing_PrivArgs *) handle;

   const uint8_t isSmooth    = (uint8_t) (fadeType == AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH);
   const int32_t numChannels = (int32_t) pKerPrivArgs->numChannels;
   const double  numSamples  = (double) pKerPrivArgs->numSamples;
   const double  coeff       = (double) pKerPrivArgs->smoothingCoeff;
   const uint8_t isPlanar    = (uint8_t) (pKerPrivArgs->isInterleaved == 0U);

   const int32_t chPad = AUDIOLIB_ceilingDiv(numChannels, eleCount) * eleCount;
   // SMOOTH: one coeff for every channel, so the kernels read only the first vector of each table
   const int32_t numPowCh = (isSmooth != 0U) ? eleCount : chPad;

   // Gain change over one frame, per channel
   for (int32_t ch = 0; ch < numPowCh; ch++) {
      const double base          = (isSmooth != 0U) ? coeff : (double) pKerPrivArgs->gainStep[ch];
      pKerPrivArgs->framePow[ch] = (float) pow(base, numSamples);
   }

   if (isPlanar != 0U) {
      const int32_t chPairPad    = AUDIOLIB_ceilingDiv(numChannels, 2) * 2;
      const int32_t numLanePowCh = (isSmooth != 0U) ? 1 : chPairPad;
      for (int32_t ch = 0; ch < numLanePowCh; ch++) {
         const double base = (isSmooth != 0U) ? coeff : (double) pKerPrivArgs->gainStep[ch];
         double       p    = (isSmooth != 0U) ? base : 1.0;
         for (int32_t l = 0; l < eleCount; l++) {
            pKerPrivArgs->lanePow[ch][l] = (float) p;
            p *= base;
         }
         pKerPrivArgs->blockPow[ch] = (float) pow(base, (double) eleCount);
      }
      for (int32_t ch = 0; ch < chPairPad; ch++) {
         for (int32_t l = 0; l < eleCount; l++) {
            pKerPrivArgs->laneTarget[(ch * eleCount) + l] = pKerPrivArgs->targetGain[ch];
         }
      }
   }
   else {
      for (int32_t ch = 0; ch < numPowCh; ch++) {
         const double base = (isSmooth != 0U) ? coeff : (double) pKerPrivArgs->gainStep[ch];
         double       p    = (isSmooth != 0U) ? base : 1.0;
         for (int32_t j = 0; j < AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS; j++) {
            pKerPrivArgs->rowPow[j][ch] = (float) p;
            p *= base;
         }
         pKerPrivArgs->rowAdv[ch] = (float) pow(base, (double) AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS);
      }
      for (int32_t ch = 0; ch < chPad; ch++) {
         pKerPrivArgs->laneTarget[ch] = pKerPrivArgs->targetGain[ch];
      }
   }

   pFxnAUDIOLIB_gainNChSmoothing_exec fadeFxn = NULL;
   if (isPlanar != 0U) {
      fadeFxn = (isSmooth != 0U) ? AUDIOLIB_gainNChSmoothingPlanarSmooth_exec_ci<dataType>
                                 : AUDIOLIB_gainNChSmoothingPlanarSymmetric_exec_ci<dataType>;
   }
   else {
      fadeFxn = (isSmooth != 0U) ? AUDIOLIB_gainNChSmoothingLaneSmooth_exec_ci<dataType>
                                 : AUDIOLIB_gainNChSmoothingLaneSymmetric_exec_ci<dataType>;
   }

   // Fade kernel while fading, bypass once every channel is on its target
   *pRampFxn      = fadeFxn;
   *pConvergedFxn = AUDIOLIB_gainNChSmoothingBypass_exec_ci<dataType>;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothing_init_ci<float>(AUDIOLIB_kernelHandle                     handle,
                                         const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_set_ci<float>(AUDIOLIB_kernelHandle               handle,
                                                                 uint8_t                             fadeType,
                                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pRampFxn,
                                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pConvergedFxn);

/* ======================================================================== */
/*  End of file:  AUDIOLIB_gainNChSmoothing_ci.cpp                          */
/* ======================================================================== */
