// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_frameStatistics_priv.h"
#include <cmath>
#include <limits>

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_exec_cn(AUDIOLIB_kernelHandle handle,
                                                 void *restrict pIn,
                                                 void *restrict pOut,
                                                 void *restrict pIndex)
{
   AUDIOLIB_STATUS                    status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_frameStatistics_exec_cn");
   dataType *restrict pInLocalSrc  = (dataType *) pIn;
   dataType *restrict pOutLocalOut = (dataType *) pOut;
   int32_t *restrict pIndexLocal   = (int32_t *) pIndex;

   int32_t  numChannels      = pKerPrivArgs->numChannels;
   int32_t  blockSize        = pKerPrivArgs->blockSize;
   int32_t  strideInElements = pKerPrivArgs->strideInElements;
   uint32_t outputIndex      = pKerPrivArgs->initArgs.outputIndex;
   uint32_t statisticsType   = pKerPrivArgs->setArgs.statisticsType;

   for (int32_t sample = 0; sample < blockSize; sample++) {
      double  result = 0.0;
      int32_t index  = 0;

      if (statisticsType <= AUDIOLIB_FRAMESTATISTICS_MIN_ABS) {
         /* Strict compares in channel order: ties keep the lowest channel, and a NaN never compares true */
         uint32_t isMax =
             (statisticsType == AUDIOLIB_FRAMESTATISTICS_MAX) || (statisticsType == AUDIOLIB_FRAMESTATISTICS_MAX_ABS);
         uint32_t isAbs = (statisticsType >= AUDIOLIB_FRAMESTATISTICS_MAX_ABS);
         dataType best  = std::numeric_limits<dataType>::infinity();
         if (statisticsType == AUDIOLIB_FRAMESTATISTICS_MAX) {
            best = -std::numeric_limits<dataType>::infinity();
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) {
            best = (dataType) 0;
         }
         else {
            /* MIN and MIN_ABS start at +inf */
         }
         for (int32_t ch = 0; ch < numChannels; ch++) {
            dataType x = pInLocalSrc[ch * strideInElements + sample];
            if (isAbs == 1U) {
               x = std::fabs(x);
            }
            if (((isMax == 1U) && (x > best)) || ((isMax == 0U) && (x < best))) {
               best  = x;
               index = ch;
            }
         }
         result = (double) best;
      }
      else {
         double sum        = 0.0;
         double sumSquares = 0.0;
         for (int32_t ch = 0; ch < numChannels; ch++) {
            double x = (double) pInLocalSrc[ch * strideInElements + sample];
            sum += x;
            sumSquares += x * x;
         }
         double mean = sum / (double) numChannels;

         /* Two-pass population variance */
         double sumDeviations = 0.0;
         for (int32_t ch = 0; ch < numChannels; ch++) {
            double deviation = (double) pInLocalSrc[ch * strideInElements + sample] - mean;
            sumDeviations += deviation * deviation;
         }
         double variance = sumDeviations / (double) numChannels;

         if (statisticsType == AUDIOLIB_FRAMESTATISTICS_MEAN) {
            result = mean;
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_RMS) {
            result = std::sqrt(sumSquares / (double) numChannels);
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_STDDEV) {
            result = std::sqrt(variance);
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_VARIANCE) {
            result = variance;
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_AVG_ENERGY) {
            result = sumSquares / (double) numChannels;
         }
         else if (statisticsType == AUDIOLIB_FRAMESTATISTICS_SUM) {
            result = sum;
         }
         else {
            result = sumSquares;
         }
      }

      pOutLocalOut[sample] = (dataType) result;
      if (outputIndex == 1U) {
         pIndexLocal[sample] = index;
      }
   }

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                 void *restrict pIn,
                                                                 void *restrict pOut,
                                                                 void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pOut,
                                                                  void *restrict pIndex);
