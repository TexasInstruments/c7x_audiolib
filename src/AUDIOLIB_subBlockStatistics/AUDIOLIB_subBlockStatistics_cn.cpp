// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_subBlockStatistics_priv.h"
#include <cmath>
#include <limits>

// Templatized inline functions for per-channel statistics
template <typename dataType> inline dataType AUDIOLIB_perChan_max_exec_cn(const dataType *data, uint32_t size)
{
   dataType max_val = data[0];
   for (uint32_t i = 1; i < size; ++i) {
      if (data[i] > max_val)
         max_val = data[i];
   }
   return max_val;
}

template <typename dataType> inline dataType AUDIOLIB_perChan_min_exec_cn(const dataType *data, uint32_t size)
{
   dataType min_val = data[0];
   for (uint32_t i = 1; i < size; ++i) {
      if (data[i] < min_val)
         min_val = data[i];
   }
   return min_val;
}

template <typename dataType> inline dataType AUDIOLIB_perChan_maxAbs_exec_cn(const dataType *data, uint32_t size)
{
   dataType max_abs = std::abs(data[0]);
   for (uint32_t i = 1; i < size; ++i) {
      dataType abs_val = std::abs(data[i]);
      if (abs_val > max_abs)
         max_abs = abs_val;
   }
   return max_abs;
}

template <typename dataType> inline dataType AUDIOLIB_perChan_mean_exec_cn(const dataType *data, uint32_t size)
{
   dataType sum = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      sum += data[i];
   }
   return sum / static_cast<dataType>(size);
}

template <typename dataType> inline dataType AUDIOLIB_perChan_rms_exec_cn(const dataType *data, uint32_t size)
{
   dataType sum_squares = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      sum_squares += data[i] * data[i];
   }
   return std::sqrt(sum_squares / static_cast<dataType>(size));
}

template <typename dataType> inline dataType AUDIOLIB_perChan_stdDev_exec_cn(const dataType *data, uint32_t size)
{
   dataType mean          = AUDIOLIB_perChan_mean_exec_cn(data, size);
   dataType sumSquaredDev = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      dataType dev = data[i] - mean;
      sumSquaredDev += dev * dev;
   }
   return std::sqrt(sumSquaredDev / static_cast<dataType>(size));
}

template <typename dataType> inline dataType AUDIOLIB_perChan_var_exec_cn(const dataType *data, uint32_t size)
{
   dataType mean          = AUDIOLIB_perChan_mean_exec_cn(data, size);
   dataType sumSquaredDev = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      dataType dev = data[i] - mean;
      sumSquaredDev += dev * dev;
   }
   return sumSquaredDev / static_cast<dataType>(size);
}

template <typename dataType> inline dataType AUDIOLIB_perChan_avgEnergy_exec_cn(const dataType *data, uint32_t size)
{
   dataType sum_squares = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      sum_squares += data[i] * data[i];
   }
   return sum_squares / static_cast<dataType>(size);
}

template <typename dataType> inline dataType AUDIOLIB_perChan_add_exec_cn(const dataType *data, uint32_t size)
{
   dataType sum = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      sum += data[i];
   }
   return sum;
}

template <typename dataType> inline dataType AUDIOLIB_perChan_sqrAdd_exec_cn(const dataType *data, uint32_t size)
{
   dataType sum_squares = dataType(0);
   for (uint32_t i = 0; i < size; ++i) {
      sum_squares += data[i] * data[i];
   }
   return sum_squares;
}

