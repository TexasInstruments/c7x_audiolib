// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/**
******************************************************************************
*  @file     AUDIOLIB_effectBlend_ci.cpp
*
*  @brief    Optimized C7x implementation of AUDIOLIB_effectBlend: SE/SA streaming mix with a
*            per-chunk gain ramp buffer.
*
*  @version  0.1 - Dec 2026 : Initial Version
*
*******************************************************************************
*/

/*******************************************************************************
 *
 * INCLUDES
 *
 ******************************************************************************/

#include "AUDIOLIB_effectBlend_priv.h"
#include <cmath>

/*******************************************************************************
 *
 * HELPER FUNCTIONS
 *
 ******************************************************************************/

/* Predicated store of one output vector through SA0. One side effect per statement: the SA
   predicate must be read before the SA address advances. */
template <typename vec, typename dataType>
static inline void AUDIOLIB_effectBlend_storeSA0(dataType *restrict pOut, vec vOut)
{
   __vpred pred  = c7x::strm_agen<0, vec>::get_vpred();
   vec    *pAddr = c7x::strm_agen<0, vec>::get_adv(pOut);
   __vstore_pred(pred, pAddr, vOut);
}

/* Broadcasts one lane of a vector on the C unit (VGETDUPW / VGETDUPD), leaving the .L/.S units free. */
template <int32_t lane> static inline c7x::float_vec AUDIOLIB_effectBlend_dupLane(c7x::float_vec vIn)
{
   return c7x::reinterpret<c7x::float_vec>(__vgetdupw_vrv(c7x::reinterpret<c7x::int_vec>(vIn), lane));
}

template <int32_t lane> static inline c7x::double_vec AUDIOLIB_effectBlend_dupLane(c7x::double_vec vIn)
{
   return c7x::reinterpret<c7x::double_vec>(__vgetdupd_vrv(c7x::reinterpret<c7x::long_vec>(vIn), lane));
}

/* Loads four elements and repeats each of them L / 4 times (element q at lane q * L / 4); a plain load
   when the vector holds four. */
template <typename vec, typename dataType, bool isQuad> struct AUDIOLIB_effectBlend_quadLoad {
   static inline vec load(const dataType *pSrc)
   {
      return __vload_dup((const typename c7x::make_vector<dataType, 4>::type *) pSrc);
   }
};

template <typename vec, typename dataType> struct AUDIOLIB_effectBlend_quadLoad<vec, dataType, true> {
   static inline vec load(const dataType *pSrc) { return *stov_ptr(vec, (dataType *) pSrc); }
};

template <typename vec, typename dataType> static inline vec AUDIOLIB_effectBlend_loadQuadDup(const dataType *pSrc)
{
   return AUDIOLIB_effectBlend_quadLoad<vec, dataType, (c7x::element_count_of<vec>::value == 4)>::load(pSrc);
}

/* Samples of one chunk of the gain buffer. */
template <typename dataType> static inline uint32_t AUDIOLIB_effectBlend_chunkCapacity(void)
{
   return (uint32_t) AUDIOLIB_EFFECTBLEND_GAIN_SCRATCH_BYTES / (2U * (uint32_t) sizeof(dataType));
}

/*******************************************************************************
 *
 * INITIALIZATION FUNCTIONS
 *
 ******************************************************************************/

