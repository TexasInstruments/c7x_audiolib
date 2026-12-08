// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/**
******************************************************************************
*  @file     AUDIOLIB_effectBlend.cpp
*
*  @brief    Public API of AUDIOLIB_effectBlend: parameter checks, init, set/get, perfEst and
*            the exec dispatcher.
*
*  @version  0.1 - Dec 2026 : Initial Version
*
*******************************************************************************
*/
#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_effectBlend_priv.h"
#include <cmath>

/* Checks one buffer descriptor against the dry descriptor: same type, same shape, valid stride. */
static AUDIOLIB_STATUS AUDIOLIB_effectBlend_checkBufParams(const AUDIOLIB_bufParams2D_t *bufParams,
                                                           const AUDIOLIB_bufParams2D_t *bufParamsDry)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if (bufParams->data_type != bufParamsDry->data_type) {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   else if ((bufParams->dim_x != bufParamsDry->dim_x) || (bufParams->dim_y != bufParamsDry->dim_y)) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }
   else if (bufParams->stride_y < (int32_t) (bufParams->dim_x * AUDIOLIB_sizeof(bufParams->data_type))) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }
   else {
      /* Nothing to do here */
   }

   return status;
}

/* Stores one value of a dataType lane table. */
static void AUDIOLIB_effectBlend_setLane(uint8_t *pTable, uint32_t dataType, uint32_t lane, double value)
{
   if (dataType == (uint32_t) AUDIOLIB_FLOAT32) {
      ((float *) pTable)[lane] = (float) value;
   }
   else {
      ((double *) pTable)[lane] = value;
   }
}

/* Derives the per-lane, per-vector, per-chunk and per-frame decay factors of the smoothing
   coefficient used by the optimized ramp. Alpha is rounded to the sample type first, as the
   per-sample recursion uses it. Interleaved ramp vectors hold gain quads (dry[n], wet[n],
   wet[n + 1], dry[n + 1]): a vector spans L / 2 samples and two lanes share each power. */
static void AUDIOLIB_effectBlend_setRampFactors(AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs)
{
   const double   alpha      = (pKerPrivArgs->dataType == (uint32_t) AUDIOLIB_FLOAT32)
                                   ? (double) (float) pKerPrivArgs->smoothingCoefficient
                                   : pKerPrivArgs->smoothingCoefficient;
   const uint32_t eleSize    = (uint32_t) AUDIOLIB_sizeof(pKerPrivArgs->dataType);
   const uint32_t numLanes   = (uint32_t) (__C7X_VEC_SIZE_BITS__ / 8) / eleSize;
   const uint32_t laneShift  = (pKerPrivArgs->isInterleaved != 0U) ? 1U : 0U;
   const uint32_t vecSamples = numLanes >> laneShift;

   for (uint32_t lane = 0; lane < numLanes; lane++) {
      const double   power   = std::pow(alpha, (double) ((lane >> laneShift) + 1U));
      const uint32_t quadPos = lane & 3U;
      const uint32_t isDry   = ((pKerPrivArgs->isInterleaved == 0U) || (quadPos == AUDIOLIB_EFFECTBLEND_QUAD_DRY0_LANE) ||
                                (quadPos == AUDIOLIB_EFFECTBLEND_QUAD_DRY1_LANE))
                                   ? 1U
                                   : 0U;
      const uint32_t isWet   = ((pKerPrivArgs->isInterleaved == 0U) || (isDry == 0U)) ? 1U : 0U;

      AUDIOLIB_effectBlend_setLane(pKerPrivArgs->lanePowersDry, pKerPrivArgs->dataType, lane,
                                   (isDry != 0U) ? power : 0.0);
      AUDIOLIB_effectBlend_setLane(pKerPrivArgs->lanePowersWet, pKerPrivArgs->dataType, lane,
                                   (isWet != 0U) ? power : 0.0);
      AUDIOLIB_effectBlend_setLane(pKerPrivArgs->rampTargets, pKerPrivArgs->dataType, lane,
                                   (isDry != 0U) ? pKerPrivArgs->targetGainDry : pKerPrivArgs->targetGainWet);
   }

   pKerPrivArgs->vectorFactor = std::pow(alpha, (double) vecSamples);
   pKerPrivArgs->ramp2Factor  = std::pow(alpha, (double) (2U * numLanes));
   pKerPrivArgs->chunkFactor  = std::pow(alpha, (double) pKerPrivArgs->chunkSamples);
   pKerPrivArgs->frameFactor  = std::pow(alpha, (double) pKerPrivArgs->numSamples);
}

