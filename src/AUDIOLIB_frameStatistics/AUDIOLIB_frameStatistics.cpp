// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_frameStatistics_priv.h"

/* Bytes of one accumulator row: blockSize samples of the widest type (double), in whole vectors */
static int32_t AUDIOLIB_frameStatistics_scratchRowBytes(uint32_t blockSize)
{
   return (int32_t) (AUDIOLIB_ceilingDiv(blockSize * sizeof(double), (uint32_t) __C7X_VEC_SIZE_BYTES__) *
                     (uint32_t) __C7X_VEC_SIZE_BYTES__);
}

int32_t AUDIOLIB_frameStatistics_getHandleSize(AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs)
{
   /* The structure, room to align the accumulator rows, and the accumulator rows */
   int32_t privBufSize =
       (int32_t) sizeof(AUDIOLIB_frameStatistics_PrivArgs) + (int32_t) AUDIOLIB_FRAMESTATISTICS_SCRATCH_ALIGN_BYTES +
       (AUDIOLIB_FRAMESTATISTICS_SCRATCH_ROWS * AUDIOLIB_frameStatistics_scratchRowBytes(pKerInitArgs->blockSize));
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_init_checkParams(AUDIOLIB_kernelHandle                    handle,
                                          const AUDIOLIB_bufParams2D_t            *bufParamsIn,
                                          const AUDIOLIB_bufParams1D_t            *bufParamsOut,
                                          const AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_init_checkParams \n");

   if (handle == nullptr || bufParamsIn == nullptr || bufParamsOut == nullptr || pKerInitArgs == nullptr) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (bufParamsIn->data_type != bufParamsOut->data_type) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if ((bufParamsIn->dim_x == 0) || (bufParamsIn->dim_y == 0) || (bufParamsOut->dim_x != bufParamsIn->dim_x) ||
               (pKerInitArgs->blockSize != bufParamsIn->dim_x)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if ((bufParamsIn->stride_y < ((int32_t) bufParamsIn->dim_x * AUDIOLIB_sizeof(bufParamsIn->data_type))) ||
               ((bufParamsIn->stride_y % AUDIOLIB_sizeof(bufParamsIn->data_type)) != 0)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
      else if (pKerInitArgs->outputIndex > 1U) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                          const void *restrict pIn,
                                          const void *restrict pOut,
                                          const void *restrict pIndex)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_exec_checkParams \n");

   if ((handle == nullptr) || (pIn == nullptr) || (pOut == nullptr)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if ((((AUDIOLIB_frameStatistics_PrivArgs *) handle)->initArgs.outputIndex == 1U) && (pIndex == nullptr)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      status = AUDIOLIB_SUCCESS;
   }

   return status;
}

/* C7x exec function of a statistic: one exec per family and pass structure; the op of max/min and the square root
 * of rms and std are template constants */
template <typename dataType>
static void AUDIOLIB_frameStatistics_setExecute(AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs,
                                                uint32_t                           statisticsType)
{
   int32_t passVariant = pKerPrivArgs->passVariant;

   switch (statisticsType) {
   case AUDIOLIB_FRAMESTATISTICS_MAX:
      if (pKerPrivArgs->initArgs.outputIndex == 1U) {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         }
      }
      else {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX>;
            break;
         }
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_MIN:
      if (pKerPrivArgs->initArgs.outputIndex == 1U) {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         }
      }
      else {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN>;
            break;
         }
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_MAX_ABS:
      if (pKerPrivArgs->initArgs.outputIndex == 1U) {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         }
      }
      else {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>;
            break;
         }
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_MIN_ABS:
      if (pKerPrivArgs->initArgs.outputIndex == 1U) {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         }
      }
      else {
         switch (passVariant) {
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         default:
            pKerPrivArgs->execute =
                AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<dataType, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>;
            break;
         }
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_MEAN:
   case AUDIOLIB_FRAMESTATISTICS_SUM:
      switch (passVariant) {
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sum_upTo2Channels_exec_ci<dataType>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sum_upTo4Channels_exec_ci<dataType>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sum_upTo8Channels_exec_ci<dataType>;
         break;
      default:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sum_over8Channels_exec_ci<dataType>;
         break;
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_AVG_ENERGY:
   case AUDIOLIB_FRAMESTATISTICS_SUM_SQUARES:
      switch (passVariant) {
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<dataType, 0>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<dataType, 0>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<dataType, 0>;
         break;
      default:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<dataType, 0>;
         break;
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_RMS:
      switch (passVariant) {
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<dataType, 1>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<dataType, 1>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<dataType, 1>;
         break;
      default:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<dataType, 1>;
         break;
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_VARIANCE:
      switch (passVariant) {
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<dataType, 0>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<dataType, 0>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<dataType, 0>;
         break;
      default:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<dataType, 0>;
         break;
      }
      break;
   case AUDIOLIB_FRAMESTATISTICS_STDDEV:
   default:
      switch (passVariant) {
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<dataType, 1>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<dataType, 1>;
         break;
      case AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<dataType, 1>;
         break;
      default:
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<dataType, 1>;
         break;
      }
      break;
   }
}

/* Exec variant and output scale of a statistic */
static void AUDIOLIB_frameStatistics_selectStatistic(AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs,
                                                     uint32_t                           statisticsType)
{
   pKerPrivArgs->setArgs.statisticsType = statisticsType;

   if (pKerPrivArgs->initArgs.funcStyle == AUDIOLIB_FUNCTION_NATC) {
      if (pKerPrivArgs->dataType == AUDIOLIB_FLOAT32) {
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_exec_cn<float>;
      }
      else {
         pKerPrivArgs->execute = AUDIOLIB_frameStatistics_exec_cn<double>;
      }
   }
   else {
      if (pKerPrivArgs->dataType == AUDIOLIB_FLOAT32) {
         AUDIOLIB_frameStatistics_setExecute<float>(pKerPrivArgs, statisticsType);
      }
      else {
         AUDIOLIB_frameStatistics_setExecute<double>(pKerPrivArgs, statisticsType);
      }
   }

   /* Mean, rms and avgEnergy divide the sums by the channel count; sum and sum of squares keep them */
   if ((statisticsType == AUDIOLIB_FRAMESTATISTICS_MEAN) || (statisticsType == AUDIOLIB_FRAMESTATISTICS_RMS) ||
       (statisticsType == AUDIOLIB_FRAMESTATISTICS_AVG_ENERGY)) {
      pKerPrivArgs->outputScale = pKerPrivArgs->recipChannels;
   }
   else {
      pKerPrivArgs->outputScale = 1.0;
   }
}

AUDIOLIB_STATUS AUDIOLIB_frameStatistics_set(AUDIOLIB_kernelHandle             handle,
                                             AUDIOLIB_frameStatistics_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs->statisticsType > (uint32_t) AUDIOLIB_FRAMESTATISTICS_SUM_SQUARES) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      AUDIOLIB_frameStatistics_selectStatistic((AUDIOLIB_frameStatistics_PrivArgs *) handle,
                                               pKerSetArgs->statisticsType);
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_frameStatistics_get(AUDIOLIB_kernelHandle             handle,
                                             AUDIOLIB_frameStatistics_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if (handle == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (pKerSetArgs == NULL) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_frameStatistics_SetArgs));
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init(AUDIOLIB_kernelHandle                    handle,
                                              const AUDIOLIB_bufParams2D_t            *bufParamsIn,
                                              const AUDIOLIB_bufParams1D_t            *bufParamsOut,
                                              const AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                    status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_init \n");

   if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_FLOAT64)) {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   else {
      int32_t elementSize =
          (bufParamsIn->data_type == AUDIOLIB_FLOAT32) ? (int32_t) sizeof(float) : (int32_t) sizeof(double);

      pKerPrivArgs->dataType         = bufParamsIn->data_type;
      pKerPrivArgs->numChannels      = (int32_t) bufParamsIn->dim_y;
      pKerPrivArgs->blockSize        = (int32_t) bufParamsIn->dim_x;
      pKerPrivArgs->strideInElements = bufParamsIn->stride_y / elementSize;
      pKerPrivArgs->initArgs         = *pKerInitArgs;
      pKerPrivArgs->recipChannels    = 1.0 / (double) bufParamsIn->dim_y;
      pKerPrivArgs->absMask = (bufParamsIn->data_type == AUDIOLIB_FLOAT32) ? 0x7FFFFFFFull : 0x7FFFFFFFFFFFFFFFull;

      /* The accumulator rows start at the first aligned boundary after the structure */
      uintptr_t scratchStart = ((uintptr_t) handle + sizeof(AUDIOLIB_frameStatistics_PrivArgs) +
                                (uintptr_t) (AUDIOLIB_FRAMESTATISTICS_SCRATCH_ALIGN_BYTES - 1U)) &
                               ~(uintptr_t) (AUDIOLIB_FRAMESTATISTICS_SCRATCH_ALIGN_BYTES - 1U);
      pKerPrivArgs->pScratch        = (uint8_t *) scratchStart;
      pKerPrivArgs->scratchRowBytes = AUDIOLIB_frameStatistics_scratchRowBytes(pKerInitArgs->blockSize);

      if (pKerInitArgs->funcStyle != AUDIOLIB_FUNCTION_NATC) {
         if (bufParamsIn->data_type == AUDIOLIB_FLOAT32) {
            status = AUDIOLIB_frameStatistics_init_ci<float>(handle);
         }
         else {
            status = AUDIOLIB_frameStatistics_init_ci<double>(handle);
         }
      }

      /* MAX until AUDIOLIB_frameStatistics_set is called */
      AUDIOLIB_frameStatistics_selectStatistic(pKerPrivArgs, AUDIOLIB_FRAMESTATISTICS_MAX);
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_exec(AUDIOLIB_kernelHandle handle,
                              void *restrict pIn,
                              void *restrict pOut,
                              void *restrict pIndex)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_exec \n");

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pOut, pIndex);

   return status;
}
