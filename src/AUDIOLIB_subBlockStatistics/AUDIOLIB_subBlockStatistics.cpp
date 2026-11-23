// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_subBlockStatistics_priv.h"
#include <limits>

int32_t AUDIOLIB_subBlockStatistics_getHandleSize(AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs)
{
   int32_t privBufSize = sizeof(AUDIOLIB_subBlockStatistics_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_init_checkParams(AUDIOLIB_kernelHandle                       handle,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                             const AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_subBlockStatistics_init_checkParams \n");

   if ((handle == NULL) || (bufParamsIn == NULL) || (bufParamsOut == NULL) || (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (bufParamsIn->data_type != bufParamsOut->data_type) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (pKerInitArgs->streamMode > AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else if ((pKerInitArgs->streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) &&
               (pKerInitArgs->subBlockSize != bufParamsIn->dim_x)) {
         // stream mode merges the whole frame per call
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                             const void *restrict pIn,
                                                             const void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_subBlockStatistics_exec_checkParams \n");

   if ((pIn == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      status = AUDIOLIB_SUCCESS;
   }

   return status;
}

/**
 * @brief API to set the kernel
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_set(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_subBlockStatistics_SetArgs *pKerSetArgs)
{
   // handle and pKerSetArgs are checked by the C wrapper below, the only caller
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                               streamMode   = pKerPrivArgs->streamMode;

   // Force per-channel parameters when numChannels == 1
   uint8_t flagPerChanStats = (pKerPrivArgs->numChannels == 1U) ? (uint8_t) 1U : pKerSetArgs->flagPerChanStats;

   // both checks run before the handle changes, so a rejected call leaves the last accepted settings in place
   if (pKerSetArgs->statisticsType > AUDIOLIB_STAT_SUM_SQUARES) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else if ((streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) && (flagPerChanStats == 1) &&
            (pKerPrivArgs->numChannels > 1)) {
      // stream mode keeps one running statistic of all channels: no per-channel states
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      memcpy(&pKerPrivArgs->setArgs, pKerSetArgs, sizeof(AUDIOLIB_subBlockStatistics_SetArgs));
      pKerPrivArgs->flagPerChanStats = flagPerChanStats;
      pKerPrivArgs->statisticsType   = pKerSetArgs->statisticsType;

      // Set execute function based on statistics type, stream mode and funcStyle
      if ((streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) && (pKerSetArgs->funcStyle == AUDIOLIB_FUNCTION_NATC)) {
         pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_stream_exec_cn<dataType>;
      }
      else if (streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
         // one running state of all channels: the whole frame is one stream
         switch (pKerSetArgs->statisticsType) {
         case AUDIOLIB_STAT_MAX:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_stream_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MIN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_min_stream_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MAX_ABS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_maxAbs_stream_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MEAN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_add_stream_exec_ci<dataType, AUDIOLIB_STAT_MEAN>;
            break;
         case AUDIOLIB_STAT_RMS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<dataType, AUDIOLIB_STAT_RMS>;
            break;
         case AUDIOLIB_STAT_STDDEV:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<dataType, AUDIOLIB_STAT_STDDEV>;
            break;
         case AUDIOLIB_STAT_VARIANCE:
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<dataType, AUDIOLIB_STAT_VARIANCE>;
            break;
         case AUDIOLIB_STAT_AVG_ENERGY:
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<dataType, AUDIOLIB_STAT_AVG_ENERGY>;
            break;
         case AUDIOLIB_STAT_SUM:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_add_stream_exec_ci<dataType, AUDIOLIB_STAT_SUM>;
            break;
         case AUDIOLIB_STAT_SUM_SQUARES:
         default: // statisticsType is checked above
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<dataType, AUDIOLIB_STAT_SUM_SQUARES>;
            break;
         }
      }
      else if (pKerSetArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
         switch (pKerSetArgs->statisticsType) {
         case AUDIOLIB_STAT_MAX:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_MIN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_min_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_MAX_ABS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_maxAbs_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_MEAN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_mean_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_RMS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_rms_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_STDDEV:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_stdDev_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_VARIANCE:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_variance_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_AVG_ENERGY:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_SUM:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_add_exec_cn<dataType>;
            break;
         case AUDIOLIB_STAT_SUM_SQUARES:
         default: // statisticsType is checked above
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn<dataType>;
            break;
         }
      }
      else if ((pKerPrivArgs->flagPerChanStats == 0) && (pKerPrivArgs->outputBlockSize == 1)) {
         // all channels, one sub-block per frame: the frame is read once as one stream
         switch (pKerSetArgs->statisticsType) {
         case AUDIOLIB_STAT_MAX:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_frame_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MIN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_min_frame_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MAX_ABS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_maxAbs_frame_exec_ci<dataType>;
            break;
         case AUDIOLIB_STAT_MEAN:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_add_frame_exec_ci<dataType, AUDIOLIB_STAT_MEAN>;
            break;
         case AUDIOLIB_STAT_RMS:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<dataType, AUDIOLIB_STAT_RMS>;
            break;
         case AUDIOLIB_STAT_STDDEV:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<dataType, AUDIOLIB_STAT_STDDEV>;
            break;
         case AUDIOLIB_STAT_VARIANCE:
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<dataType, AUDIOLIB_STAT_VARIANCE>;
            break;
         case AUDIOLIB_STAT_AVG_ENERGY:
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<dataType, AUDIOLIB_STAT_AVG_ENERGY>;
            break;
         case AUDIOLIB_STAT_SUM:
            pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_add_frame_exec_ci<dataType, AUDIOLIB_STAT_SUM>;
            break;
         case AUDIOLIB_STAT_SUM_SQUARES:
         default: // statisticsType is checked above
            pKerPrivArgs->execute =
                AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<dataType, AUDIOLIB_STAT_SUM_SQUARES>;
            break;
         }
      }
      else {
         // all-channel sub-blocks with an odd vector count take the variant that reads the last vector of each SE after
         // the pair loop (per channel, rows are padded to an even count)
         uint32_t oddVectors = (pKerPrivArgs->flagPerChanStats == 0) ? (pKerPrivArgs->wBlocksArray[0] % 2U) : 0U;
         // the sum loops (mean, sum, rms, avgEnergy, sumSquares) read 4 vectors per SE per trip: their variant takes
         // the 0..3 vectors left after the 2 first ones and the 4-vector trips
         uint32_t sumTailVectors = (pKerPrivArgs->vectorsPerSe[pKerPrivArgs->flagPerChanStats] - 2U) % 4U;
         // the square sums (rms, avgEnergy, sumSquares) read 2 vectors per SE per trip in double: tails 0..1, and the
         // template arguments of the tail-2/3 variants fold to 0/1 at compile time, so no double variant is unused
         const uint32_t squareTrip  = (sizeof(dataType) == sizeof(float)) ? 4U : 2U;
         uint32_t squareTailVectors = (pKerPrivArgs->vectorsPerSe[pKerPrivArgs->flagPerChanStats] - 2U) % squareTrip;
         switch (pKerSetArgs->statisticsType) {
         case AUDIOLIB_STAT_MAX:
            pKerPrivArgs->execute = (oddVectors == 1U) ? AUDIOLIB_subBlockStatistics_max_exec_ci<dataType, 1>
                                                       : AUDIOLIB_subBlockStatistics_max_exec_ci<dataType, 0>;
            break;
         case AUDIOLIB_STAT_MIN:
            pKerPrivArgs->execute = (oddVectors == 1U) ? AUDIOLIB_subBlockStatistics_min_exec_ci<dataType, 1>
                                                       : AUDIOLIB_subBlockStatistics_min_exec_ci<dataType, 0>;
            break;
         case AUDIOLIB_STAT_MAX_ABS:
            pKerPrivArgs->execute = (oddVectors == 1U) ? AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<dataType, 1>
                                                       : AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<dataType, 0>;
            break;
         case AUDIOLIB_STAT_MEAN:
            pKerPrivArgs->execute = (sumTailVectors == 0U)   ? AUDIOLIB_subBlockStatistics_mean_exec_ci<dataType, 0>
                                    : (sumTailVectors == 1U) ? AUDIOLIB_subBlockStatistics_mean_exec_ci<dataType, 1>
                                    : (sumTailVectors == 2U) ? AUDIOLIB_subBlockStatistics_mean_exec_ci<dataType, 2>
                                                             : AUDIOLIB_subBlockStatistics_mean_exec_ci<dataType, 3>;
            break;
         case AUDIOLIB_STAT_RMS:
            pKerPrivArgs->execute = (squareTailVectors == 0U)   ? AUDIOLIB_subBlockStatistics_rms_exec_ci<dataType, 0>
                                    : (squareTailVectors == 1U) ? AUDIOLIB_subBlockStatistics_rms_exec_ci<dataType, 1>
                                                                : (squareTailVectors == 2U)
                                        ? AUDIOLIB_subBlockStatistics_rms_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 2 : 0 > : AUDIOLIB_subBlockStatistics_rms_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 3 : 1 > ;
            break;
         case AUDIOLIB_STAT_STDDEV:
            pKerPrivArgs->execute = (oddVectors == 1U) ? AUDIOLIB_subBlockStatistics_stdDev_exec_ci<dataType, 1>
                                                       : AUDIOLIB_subBlockStatistics_stdDev_exec_ci<dataType, 0>;
            break;
         case AUDIOLIB_STAT_VARIANCE:
            pKerPrivArgs->execute = (oddVectors == 1U) ? AUDIOLIB_subBlockStatistics_variance_exec_ci<dataType, 1>
                                                       : AUDIOLIB_subBlockStatistics_variance_exec_ci<dataType, 0>;
            break;
         case AUDIOLIB_STAT_AVG_ENERGY:
            pKerPrivArgs->execute =
                (squareTailVectors == 0U)   ? AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<dataType, 0>
                : (squareTailVectors == 1U) ? AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<dataType, 1>
                                            : (squareTailVectors == 2U)
                    ? AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 2 : 0 > : AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 3 : 1 > ;
            break;
         case AUDIOLIB_STAT_SUM:
            pKerPrivArgs->execute = (sumTailVectors == 0U)   ? AUDIOLIB_subBlockStatistics_add_exec_ci<dataType, 0>
                                    : (sumTailVectors == 1U) ? AUDIOLIB_subBlockStatistics_add_exec_ci<dataType, 1>
                                    : (sumTailVectors == 2U) ? AUDIOLIB_subBlockStatistics_add_exec_ci<dataType, 2>
                                                             : AUDIOLIB_subBlockStatistics_add_exec_ci<dataType, 3>;
            break;
         case AUDIOLIB_STAT_SUM_SQUARES:
         default: // statisticsType is checked above
            pKerPrivArgs->execute = (squareTailVectors == 0U) ? AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<dataType, 0>
                                    : (squareTailVectors == 1U)
                                        ? AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<dataType, 1>
                                        : (squareTailVectors == 2U)
                                        ? AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 2 : 0 > : AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci < dataType,
            (sizeof(dataType) == sizeof(float)) ? 3 : 1 > ;
            break;
         }
      }

      // a new statistic restarts the running state from its identity value, so the first exec needs no special case
      if (streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
         pKerPrivArgs->streamCount = 0.0;
         pKerPrivArgs->streamValue =
             (pKerSetArgs->statisticsType == AUDIOLIB_STAT_MAX)   ? -std::numeric_limits<double>::infinity()
             : (pKerSetArgs->statisticsType == AUDIOLIB_STAT_MIN) ? std::numeric_limits<double>::infinity()
                                                                  : 0.0;
         pKerPrivArgs->streamM2 = 0.0;
      }
   }

   return status;
}

// Non-template wrapper function with C linkage
extern "C" AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_set(AUDIOLIB_kernelHandle                handle,
                                                           AUDIOLIB_subBlockStatistics_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_ERR_INVALID_TYPE;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   // the data type is read from the handle, so both pointers are checked first
   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerPrivArgs->dataType == AUDIOLIB_FLOAT32) {
      status = AUDIOLIB_subBlockStatistics_set<float>(handle, pKerSetArgs);
   }
   else if (pKerPrivArgs->dataType == AUDIOLIB_FLOAT64) {
      status = AUDIOLIB_subBlockStatistics_set<double>(handle, pKerSetArgs);
   }
   else {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   return status;
}

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_get(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_subBlockStatistics_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if (handle == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_subBlockStatistics_SetArgs));
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init(AUDIOLIB_kernelHandle                       handle,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsIn,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsOut,
                                                 const AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_subBlockStatistics_init \n");

   // Validate inputs to prevent divide-by-zero and invalid configurations
   if (bufParamsIn->dim_x == 0 || pKerInitArgs->subBlockSize == 0) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   // Check if inputBlockSize is a multiple of subBlockSize
   else if (bufParamsIn->dim_x % pKerInitArgs->subBlockSize != 0) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      pKerPrivArgs->inputBlockSize  = bufParamsIn->dim_x;
      pKerPrivArgs->subBlockSize    = pKerInitArgs->subBlockSize;
      pKerPrivArgs->outputBlockSize = pKerPrivArgs->inputBlockSize / pKerPrivArgs->subBlockSize;
      pKerPrivArgs->numChannels     = bufParamsIn->dim_y;
      // FLOAT32 or FLOAT64 (any other type is rejected below)
      int32_t elementSize =
          (bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? (int32_t) sizeof(double) : (int32_t) sizeof(float);
      pKerPrivArgs->strideInElements  = bufParamsIn->stride_y / elementSize;
      pKerPrivArgs->strideOutElements = bufParamsOut->stride_y / elementSize;
      pKerPrivArgs->dataType          = bufParamsIn->data_type;
      pKerPrivArgs->streamMode        = pKerInitArgs->streamMode;

      // FLOAT32 or FLOAT64 only, as init_checkParams; the type is recorded first, so set() rejects this handle too
      if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else {
         if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_exec_cn<float>;
            }
            else {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_exec_cn<double>;
            }
         }
         else {
            if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_exec_ci<float, 0>;
               status                = AUDIOLIB_subBlockStatistics_init_ci<float>(handle, bufParamsIn, bufParamsOut);
            }
            else {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_exec_ci<double, 0>;
               status                = AUDIOLIB_subBlockStatistics_init_ci<double>(handle, bufParamsIn, bufParamsOut);
            }
         }

         // init_ci only builds templates and cannot fail, so the stream state is set up whenever stream mode is ON
         if (pKerPrivArgs->streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
            // until set() selects a statistic, stream mode runs max of all channels
            pKerPrivArgs->statisticsType   = AUDIOLIB_STAT_MAX;
            pKerPrivArgs->flagPerChanStats = (pKerPrivArgs->numChannels == 1) ? 1 : 0;
            if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
               if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
                  pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_stream_exec_cn<float>;
               }
               else {
                  pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_stream_exec_cn<double>;
               }
            }
            else if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_stream_exec_ci<float>;
            }
            else {
               pKerPrivArgs->execute = AUDIOLIB_subBlockStatistics_max_stream_exec_ci<double>;
            }
            // the identity value of max
            pKerPrivArgs->streamCount = 0.0;
            pKerPrivArgs->streamValue = -std::numeric_limits<double>::infinity();
            pKerPrivArgs->streamM2    = 0.0;
         }
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_subBlockStatistics_exec \n");

   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pOut);

   return status;
}