int32_t AUDIOLIB_effectBlend_getHandleSize(const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs)
{
   (void) pKerInitArgs; /* The handle size does not depend on the init arguments. */

   int32_t privBufSize = (int32_t) sizeof(AUDIOLIB_effectBlend_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_checkParams(AUDIOLIB_kernelHandle                handle,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsDry,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsWet,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsOut,
                                                      const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_init_checkParams \n");

   if ((handle == NULL) || (bufParamsDry == NULL) || (bufParamsWet == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if ((bufParamsDry->data_type != (uint32_t) AUDIOLIB_FLOAT32) &&
            (bufParamsDry->data_type != (uint32_t) AUDIOLIB_FLOAT64)) {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   else if ((pKerInitArgs->samplingRate <= 0.0f) || (pKerInitArgs->isInterleaved > 1U)) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else if ((bufParamsDry->dim_x == 0U) || (bufParamsDry->dim_y == 0U) ||
            (bufParamsDry->stride_y < (int32_t) (bufParamsDry->dim_x * AUDIOLIB_sizeof(bufParamsDry->data_type)))) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }
   else {
      status = AUDIOLIB_effectBlend_checkBufParams(bufParamsWet, bufParamsDry);
      if (status == AUDIOLIB_SUCCESS) {
         status = AUDIOLIB_effectBlend_checkBufParams(bufParamsOut, bufParamsDry);
      }
      else {
         /* Nothing to do here */
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_effectBlend_init(AUDIOLIB_kernelHandle                handle,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsDry,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsWet,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsOut,
                                          const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (AUDIOLIB_effectBlend_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_init \n");

   if ((handle == NULL) || (bufParamsDry == NULL) || (bufParamsWet == NULL) || (bufParamsOut == NULL) ||
       (pKerInitArgs == NULL)) {
      return AUDIOLIB_ERR_NULL_POINTER;
   }

   pKerPrivArgs->funcStyle     = pKerInitArgs->funcStyle;
   pKerPrivArgs->samplingRate  = pKerInitArgs->samplingRate;
   pKerPrivArgs->isInterleaved = pKerInitArgs->isInterleaved;
   pKerPrivArgs->dataType      = bufParamsDry->data_type;

   pKerPrivArgs->numCols = bufParamsDry->dim_x;
   pKerPrivArgs->numRows = bufParamsDry->dim_y;
   pKerPrivArgs->strideDryElements =
       (uint32_t) bufParamsDry->stride_y / (uint32_t) AUDIOLIB_sizeof(bufParamsDry->data_type);
   pKerPrivArgs->strideWetElements =
       (uint32_t) bufParamsWet->stride_y / (uint32_t) AUDIOLIB_sizeof(bufParamsWet->data_type);
   pKerPrivArgs->strideOutElements =
       (uint32_t) bufParamsOut->stride_y / (uint32_t) AUDIOLIB_sizeof(bufParamsOut->data_type);

   /* All dry until set() is called. */
   pKerPrivArgs->currentGainDry        = 1.0;
   pKerPrivArgs->currentGainWet        = 0.0;
   pKerPrivArgs->targetGainDry         = 1.0;
   pKerPrivArgs->targetGainWet         = 0.0;
   pKerPrivArgs->smoothingCoefficient  = 0.0;
   pKerPrivArgs->setArgs.mix           = 0.0f;
   pKerPrivArgs->setArgs.mixType       = (uint8_t) AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE;
   pKerPrivArgs->setArgs.smoothingTime = 0.0f;

   /* The optimized ramp processes the frame in chunks that fit the gain buffer. */
   const uint32_t chunkCapacity =
       (uint32_t) AUDIOLIB_EFFECTBLEND_GAIN_SCRATCH_BYTES / (2U * (uint32_t) AUDIOLIB_sizeof(pKerPrivArgs->dataType));

   pKerPrivArgs->numChannels  = (pKerPrivArgs->isInterleaved != 0U) ? pKerPrivArgs->numCols : pKerPrivArgs->numRows;
   pKerPrivArgs->numSamples   = (pKerPrivArgs->isInterleaved != 0U) ? pKerPrivArgs->numRows : pKerPrivArgs->numCols;
   pKerPrivArgs->chunkSamples = AUDIOLIB_min(pKerPrivArgs->numSamples, chunkCapacity);
   pKerPrivArgs->numChunks    = AUDIOLIB_ceilingDiv(pKerPrivArgs->numSamples, pKerPrivArgs->chunkSamples);
   if (pKerPrivArgs->funcStyle == AUDIOLIB_FUNCTION_OPTIMIZED) {
      AUDIOLIB_effectBlend_setRampFactors(pKerPrivArgs);
   }

   if (pKerPrivArgs->dataType == (uint32_t) AUDIOLIB_FLOAT32) {
      if (pKerPrivArgs->funcStyle == AUDIOLIB_FUNCTION_OPTIMIZED) {
         pKerPrivArgs->execute = AUDIOLIB_effectBlend_exec_ci<float>;
         status                = AUDIOLIB_effectBlend_init_ci<float>(handle);
      }
      else {
         pKerPrivArgs->execute = AUDIOLIB_effectBlend_exec_cn<float>;
      }
   }
   else if (pKerPrivArgs->dataType == (uint32_t) AUDIOLIB_FLOAT64) {
      if (pKerPrivArgs->funcStyle == AUDIOLIB_FUNCTION_OPTIMIZED) {
         pKerPrivArgs->execute = AUDIOLIB_effectBlend_exec_ci<double>;
         status                = AUDIOLIB_effectBlend_init_ci<double>(handle);
      }
      else {
         pKerPrivArgs->execute = AUDIOLIB_effectBlend_exec_cn<double>;
      }
   }
   else {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_effectBlend_set(AUDIOLIB_kernelHandle handle, const AUDIOLIB_effectBlend_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_set \n");

   /* Written as negated in-range tests so that NaN is rejected as well. */
   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (!((pKerSetArgs->mix >= 0.0f) && (pKerSetArgs->mix <= 1.0f))) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else if (pKerSetArgs->mixType > (uint8_t) AUDIOLIB_EFFECTBLEND_MIX_TYPE_MAX) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else if (!((pKerSetArgs->smoothingTime >= 0.0f) && (pKerSetArgs->smoothingTime <= AUDIOLIB_EFFECTBLEND_MAX_SMOOTHING_TIME_MS))) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (AUDIOLIB_effectBlend_PrivArgs *) handle;
      const double                   mix          = (double) pKerSetArgs->mix;

      pKerPrivArgs->setArgs = *pKerSetArgs;

      if (pKerSetArgs->mixType == (uint8_t) AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY) {
         pKerPrivArgs->targetGainDry = std::sqrt(1.0 - mix);
         pKerPrivArgs->targetGainWet = std::sqrt(mix);
      }
      else {
         pKerPrivArgs->targetGainDry = 1.0 - mix;
         pKerPrivArgs->targetGainWet = mix;
      }

      if (pKerSetArgs->smoothingTime > 0.0f) {
         const double timeConstant          = (double) pKerSetArgs->smoothingTime / 1000.0;
         pKerPrivArgs->smoothingCoefficient = std::exp(-1.0 / ((double) pKerPrivArgs->samplingRate * timeConstant));
      }
      else {
         /* smoothingTime 0 applies the targets at once. */
         pKerPrivArgs->smoothingCoefficient = 0.0;
         pKerPrivArgs->currentGainDry       = pKerPrivArgs->targetGainDry;
         pKerPrivArgs->currentGainWet       = pKerPrivArgs->targetGainWet;
      }
      /* Only the optimized exec reads the ramp factors. */
      if (pKerPrivArgs->funcStyle == AUDIOLIB_FUNCTION_OPTIMIZED) {
         AUDIOLIB_effectBlend_setRampFactors(pKerPrivArgs);
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_effectBlend_get(AUDIOLIB_kernelHandle handle, AUDIOLIB_effectBlend_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      const AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (const AUDIOLIB_effectBlend_PrivArgs *) handle;
      *pKerSetArgs                                      = pKerPrivArgs->setArgs;
   }

   return status;
}

/* Cycle model constants of the optimized exec, measured on Loki (C7504 and C7524 agree), indexed [isDouble] or
   [isDouble][isInterleaved] / [isInterleaved]. Mix loops shorter than their minimum safe trip count run the
   compiler's non-pipelined copy at the given cycles per iteration. */
static const uint32_t AUDIOLIB_effectBlend_perfConstOverhead[2]      = {111U, 94U};
static const uint32_t AUDIOLIB_effectBlend_perfRampOverhead[2]       = {162U, 173U};
static const uint32_t AUDIOLIB_effectBlend_perfChunkOverhead[2]      = {81U, 99U};
static const uint32_t AUDIOLIB_effectBlend_perfMinSafeIters[2][2]    = {{7U, 9U}, {4U, 5U}};
static const uint32_t AUDIOLIB_effectBlend_perfShortIterCycles[2][2] = {{17U, 20U}, {16U, 23U}};

void AUDIOLIB_effectBlend_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles)
{
   const AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (const AUDIOLIB_effectBlend_PrivArgs *) handle;

   /* Model of the optimized exec for the gain state held in the handle (ramp or converged). Float loops store one
      vector per cycle; the double loops are bound by the single double-precision multiplier (two per vector). */
   const uint32_t isDouble = (pKerPrivArgs->dataType == (uint32_t) AUDIOLIB_FLOAT64) ? 1U : 0U;
   const uint32_t isIntl   = (pKerPrivArgs->isInterleaved != 0U) ? 1U : 0U;
   const uint32_t lanes = (uint32_t) (__C7X_VEC_SIZE_BITS__ / 8) / (uint32_t) AUDIOLIB_sizeof(pKerPrivArgs->dataType);
   const uint64_t cyclesPerVec = (isDouble != 0U) ? 2U : 1U;
   const uint64_t vectors =
       (uint64_t) pKerPrivArgs->numRows * (uint64_t) AUDIOLIB_ceilingDiv(pKerPrivArgs->numCols, lanes);
   const uint32_t converged      = (uint32_t) ((std::fabs(pKerPrivArgs->currentGainDry - pKerPrivArgs->targetGainDry) <
                                                AUDIOLIB_EFFECTBLEND_GAIN_EPSILON) &&
                                               (std::fabs(pKerPrivArgs->currentGainWet - pKerPrivArgs->targetGainWet) <
                                                AUDIOLIB_EFFECTBLEND_GAIN_EPSILON));
   uint64_t       overheadCycles = 0U;
   uint64_t       loopCycles     = 0U;

   if (converged != 0U) {
      overheadCycles = AUDIOLIB_effectBlend_perfConstOverhead[isDouble];
      loopCycles     = cyclesPerVec * vectors;
   }
   else {
      /* Per chunk: the ramp loop stores four gain vectors per 2L samples, then the mix loop stores two output vectors
         per iteration (planar: one column vector of a channel pair; interleaved: one row pair of a lane block). */
      const uint32_t numChunks  = pKerPrivArgs->numChunks;
      const uint64_t iterCycles = 2U * cyclesPerVec;
      uint32_t       chunk;

      overheadCycles = (uint64_t) AUDIOLIB_effectBlend_perfRampOverhead[isIntl] +
                       ((uint64_t) (numChunks - 1U) * AUDIOLIB_effectBlend_perfChunkOverhead[isIntl]);

      for (chunk = 0U; chunk < numChunks; chunk++) {
         const uint32_t chunkLen =
             AUDIOLIB_min(pKerPrivArgs->chunkSamples, pKerPrivArgs->numSamples - (chunk * pKerPrivArgs->chunkSamples));
         const uint64_t mixIters = (isIntl != 0U) ? ((uint64_t) AUDIOLIB_ceilingDiv(pKerPrivArgs->numChannels, lanes) *
                                                     (uint64_t) AUDIOLIB_ceilingDiv(chunkLen, 2U))
                                                  : ((uint64_t) AUDIOLIB_ceilingDiv(pKerPrivArgs->numChannels, 2U) *
                                                     (uint64_t) AUDIOLIB_ceilingDiv(chunkLen, lanes));

         loopCycles += 4U * (uint64_t) AUDIOLIB_ceilingDiv(chunkLen, 2U * lanes);
         if (mixIters < (uint64_t) AUDIOLIB_effectBlend_perfMinSafeIters[isDouble][isIntl]) {
            loopCycles += iterCycles + ((mixIters - 1U) * AUDIOLIB_effectBlend_perfShortIterCycles[isDouble][isIntl]);
         }
         else {
            loopCycles += iterCycles * mixIters;
         }
      }
   }

   *archCycles = loopCycles;
   *estCycles  = overheadCycles + loopCycles;
}

AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                      const void *restrict pDry,
                                                      const void *restrict pWet,
                                                      const void *restrict pOut)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_exec_checkParams \n");

   if ((handle == NULL) || (pDry == NULL) || (pWet == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      /* Nothing to do here */
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_effectBlend_exec(AUDIOLIB_kernelHandle handle, void *restrict pDry, void *restrict pWet, void *restrict pOut)
{
   AUDIOLIB_effectBlend_PrivArgs *pKerPrivArgs = (AUDIOLIB_effectBlend_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_effectBlend_exec \n");

   return pKerPrivArgs->execute(handle, pDry, pWet, pOut);
}

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend.cpp                                  */
/* ======================================================================== */
