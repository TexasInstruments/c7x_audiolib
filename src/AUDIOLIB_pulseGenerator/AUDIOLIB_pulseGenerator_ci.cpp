// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_pulseGenerator_priv.h"

void AUDIOLIB_pulseGenerator_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles)
{
   uint64_t                          pulseGeneratorOperationCycles = 0;
   uint64_t                          pulseGeneratorOverheadCycles  = 41;
   uint32_t                          nVecs;
   AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;

   nVecs                         = pKerPrivArgs->nVecs;
   pulseGeneratorOperationCycles = 3 + nVecs * 2;
   *estCycles                    = pulseGeneratorOperationCycles + pulseGeneratorOverheadCycles;
   *archCycles                   = pulseGeneratorOperationCycles;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init_ci(AUDIOLIB_kernelHandle                   handle,
                                                const AUDIOLIB_bufParams1D_t           *bufParamsOut,
                                                const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   AUDIOLIB_STATUS                                        status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_pulseGenerator_PrivArgs                      *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;
   uint8_t                                               *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                                                eleCount     = c7x::element_count_of<vec>::value;
   __SA_TEMPLATE_v1                                       sa0Params    = __gen_SA_TEMPLATE_v1();
   __SA_VECLEN                                            SA_VECLEN    = c7x::sa_veclen<vec>::value;

   int32_t iterationSamples = eleCount * AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION;
   pKerPrivArgs->nVecs      = AUDIOLIB_ceilingDiv(pKerPrivArgs->numSamples, iterationSamples);

   // configure SA0 to store output samples; DECDIM1 skips the padded lanes past numSamples
   sa0Params.ICNT0         = eleCount;
   sa0Params.ICNT1         = pKerPrivArgs->nVecs * AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION;
   sa0Params.DIM1          = eleCount;
   sa0Params.DECDIM1       = __SA_DECDIM_DIM1;
   sa0Params.DECDIM1_WIDTH = pKerPrivArgs->numSamples;
   sa0Params.VECLEN        = SA_VECLEN;
   sa0Params.DIMFMT        = __SA_DIMFMT_2D;

   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET) = sa0Params;

   status = AUDIOLIB_pulseGenerator_set_ci<dataType>(handle, &pKerPrivArgs->setArgs);
   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init_ci<float>(AUDIOLIB_kernelHandle                   handle,
                                                                const AUDIOLIB_bufParams1D_t           *bufParamsOut,
                                                                const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pOut)
{
   AUDIOLIB_STATUS                   status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;
   dataType *restrict pOutLocal                   = (dataType *) pOut;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_pulseGenerator_exec_ci");

   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<uint32_t>::type uintVec;

   uint8_t         *pBlock    = pKerPrivArgs->bufPblock;
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET);
   uint32_t         nVecs     = pKerPrivArgs->nVecs;
   dataType         firstOut  = (dataType) pKerPrivArgs->firstOut;

   uintVec countVec         = *(stov_ptr(uintVec, pKerPrivArgs->startCount));
   uintVec iterationStepVec = __vload_dup(&pKerPrivArgs->iterationStep);
   uintVec iterationWrapVec = __vload_dup(&pKerPrivArgs->iterationWrap);
   uintVec frameStepVec     = __vload_dup(&pKerPrivArgs->frameStep);
   uintVec frameWrapVec     = __vload_dup(&pKerPrivArgs->frameWrap);
   uintVec periodVec        = __vload_dup((uint32_t *) &pKerPrivArgs->periodSamples);
   uintVec onLimitVec       = __vload_dup(&pKerPrivArgs->onLimit);
   uintVec rangeStartVec    = __vload_dup(&pKerPrivArgs->rangeStart);
   uintVec rangeWidthVec    = __vload_dup(&pKerPrivArgs->rangeWidth);
   vec     inRangeVec       = __vload_dup(&pKerPrivArgs->inRangeOut);
   vec     oneVec           = (vec) 1.0f;
   vec     zeroVec          = (vec) 0.0f;
   vec     outRangeVec      = oneVec - inRangeVec;

   // saving the state for the next frame: the counts wrap at the period, or stop there when isOn = 0
   uintVec  nextCountVec = __min(__min(countVec + frameStepVec, countVec + frameWrapVec), periodVec);
   uint32_t nextCount    = nextCountVec.s[0];

   *(stov_ptr(uintVec, pKerPrivArgs->startCount)) = nextCountVec;
   pKerPrivArgs->count                            = (int32_t) __min(nextCount, nextCount - periodVec.s[0]);
   pKerPrivArgs->firstOut                         = (float) (nextCount < onLimitVec.s[0]);

   __vpred inRange0, inRange1;
   __vpred vpred;
   vec     outVec0, outVec1;
   vec    *addr;

   __SA0_OPEN(sa0Params);

   // 3 + trip_cnt * 2
#pragma MUST_ITERATE(1, , 1)
   for (uint32_t i = 0; i < nVecs; i++) {
      // first vector of the iteration
      inRange0 = __cmp_gt_pred(onLimitVec, countVec);
      outVec0  = __select(inRange0, oneVec, zeroVec);
      vpred    = c7x::strm_agen<0, vec>::get_vpred();
      addr     = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, outVec0);

      // second vector: same counts, checked against its own range (see set_ci)
      inRange1 = __cmp_gt_pred(rangeWidthVec, countVec - rangeStartVec);
      outVec1  = __select(inRange1, inRangeVec, outRangeVec);
      vpred    = c7x::strm_agen<0, vec>::get_vpred();
      addr     = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, outVec1);

      // step the counts to the next iteration; the min wraps them at the period
      countVec = __min(countVec + iterationStepVec, countVec + iterationWrapVec);
   }

   __SA0_CLOSE();

   // sample 0 after a set() that shortened the period (see set_ci)
   ((dataType *) pOut)[0] = firstOut;

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_ci<float>(AUDIOLIB_kernelHandle handle, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_set_ci(AUDIOLIB_kernelHandle                  handle,
                                               const AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   AUDIOLIB_STATUS                                        status        = AUDIOLIB_SUCCESS;
   AUDIOLIB_pulseGenerator_PrivArgs                      *pKerPrivArgs  = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;
   uint32_t                                               eleCount      = c7x::element_count_of<vec>::value;
   uint32_t                                               periodSamples = (uint32_t) pKerPrivArgs->periodSamples;
   uint32_t                                               onTimeSamples = (uint32_t) pKerPrivArgs->onTimeSamples;
   uint32_t                                               count         = (uint32_t) pKerPrivArgs->count;
   uint32_t                                               onLimit       = AUDIOLIB_min(onTimeSamples, periodSamples);
   uint32_t                                               wrap;
   uint32_t                                               startCount;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_set_ci \n");

   /* if set() shortened the period below count: sample 0 still uses the old count (firstOut), and
    * the lanes start at period - 1 so that sample 1 wraps to count 0 */
   pKerPrivArgs->firstOut = (count < onTimeSamples) ? 1.0f : 0.0f;
   startCount             = (count < periodSamples) ? count : (periodSamples - 1U);

   if (pKerSetArgs->isOn != 0) {
      wrap                        = periodSamples;
      pKerPrivArgs->iterationStep = (eleCount * AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION) % periodSamples;
      pKerPrivArgs->frameStep     = pKerPrivArgs->numSamples % periodSamples;
      /* the second vector is eleCount samples ahead, so it is high for the counts in [onStart, onStart + onLimit);
       * if that range passes the period, store the low range instead */
      uint32_t onStart = (periodSamples - (eleCount % periodSamples)) % periodSamples;
      if ((onStart + onLimit) <= periodSamples) {
         pKerPrivArgs->rangeStart = onStart;
         pKerPrivArgs->rangeWidth = onLimit;
         pKerPrivArgs->inRangeOut = 1.0f;
      }
      else {
         pKerPrivArgs->rangeStart = onStart + onLimit - periodSamples;
         pKerPrivArgs->rangeWidth = periodSamples - onLimit;
         pKerPrivArgs->inRangeOut = 0.0f;
      }
   }
   else {
      // no wrap: counts past the period give 0.0
      wrap                        = 0U;
      pKerPrivArgs->iterationStep = eleCount * AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION;
      pKerPrivArgs->frameStep     = pKerPrivArgs->numSamples;
      pKerPrivArgs->rangeStart    = 0U;
      pKerPrivArgs->rangeWidth    = (onLimit > eleCount) ? (onLimit - eleCount) : 0U;
      pKerPrivArgs->inRangeOut    = 1.0f;

      // cleared at count 0: idle, the output stays 0.0
      if (count == 0U) {
         pKerPrivArgs->firstOut = 0.0f;
         startCount             = periodSamples;
      }
   }

   pKerPrivArgs->onLimit       = onLimit;
   pKerPrivArgs->iterationWrap = pKerPrivArgs->iterationStep - wrap;
   pKerPrivArgs->frameWrap     = pKerPrivArgs->frameStep - wrap;

   // starting count of each lane
   for (uint32_t lane = 0; lane < eleCount; lane++) {
      pKerPrivArgs->startCount[lane] = (wrap == 0U) ? (startCount + lane) : ((startCount + lane) % periodSamples);
   }

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_set_ci<float>(AUDIOLIB_kernelHandle                  handle,
                                                               const AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs);
