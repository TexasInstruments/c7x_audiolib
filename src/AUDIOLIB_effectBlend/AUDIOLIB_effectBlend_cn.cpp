// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/**
******************************************************************************
*  @file     AUDIOLIB_effectBlend_cn.cpp
*
*  @brief    Natural C reference implementation of AUDIOLIB_effectBlend.
*
*  @version  0.1 - Dec 2026 : Initial Version
*
*******************************************************************************
*/
#include "AUDIOLIB_effectBlend_priv.h"
#include <cmath>

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_cn(AUDIOLIB_kernelHandle handle,
                                             void *restrict pDry,
                                             void *restrict pWet,
                                             void *restrict pOut)
{
   AUDIOLIB_STATUS                status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (AUDIOLIB_effectBlend_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_effectBlend_exec_cn");

   const dataType *restrict pDryLocal = (const dataType *) pDry;
   const dataType *restrict pWetLocal = (const dataType *) pWet;
   dataType *restrict pOutLocal       = (dataType *) pOut;

   const uint32_t numCols           = pKerPrivArgs->numCols;
   const uint32_t numRows           = pKerPrivArgs->numRows;
   const uint32_t strideDryElements = pKerPrivArgs->strideDryElements;
   const uint32_t strideWetElements = pKerPrivArgs->strideWetElements;
   const uint32_t strideOutElements = pKerPrivArgs->strideOutElements;
   const uint8_t  isInterleaved     = pKerPrivArgs->isInterleaved;

   const dataType alpha         = (dataType) pKerPrivArgs->smoothingCoefficient;
   const dataType oneMinusAlpha = (dataType) 1 - alpha;
   const dataType targetDry     = (dataType) pKerPrivArgs->targetGainDry;
   const dataType targetWet     = (dataType) pKerPrivArgs->targetGainWet;
   dataType       gainDry       = (dataType) pKerPrivArgs->currentGainDry;
   dataType       gainWet       = (dataType) pKerPrivArgs->currentGainWet;

   /* Planar: one gain update per column (sample), applied down the rows (channels).
      Interleaved: one gain update per row (sample), applied across the columns (channels). */
   const uint32_t numGainUpdates     = (isInterleaved != 0U) ? numRows : numCols;
   const uint32_t elemsPerGainUpdate = (isInterleaved != 0U) ? numCols : numRows;

   const uint32_t converged =
       (uint32_t) ((std::fabs(gainDry - targetDry) < (dataType) AUDIOLIB_EFFECTBLEND_GAIN_EPSILON) &&
                   (std::fabs(gainWet - targetWet) < (dataType) AUDIOLIB_EFFECTBLEND_GAIN_EPSILON));

   if (converged != 0U) {
      gainDry = targetDry;
      gainWet = targetWet;
   }
   else {
      /* Nothing to do here */
   }

   for (uint32_t upd = 0; upd < numGainUpdates; upd++) {
      if (converged == 0U) {
         gainDry = (alpha * gainDry) + (oneMinusAlpha * targetDry);
         gainWet = (alpha * gainWet) + (oneMinusAlpha * targetWet);
      }
      else {
         /* Nothing to do here */
      }
      for (uint32_t e = 0; e < elemsPerGainUpdate; e++) {
         const uint32_t row    = (isInterleaved != 0U) ? upd : e;
         const uint32_t col    = (isInterleaved != 0U) ? e : upd;
         const dataType dryVal = pDryLocal[(row * strideDryElements) + col];
         const dataType wetVal = pWetLocal[(row * strideWetElements) + col];

         pOutLocal[(row * strideOutElements) + col] = (dryVal * gainDry) + (wetVal * gainWet);
      }
   }

   pKerPrivArgs->currentGainDry = (double) gainDry;
   pKerPrivArgs->currentGainWet = (double) gainWet;

   return status;
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                             void *restrict pDry,
                                                             void *restrict pWet,
                                                             void *restrict pOut);

template AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pDry,
                                                              void *restrict pWet,
                                                              void *restrict pOut);

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend_cn.cpp                               */
/* ======================================================================== */