// Templatized inline functions for all-channel statistics
template <typename dataType>
inline dataType AUDIOLIB_allChan_max_exec_cn(const dataType *pInLocal,
                                             uint32_t        subBlockSize,
                                             uint32_t        channels,
                                             uint32_t        strideIn,
                                             uint32_t        subBlockIdx)
{
   dataType max_val = pInLocal[0 * strideIn + subBlockIdx * subBlockSize];
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType val = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
         if (val > max_val)
            max_val = val;
      }
   }
   return max_val;
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_min_exec_cn(const dataType *pInLocal,
                                             uint32_t        subBlockSize,
                                             uint32_t        channels,
                                             uint32_t        strideIn,
                                             uint32_t        subBlockIdx)
{
   dataType min_val = pInLocal[0 * strideIn + subBlockIdx * subBlockSize];
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType val = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
         if (val < min_val)
            min_val = val;
      }
   }
   return min_val;
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_maxAbs_exec_cn(const dataType *pInLocal,
                                                uint32_t        subBlockSize,
                                                uint32_t        channels,
                                                uint32_t        strideIn,
                                                uint32_t        subBlockIdx)
{
   dataType max_abs = std::abs(pInLocal[0 * strideIn + subBlockIdx * subBlockSize]);
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType abs_val = std::abs(pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j]);
         if (abs_val > max_abs)
            max_abs = abs_val;
      }
   }
   return max_abs;
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_mean_exec_cn(const dataType *pInLocal,
                                              uint32_t        subBlockSize,
                                              uint32_t        channels,
                                              uint32_t        strideIn,
                                              uint32_t        subBlockIdx)
{
   dataType sum          = dataType(0);
   uint32_t totalSamples = subBlockSize * channels;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         sum += pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
      }
   }
   return sum / static_cast<dataType>(totalSamples);
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_rms_exec_cn(const dataType *pInLocal,
                                             uint32_t        subBlockSize,
                                             uint32_t        channels,
                                             uint32_t        strideIn,
                                             uint32_t        subBlockIdx)
{
   dataType sum_squares  = dataType(0);
   uint32_t totalSamples = subBlockSize * channels;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType val = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
         sum_squares += val * val;
      }
   }
   return std::sqrt(sum_squares / static_cast<dataType>(totalSamples));
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_stdDev_exec_cn(const dataType *pInLocal,
                                                uint32_t        subBlockSize,
                                                uint32_t        channels,
                                                uint32_t        strideIn,
                                                uint32_t        subBlockIdx)
{
   dataType mean          = AUDIOLIB_allChan_mean_exec_cn(pInLocal, subBlockSize, channels, strideIn, subBlockIdx);
   dataType sumSquaredDev = dataType(0);
   uint32_t totalSamples  = subBlockSize * channels;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType dev = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j] - mean;
         sumSquaredDev += dev * dev;
      }
   }
   return std::sqrt(sumSquaredDev / static_cast<dataType>(totalSamples));
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_var_exec_cn(const dataType *pInLocal,
                                             uint32_t        subBlockSize,
                                             uint32_t        channels,
                                             uint32_t        strideIn,
                                             uint32_t        subBlockIdx)
{
   dataType mean          = AUDIOLIB_allChan_mean_exec_cn(pInLocal, subBlockSize, channels, strideIn, subBlockIdx);
   dataType sumSquaredDev = dataType(0);
   uint32_t totalSamples  = subBlockSize * channels;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType dev = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j] - mean;
         sumSquaredDev += dev * dev;
      }
   }
   return sumSquaredDev / static_cast<dataType>(totalSamples);
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_avgEnergy_exec_cn(const dataType *pInLocal,
                                                   uint32_t        subBlockSize,
                                                   uint32_t        channels,
                                                   uint32_t        strideIn,
                                                   uint32_t        subBlockIdx)
{
   dataType sum_squares  = dataType(0);
   uint32_t totalSamples = subBlockSize * channels;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType val = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
         sum_squares += val * val;
      }
   }
   return sum_squares / static_cast<dataType>(totalSamples);
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_add_exec_cn(const dataType *pInLocal,
                                             uint32_t        subBlockSize,
                                             uint32_t        channels,
                                             uint32_t        strideIn,
                                             uint32_t        subBlockIdx)
{
   dataType sum = dataType(0);
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         sum += pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
      }
   }
   return sum;
}