template <typename dataType> AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_ci(AUDIOLIB_kernelHandle handle)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                status            = AUDIOLIB_SUCCESS;
   AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs      = (AUDIOLIB_effectBlend_PrivArgs *) handle;
   uint8_t                       *pBlock            = pKerPrivArgs->bufPblock;
   const uint32_t                 eleCount          = (uint32_t) c7x::element_count_of<vec>::value;
   const uint32_t                 numCols           = pKerPrivArgs->numCols;
   const uint32_t                 numRows           = pKerPrivArgs->numRows;
   const uint32_t                 numChannels       = pKerPrivArgs->numChannels;
   const uint32_t                 chunkSamples      = pKerPrivArgs->chunkSamples;
   const int32_t                  strideDryElements = (int32_t) pKerPrivArgs->strideDryElements;
   const int32_t                  strideWetElements = (int32_t) pKerPrivArgs->strideWetElements;
   const int32_t                  strideOutElements = (int32_t) pKerPrivArgs->strideOutElements;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_init_ci \n");

   /* Constant gains: one 2D pass over each buffer, one output vector per iteration. */
   __SE_TEMPLATE_v1 seDryConst = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saOutConst = __gen_SA_TEMPLATE_v1();

   seDryConst.ELETYPE = c7x::se_eletype<vec>::value;
   seDryConst.VECLEN  = c7x::se_veclen<vec>::value;
   seDryConst.DIMFMT  = __SE_DIMFMT_2D;
   seDryConst.ICNT0   = numCols;
   seDryConst.ICNT1   = numRows;
   seDryConst.DIM1    = strideDryElements;

   __SE_TEMPLATE_v1 seWetConst = seDryConst;
   seWetConst.DIM1             = strideWetElements;

   saOutConst.VECLEN = c7x::sa_veclen<vec>::value;
   saOutConst.DIMFMT = __SA_DIMFMT_2D;
   saOutConst.ICNT0  = numCols;
   saOutConst.ICNT1  = numRows;
   saOutConst.DIM1   = strideOutElements;

   pKerPrivArgs->constIters = numRows * AUDIOLIB_ceilingDiv(numCols, eleCount);

   /* Ramp: templates for a full chunk; exec patches the counts of a shorter last chunk. */
   __SE_TEMPLATE_v1 seDryRamp  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saOutRamp  = __gen_SA_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saGainRamp = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seWetRamp;

   seDryRamp.ELETYPE = c7x::se_eletype<vec>::value;
   seDryRamp.VECLEN  = c7x::se_veclen<vec>::value;
   saOutRamp.VECLEN  = c7x::sa_veclen<vec>::value;
   saGainRamp.VECLEN = c7x::sa_veclen<vec>::value;

   if (pKerPrivArgs->isInterleaved != 0U) {
      /* Sample rows inner, lane blocks outer; rows are padded to an even count. DECDIM1 zero-fills and
         masks the lanes past the last channel, DECDIM2 the padding row. */
      typedef typename c7x::make_vector<dataType, 4>::type quadVec;

      const uint32_t numBlocks  = AUDIOLIB_ceilingDiv(numChannels, eleCount);
      const uint32_t numRowPair = AUDIOLIB_ceilingDiv(chunkSamples, 2U);

      pKerPrivArgs->numGroups = numBlocks;

      seDryRamp.DIMFMT        = __SE_DIMFMT_3D;
      seDryRamp.ICNT0         = eleCount;
      seDryRamp.ICNT1         = 2U * numRowPair;
      seDryRamp.DIM1          = strideDryElements;
      seDryRamp.ICNT2         = numBlocks;
      seDryRamp.DIM2          = (int32_t) eleCount;
      seDryRamp.DECDIM1       = __SE_DECDIM_DIM2;
      seDryRamp.DECDIM1_WIDTH = numChannels;
      seDryRamp.DECDIM2       = __SE_DECDIM_DIM1;
      seDryRamp.DECDIM2_WIDTH = chunkSamples * (uint32_t) strideDryElements;

      seWetRamp               = seDryRamp;
      seWetRamp.DIM1          = strideWetElements;
      seWetRamp.DECDIM2_WIDTH = chunkSamples * (uint32_t) strideWetElements;

      saOutRamp.DIMFMT        = __SA_DIMFMT_3D;
      saOutRamp.ICNT0         = eleCount;
      saOutRamp.ICNT1         = 2U * numRowPair;
      saOutRamp.DIM1          = strideOutElements;
      saOutRamp.ICNT2         = numBlocks;
      saOutRamp.DIM2          = (int32_t) eleCount;
      saOutRamp.DECDIM1       = __SA_DECDIM_DIM2;
      saOutRamp.DECDIM1_WIDTH = numChannels;
      saOutRamp.DECDIM2       = __SA_DECDIM_DIM1;
      saOutRamp.DECDIM2_WIDTH = chunkSamples * (uint32_t) strideOutElements;

      /* One gain quad per row pair, restarted for every lane block. */
      saGainRamp.VECLEN = c7x::sa_veclen<quadVec>::value;
      saGainRamp.DIMFMT = __SA_DIMFMT_3D;
      saGainRamp.ICNT0  = 4U;
      saGainRamp.ICNT1  = numRowPair;
      saGainRamp.DIM1   = 4;
      saGainRamp.ICNT2  = numBlocks;
      saGainRamp.DIM2   = 0;
   }
   else {
      /* Channel pairs (c, c + offB) share every gain vector. An odd channel count pairs the middle
         channel with itself (offB = 0 for mono). DECDIM1 zero-fills and masks the last column vector. */
      const uint32_t numPairs = AUDIOLIB_ceilingDiv(numChannels, 2U);
      const uint32_t offB     = numChannels - numPairs;
      const uint32_t colVecs  = AUDIOLIB_ceilingDiv(chunkSamples, eleCount);

      pKerPrivArgs->numGroups = numPairs;

      seDryRamp.DIMFMT        = __SE_DIMFMT_4D;
      seDryRamp.ICNT0         = eleCount;
      seDryRamp.ICNT1         = 2U;
      seDryRamp.DIM1          = (int32_t) offB * strideDryElements;
      seDryRamp.ICNT2         = colVecs;
      seDryRamp.DIM2          = (int32_t) eleCount;
      seDryRamp.ICNT3         = numPairs;
      seDryRamp.DIM3          = strideDryElements;
      seDryRamp.DECDIM1       = __SE_DECDIM_DIM2;
      seDryRamp.DECDIM1_WIDTH = chunkSamples;

      seWetRamp      = seDryRamp;
      seWetRamp.DIM1 = (int32_t) offB * strideWetElements;
      seWetRamp.DIM3 = strideWetElements;

      saOutRamp.DIMFMT        = __SA_DIMFMT_4D;
      saOutRamp.ICNT0         = eleCount;
      saOutRamp.ICNT1         = 2U;
      saOutRamp.DIM1          = (int32_t) offB * strideOutElements;
      saOutRamp.ICNT2         = colVecs;
      saOutRamp.DIM2          = (int32_t) eleCount;
      saOutRamp.ICNT3         = numPairs;
      saOutRamp.DIM3          = strideOutElements;
      saOutRamp.DECDIM1       = __SA_DECDIM_DIM2;
      saOutRamp.DECDIM1_WIDTH = chunkSamples;

      /* One gain vector per column vector, restarted for every channel pair. */
      saGainRamp.DIMFMT = __SA_DIMFMT_3D;
      saGainRamp.ICNT0  = eleCount;
      saGainRamp.ICNT1  = colVecs;
      saGainRamp.DIM1   = (int32_t) eleCount;
      saGainRamp.ICNT2  = numPairs;
      saGainRamp.DIM2   = 0;
   }

   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_DRY_CONST_OFFSET) = seDryConst;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_WET_CONST_OFFSET) = seWetConst;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_OUT_CONST_OFFSET) = saOutConst;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_DRY_RAMP_OFFSET)  = seDryRamp;
   *(__SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_WET_RAMP_OFFSET)  = seWetRamp;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_OUT_RAMP_OFFSET)  = saOutRamp;
   *(__SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_GAIN_RAMP_OFFSET) = saGainRamp;

   return status;
}

/*******************************************************************************
 *
 * EXECUTION FUNCTIONS
 *
 ******************************************************************************/

/* Constant gains, both layouts: out = dry * gainDry + wet * gainWet, one output vector per iteration. */
#pragma FUNC_ALWAYS_INLINE
template <typename dataType>
static inline void AUDIOLIB_effectBlend_constant_ci(const AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs,
                                                    const dataType *restrict pDry,
                                                    const dataType *restrict pWet,
                                                    dataType *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const uint8_t *pBlock   = pKerPrivArgs->bufPblock;
   const int32_t  numIters = (int32_t) pKerPrivArgs->constIters;
   const vec      gainDry  = (vec) ((dataType) pKerPrivArgs->targetGainDry);
   const vec      gainWet  = (vec) ((dataType) pKerPrivArgs->targetGainWet);

   __SE_TEMPLATE_v1 seDry = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_DRY_CONST_OFFSET);
   __SE_TEMPLATE_v1 seWet = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_WET_CONST_OFFSET);
   __SA_TEMPLATE_v1 saOut = *(const __SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_OUT_CONST_OFFSET);

   __SE0_OPEN(pDry, seDry);
   __SE1_OPEN(pWet, seWet);
   __SA0_OPEN(saOut);

#pragma MUST_ITERATE(1, , 1)
   for (int32_t i = 0; i < numIters; i++) {
      vec dryVec = c7x::strm_eng<0, vec>::get_adv();
      vec wetVec = c7x::strm_eng<1, vec>::get_adv();
      AUDIOLIB_effectBlend_storeSA0<vec, dataType>(pOut, (dryVec * gainDry) + (wetVec * gainWet));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
}