template <typename dataType>
inline dataType AUDIOLIB_allChan_sqrAdd_exec_cn(const dataType *pInLocal,
                                                uint32_t        subBlockSize,
                                                uint32_t        channels,
                                                uint32_t        strideIn,
                                                uint32_t        subBlockIdx)
{
   dataType sum_squares = dataType(0);
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t j = 0; j < subBlockSize; ++j) {
         dataType val = pInLocal[ch * strideIn + subBlockIdx * subBlockSize + j];
         sum_squares += val * val;
      }
   }
   return sum_squares;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_max_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_max_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_min_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_min_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_min_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_maxAbs_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_maxAbs_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_maxAbs_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_mean_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_mean_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_mean_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_rms_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_rms_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_rms_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stdDev_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_stdDev_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_stdDev_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_stdDev_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_variance_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_var_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_var_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_avgEnergy_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_avgEnergy_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_add_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_add_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_add_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize   = pKerPrivArgs->inputBlockSize;
   uint32_t subBlockSize     = pKerPrivArgs->subBlockSize;
   uint32_t channels         = pKerPrivArgs->numChannels;
   uint32_t strideIn         = pKerPrivArgs->strideInElements;
   uint32_t strideOut        = pKerPrivArgs->strideOutElements;
   uint8_t  flagPerChanStats = pKerPrivArgs->flagPerChanStats;

   if (flagPerChanStats) {
      // Per-channel statistics
      for (uint32_t ch = 0; ch < channels; ++ch) {
         for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
            dataType *subblock            = pInLocal + (ch * strideIn + i * subBlockSize);
            pOutLocal[ch * strideOut + i] = AUDIOLIB_perChan_sqrAdd_exec_cn(subblock, subBlockSize);
         }
      }
   }
   else {
      // All-channel statistics
      for (uint32_t i = 0; i < (inputBlockSize / subBlockSize); ++i) {
         pOutLocal[i] = AUDIOLIB_allChan_sqrAdd_exec_cn(pInLocal, subBlockSize, channels, strideIn, i);
      }
   }

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stream_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_subBlockStatistics_stream_exec_cn");

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint32_t inputBlockSize = pKerPrivArgs->inputBlockSize;
   uint32_t channels       = pKerPrivArgs->numChannels;
   uint32_t strideIn       = pKerPrivArgs->strideInElements;
   uint8_t  statisticsType = pKerPrivArgs->statisticsType;

   // one running state for all channels
   double na = pKerPrivArgs->streamCount;                   // samples merged so far
   double nb = (double) inputBlockSize * (double) channels; // samples of this frame
   double n  = na + nb;

   // block sums of this frame, in float64; shifted sums about the frame's first sample for variance/stdDev
   double shift    = (double) pInLocal[0];
   double blockMax = -std::numeric_limits<double>::infinity();
   double blockMin = std::numeric_limits<double>::infinity();
   double blockAbs = 0.0;
   double sum      = 0.0;
   double sumSq    = 0.0;
   double sumD     = 0.0;
   double sumDSq   = 0.0;
   for (uint32_t ch = 0; ch < channels; ++ch) {
      for (uint32_t i = 0; i < inputBlockSize; ++i) {
         double x = (double) pInLocal[ch * strideIn + i];
         double d = x - shift;
         blockMax = (x > blockMax) ? x : blockMax;
         blockMin = (x < blockMin) ? x : blockMin;
         blockAbs = (std::fabs(x) > blockAbs) ? std::fabs(x) : blockAbs;
         sum += x;
         sumSq += x * x;
         sumD += d;
         sumDSq += d * d;
      }
   }

   double value  = pKerPrivArgs->streamValue;
   double m2     = pKerPrivArgs->streamM2;
   double result = 0.0;
   switch (statisticsType) {
   case AUDIOLIB_STAT_MAX:
      value  = (blockMax > value) ? blockMax : value;
      result = value;
      break;
   case AUDIOLIB_STAT_MIN:
      value  = (blockMin < value) ? blockMin : value;
      result = value;
      break;
   case AUDIOLIB_STAT_MAX_ABS:
      value  = (blockAbs > value) ? blockAbs : value;
      result = value;
      break;
   case AUDIOLIB_STAT_MEAN:
      value += sum;
      result = value / n;
      break;
   case AUDIOLIB_STAT_RMS:
      value += sumSq;
      result = std::sqrt(value / n);
      break;
   case AUDIOLIB_STAT_STDDEV:
   case AUDIOLIB_STAT_VARIANCE: {
      // Chan et al. merge of the frame (nb samples) into the running mean and M2 (na samples)
      double blockMean = shift + sumD / nb;
      double blockM2   = sumDSq - sumD * sumD / nb;
      blockM2          = (blockM2 > 0.0) ? blockM2 : 0.0; // rounding can make it slightly negative
      double delta     = blockMean - value;
      value            = value + delta * nb / n;
      m2               = m2 + blockM2 + delta * delta * na * nb / n;
      result           = (statisticsType == AUDIOLIB_STAT_VARIANCE) ? m2 / n : std::sqrt(m2 / n);
      break;
   }
   case AUDIOLIB_STAT_AVG_ENERGY:
      value += sumSq;
      result = value / n;
      break;
   case AUDIOLIB_STAT_SUM:
      value += sum;
      result = value;
      break;
   case AUDIOLIB_STAT_SUM_SQUARES:
   default: // set() accepts only AUDIOLIB_StatisticsType values
      value += sumSq;
      result = value;
      break;
   }

   pKerPrivArgs->streamValue = value;
   pKerPrivArgs->streamM2    = m2;
   pOutLocal[0]              = (dataType) result;
   pKerPrivArgs->streamCount = n;

   return status;
}

// explicit instantiation for the different data type versions
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_cn<float>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_cn<double>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_cn<double>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_cn<double>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_cn<double>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_cn<double>(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stream_exec_cn<float>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stream_exec_cn<double>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