/* Writes the dry and wet gains of the first numSamples samples of a chunk to the gain buffer:
   gain[n] = target + decay * alpha^(n + 1). Two chains per gain hide the multiply latency. */
#pragma FUNC_ALWAYS_INLINE
template <typename dataType>
static inline void AUDIOLIB_effectBlend_gainRamp_ci(AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs,
                                                    uint32_t                       numSamples,
                                                    dataType                       decayDry,
                                                    dataType                       decayWet)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const int32_t eleCount      = c7x::element_count_of<vec>::value;
   dataType *restrict pGainDry = (dataType *) pKerPrivArgs->gainScratch;
   dataType *restrict pGainWet = pGainDry + AUDIOLIB_effectBlend_chunkCapacity<dataType>();
   const int32_t numIters      = (int32_t) AUDIOLIB_ceilingDiv(numSamples, (uint32_t) (2 * eleCount));

   const vec lanePowers   = *stov_ptr(vec, (dataType *) pKerPrivArgs->lanePowersDry);
   const vec vectorFactor = (vec) ((dataType) pKerPrivArgs->vectorFactor);
   const vec advance      = (vec) ((dataType) pKerPrivArgs->ramp2Factor);
   const vec targetDry    = (vec) ((dataType) pKerPrivArgs->targetGainDry);
   const vec targetWet    = (vec) ((dataType) pKerPrivArgs->targetGainWet);

   vec decayDry0 = ((vec) decayDry) * lanePowers;
   vec decayWet0 = ((vec) decayWet) * lanePowers;
   vec decayDry1 = decayDry0 * vectorFactor;
   vec decayWet1 = decayWet0 * vectorFactor;

#pragma MUST_ITERATE(1, , 1)
   for (int32_t i = 0; i < numIters; i++) {
      const int32_t idx = 2 * i * eleCount;

      *stov_ptr(vec, &pGainDry[idx])            = decayDry0 + targetDry;
      *stov_ptr(vec, &pGainDry[idx + eleCount]) = decayDry1 + targetDry;
      *stov_ptr(vec, &pGainWet[idx])            = decayWet0 + targetWet;
      *stov_ptr(vec, &pGainWet[idx + eleCount]) = decayWet1 + targetWet;

      decayDry0 = decayDry0 * advance;
      decayDry1 = decayDry1 * advance;
      decayWet0 = decayWet0 * advance;
      decayWet1 = decayWet1 * advance;
   }
}

/* Writes the gains of the first numSamples samples of a chunk to the gain buffer as one quad
   (dry[n], wet[n], wet[n + 1], dry[n + 1]) per row pair, gain = target + decay * alpha^(n + 1). Each
   vector holds L / 2 samples; four chains hide the multiply latency. */
#pragma FUNC_ALWAYS_INLINE
template <typename dataType>
static inline void AUDIOLIB_effectBlend_gainRampQuads_ci(AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs,
                                                         uint32_t                       numSamples,
                                                         dataType                       decayDry,
                                                         dataType                       decayWet)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const int32_t eleCount   = c7x::element_count_of<vec>::value;
   dataType *restrict pGain = (dataType *) pKerPrivArgs->gainScratch;
   const int32_t numIters   = (int32_t) AUDIOLIB_ceilingDiv(numSamples, (uint32_t) (2 * eleCount));

   const vec powersDry    = *stov_ptr(vec, (dataType *) pKerPrivArgs->lanePowersDry);
   const vec powersWet    = *stov_ptr(vec, (dataType *) pKerPrivArgs->lanePowersWet);
   const vec vectorFactor = (vec) ((dataType) pKerPrivArgs->vectorFactor);
   const vec advance      = (vec) ((dataType) pKerPrivArgs->ramp2Factor);
   const vec targets      = *stov_ptr(vec, (dataType *) pKerPrivArgs->rampTargets);

   vec decay0 = (((vec) decayDry) * powersDry) + (((vec) decayWet) * powersWet);
   vec decay1 = decay0 * vectorFactor;
   vec decay2 = decay1 * vectorFactor;
   vec decay3 = decay2 * vectorFactor;

#pragma MUST_ITERATE(1, , 1)
   for (int32_t i = 0; i < numIters; i++) {
      const int32_t idx = 4 * i * eleCount;

      *stov_ptr(vec, &pGain[idx])                  = decay0 + targets;
      *stov_ptr(vec, &pGain[idx + eleCount])       = decay1 + targets;
      *stov_ptr(vec, &pGain[idx + (2 * eleCount)]) = decay2 + targets;
      *stov_ptr(vec, &pGain[idx + (3 * eleCount)]) = decay3 + targets;

      decay0 = decay0 * advance;
      decay1 = decay1 * advance;
      decay2 = decay2 * advance;
      decay3 = decay3 * advance;
   }
}

/* Planar mix of one chunk: each iteration mixes one column vector of a channel pair with one dry
   and one wet gain vector, read from the gain buffer through SA1 and SA2. */
#pragma FUNC_ALWAYS_INLINE
template <typename dataType>
static inline void AUDIOLIB_effectBlend_mixPlanar_ci(const AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs,
                                                     const dataType *restrict pDry,
                                                     const dataType *restrict pWet,
                                                     dataType *restrict pOut,
                                                     uint32_t numSamples)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   const uint8_t *pBlock             = pKerPrivArgs->bufPblock;
   const uint32_t eleCount           = (uint32_t) c7x::element_count_of<vec>::value;
   const uint32_t colVecs            = AUDIOLIB_ceilingDiv(numSamples, eleCount);
   const int32_t  numIters           = (int32_t) (pKerPrivArgs->numGroups * colVecs);
   const dataType *restrict pGainDry = (const dataType *) pKerPrivArgs->gainScratch;
   const dataType *restrict pGainWet = pGainDry + AUDIOLIB_effectBlend_chunkCapacity<dataType>();

   __SE_TEMPLATE_v1 seDry  = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_DRY_RAMP_OFFSET);
   __SE_TEMPLATE_v1 seWet  = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_WET_RAMP_OFFSET);
   __SA_TEMPLATE_v1 saOut  = *(const __SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_OUT_RAMP_OFFSET);
   __SA_TEMPLATE_v1 saGain = *(const __SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_GAIN_RAMP_OFFSET);

   seDry.ICNT2         = colVecs;
   seDry.DECDIM1_WIDTH = numSamples;
   seWet.ICNT2         = colVecs;
   seWet.DECDIM1_WIDTH = numSamples;
   saOut.ICNT2         = colVecs;
   saOut.DECDIM1_WIDTH = numSamples;
   saGain.ICNT1        = colVecs;

   __SE0_OPEN(pDry, seDry);
   __SE1_OPEN(pWet, seWet);
   __SA0_OPEN(saOut);
   __SA1_OPEN(saGain);
   __SA2_OPEN(saGain);

   /* The gain buffer and the output never overlap. */
#pragma LOOP_NO_ALIAS
#pragma MUST_ITERATE(1, , 1)
   for (int32_t i = 0; i < numIters; i++) {
      vec dryA    = c7x::strm_eng<0, vec>::get_adv();
      vec dryB    = c7x::strm_eng<0, vec>::get_adv();
      vec wetA    = c7x::strm_eng<1, vec>::get_adv();
      vec wetB    = c7x::strm_eng<1, vec>::get_adv();
      vec gainDry = *c7x::strm_agen<1, vec>::get_adv(pGainDry);
      vec gainWet = *c7x::strm_agen<2, vec>::get_adv(pGainWet);

      AUDIOLIB_effectBlend_storeSA0<vec, dataType>(pOut, (dryA * gainDry) + (wetA * gainWet));
      AUDIOLIB_effectBlend_storeSA0<vec, dataType>(pOut, (dryB * gainDry) + (wetB * gainWet));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();
   __SA2_CLOSE();
}

/* Interleaved mix of one chunk: each iteration mixes one row pair of one lane block. SA1 and SA2 walk
   the gain quads (dry0, wet0, wet1, dry1): lane 0 of the quad load and two C unit broadcasts give three
   gains, a duplicating load gives dry1. */
#pragma FUNC_ALWAYS_INLINE
template <typename dataType>
static inline void AUDIOLIB_effectBlend_mixInterleaved_ci(const AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs,
                                                          const dataType *restrict pDry,
                                                          const dataType *restrict pWet,
                                                          dataType *restrict pOut,
                                                          uint32_t numSamples)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_vector<dataType, 4>::type   quadVec;

   const int32_t  quarter             = c7x::element_count_of<vec>::value / 4;
   const uint8_t *pBlock              = pKerPrivArgs->bufPblock;
   const uint32_t numRowPair          = AUDIOLIB_ceilingDiv(numSamples, 2U);
   const int32_t  numIters            = (int32_t) (pKerPrivArgs->numGroups * numRowPair);
   const quadVec *restrict pGainQuads = (const quadVec *) pKerPrivArgs->gainScratch;
   const quadVec *restrict pGainDry1  = (const quadVec *) &((const dataType *) pKerPrivArgs->gainScratch)[AUDIOLIB_EFFECTBLEND_QUAD_DRY1_LANE];

   __SE_TEMPLATE_v1 seDry  = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_DRY_RAMP_OFFSET);
   __SE_TEMPLATE_v1 seWet  = *(const __SE_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SE_WET_RAMP_OFFSET);
   __SA_TEMPLATE_v1 saOut  = *(const __SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_OUT_RAMP_OFFSET);
   __SA_TEMPLATE_v1 saGain = *(const __SA_TEMPLATE_v1 *) (pBlock + AUDIOLIB_EFFECTBLEND_SA_GAIN_RAMP_OFFSET);

   seDry.ICNT1         = 2U * numRowPair;
   seDry.DECDIM2_WIDTH = numSamples * pKerPrivArgs->strideDryElements;
   seWet.ICNT1         = 2U * numRowPair;
   seWet.DECDIM2_WIDTH = numSamples * pKerPrivArgs->strideWetElements;
   saOut.ICNT1         = 2U * numRowPair;
   saOut.DECDIM2_WIDTH = numSamples * pKerPrivArgs->strideOutElements;
   saGain.ICNT1        = numRowPair;

   __SE0_OPEN(pDry, seDry);
   __SE1_OPEN(pWet, seWet);
   __SA0_OPEN(saOut);
   __SA1_OPEN(saGain);
   __SA2_OPEN(saGain);

   /* The gain buffer and the output never overlap. */
#pragma LOOP_NO_ALIAS
#pragma MUST_ITERATE(1, , 1)
   for (int32_t i = 0; i < numIters; i++) {
      vec dryVec0  = c7x::strm_eng<0, vec>::get_adv();
      vec dryVec1  = c7x::strm_eng<0, vec>::get_adv();
      vec wetVec0  = c7x::strm_eng<1, vec>::get_adv();
      vec wetVec1  = c7x::strm_eng<1, vec>::get_adv();
      vec gainQuad = AUDIOLIB_effectBlend_loadQuadDup<vec, dataType>(
          (const dataType *) c7x::strm_agen<1, quadVec>::get_adv(pGainQuads));
      vec gainDry1 = __vload_dup((const dataType *) c7x::strm_agen<2, quadVec>::get_adv(pGainDry1));
      vec gainDry0 = (vec) (gainQuad.s[0]);
      vec gainWet0 = AUDIOLIB_effectBlend_dupLane<quarter>(gainQuad);
      vec gainWet1 = AUDIOLIB_effectBlend_dupLane<2 * quarter>(gainQuad);

      AUDIOLIB_effectBlend_storeSA0<vec, dataType>(pOut, (dryVec0 * gainDry0) + (wetVec0 * gainWet0));
      AUDIOLIB_effectBlend_storeSA0<vec, dataType>(pOut, (dryVec1 * gainDry1) + (wetVec1 * gainWet1));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();
   __SA2_CLOSE();
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_ci(AUDIOLIB_kernelHandle handle,
                                             void *restrict pDry,
                                             void *restrict pWet,
                                             void *restrict pOut)
{
   AUDIOLIB_STATUS                status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (AUDIOLIB_effectBlend_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_effectBlend_exec_ci");

   const dataType *restrict pDryLocal = (const dataType *) pDry;
   const dataType *restrict pWetLocal = (const dataType *) pWet;
   dataType *restrict pOutLocal       = (dataType *) pOut;

   /* Same convergence test as the natural C variant, in the sample data type. */
   const dataType gainDry   = (dataType) pKerPrivArgs->currentGainDry;
   const dataType gainWet   = (dataType) pKerPrivArgs->currentGainWet;
   const dataType targetDry = (dataType) pKerPrivArgs->targetGainDry;
   const dataType targetWet = (dataType) pKerPrivArgs->targetGainWet;
   const uint32_t converged =
       (uint32_t) ((std::fabs(gainDry - targetDry) < (dataType) AUDIOLIB_EFFECTBLEND_GAIN_EPSILON) &&
                   (std::fabs(gainWet - targetWet) < (dataType) AUDIOLIB_EFFECTBLEND_GAIN_EPSILON));

   if (converged != 0U) {
      AUDIOLIB_effectBlend_constant_ci<dataType>(pKerPrivArgs, pDryLocal, pWetLocal, pOutLocal);
      pKerPrivArgs->currentGainDry = pKerPrivArgs->targetGainDry;
      pKerPrivArgs->currentGainWet = pKerPrivArgs->targetGainWet;
   }
   else {
      const uint32_t numSamples   = pKerPrivArgs->numSamples;
      const uint32_t chunkSamples = pKerPrivArgs->chunkSamples;
      const double   decayDry     = pKerPrivArgs->currentGainDry - pKerPrivArgs->targetGainDry;
      const double   decayWet     = pKerPrivArgs->currentGainWet - pKerPrivArgs->targetGainWet;
      double         chunkDecay   = 1.0;

      /* Planar chunks advance along the row (columns), interleaved chunks down the rows. */
      const uint32_t chunkStepDry = (pKerPrivArgs->isInterleaved != 0U) ? pKerPrivArgs->strideDryElements : 1U;
      const uint32_t chunkStepWet = (pKerPrivArgs->isInterleaved != 0U) ? pKerPrivArgs->strideWetElements : 1U;
      const uint32_t chunkStepOut = (pKerPrivArgs->isInterleaved != 0U) ? pKerPrivArgs->strideOutElements : 1U;

      for (uint32_t chunk = 0; chunk < pKerPrivArgs->numChunks; chunk++) {
         const uint32_t firstSample = chunk * chunkSamples;
         const uint32_t chunkLen    = AUDIOLIB_min(chunkSamples, numSamples - firstSample);

         if (pKerPrivArgs->isInterleaved != 0U) {
            AUDIOLIB_effectBlend_gainRampQuads_ci<dataType>(pKerPrivArgs, chunkLen, (dataType) (decayDry * chunkDecay),
                                                            (dataType) (decayWet * chunkDecay));
            AUDIOLIB_effectBlend_mixInterleaved_ci<dataType>(pKerPrivArgs, &pDryLocal[firstSample * chunkStepDry],
                                                             &pWetLocal[firstSample * chunkStepWet],
                                                             &pOutLocal[firstSample * chunkStepOut], chunkLen);
         }
         else {
            AUDIOLIB_effectBlend_gainRamp_ci<dataType>(pKerPrivArgs, chunkLen, (dataType) (decayDry * chunkDecay),
                                                       (dataType) (decayWet * chunkDecay));
            AUDIOLIB_effectBlend_mixPlanar_ci<dataType>(pKerPrivArgs, &pDryLocal[firstSample * chunkStepDry],
                                                        &pWetLocal[firstSample * chunkStepWet],
                                                        &pOutLocal[firstSample * chunkStepOut], chunkLen);
         }
         chunkDecay *= pKerPrivArgs->chunkFactor;
      }

      /* The end-of-frame gain in double precision, so the state does not drift across frames. */
      pKerPrivArgs->currentGainDry = pKerPrivArgs->targetGainDry + (decayDry * pKerPrivArgs->frameFactor);
      pKerPrivArgs->currentGainWet = pKerPrivArgs->targetGainWet + (decayWet * pKerPrivArgs->frameFactor);
   }

   return status;
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_ci<float>(AUDIOLIB_kernelHandle handle);
template AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_ci<double>(AUDIOLIB_kernelHandle handle);

template AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                             void *restrict pDry,
                                                             void *restrict pWet,
                                                             void *restrict pOut);

template AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pDry,
                                                              void *restrict pWet,
                                                              void *restrict pOut);

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend_ci.cpp                               */
/* ======================================================================== */
