// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_pulseGenerator_priv.h"
#include <cstring> // memset, memcpy

int32_t AUDIOLIB_pulseGenerator_getHandleSize(AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs)
{
   int32_t privBufSize = sizeof(AUDIOLIB_pulseGenerator_PrivArgs);
   return privBufSize;
}

AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_init_checkParams(AUDIOLIB_kernelHandle                   handle,
                                         const AUDIOLIB_bufParams1D_t           *bufParamsOut,
                                         const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_init_checkParams \n");

   if ((handle == NULL) || (bufParamsOut == NULL) || (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else if (bufParamsOut->data_type != AUDIOLIB_FLOAT32) {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   else if (bufParamsOut->dim_x == 0) {
      status = AUDIOLIB_ERR_INVALID_DIMENSION;
   }
   else if (pKerInitArgs->samplingRate <= 0) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      /* Nothing to do here */
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_exec_checkParams(AUDIOLIB_kernelHandle handle, const void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_exec_checkParams \n");

   if ((handle == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      status = AUDIOLIB_SUCCESS;
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_set(AUDIOLIB_kernelHandle handle, AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   // !(x >= 0.0f) also rejects NaN
   else if (!(pKerSetArgs->period >= 0.0f) || !(pKerSetArgs->onTime >= 0.0f) ||
            ((pKerSetArgs->isOn != 0) && (pKerSetArgs->isOn != 1))) {
      status = AUDIOLIB_ERR_INVALID_VALUE;
   }
   else {
      AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs   = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;
      float                             samplingRate   = (float) pKerPrivArgs->initArgs.samplingRate;
      float                             periodSamplesF = (pKerSetArgs->period * samplingRate) / 1000.0f + 0.5f;
      float                             onTimeSamplesF = (pKerSetArgs->onTime * samplingRate) / 1000.0f + 0.5f;

      // the sample counts must fit in int32_t; this also rejects infinity
      if ((periodSamplesF >= (float) INT32_MAX) || (onTimeSamplesF >= (float) INT32_MAX)) {
         status = AUDIOLIB_ERR_INVALID_VALUE;
      }
      else {
         memcpy(&pKerPrivArgs->setArgs, pKerSetArgs, sizeof(AUDIOLIB_pulseGenerator_SetArgs));

         pKerPrivArgs->periodSamples = (int32_t) periodSamplesF;
         pKerPrivArgs->onTimeSamples = (int32_t) onTimeSamplesF;
         if (pKerPrivArgs->periodSamples < 1) {
            pKerPrivArgs->periodSamples = 1;
         }

         if (pKerPrivArgs->initArgs.funcStyle != AUDIOLIB_FUNCTION_NATC) {
            status = AUDIOLIB_pulseGenerator_set_ci<float>(handle, pKerSetArgs);
         }
      }
   }
   return status;
}

AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_get(AUDIOLIB_kernelHandle handle, AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;
   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_get \n");

   if ((handle == NULL) || (pKerSetArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;
      memcpy(pKerSetArgs, &pKerPrivArgs->setArgs, sizeof(AUDIOLIB_pulseGenerator_SetArgs));
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init(AUDIOLIB_kernelHandle                   handle,
                                             AUDIOLIB_bufParams1D_t                 *bufParamsOut,
                                             const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                   status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_init \n");

   pKerPrivArgs->numSamples    = bufParamsOut->dim_x;
   pKerPrivArgs->count         = 0;
   pKerPrivArgs->periodSamples = 1;
   pKerPrivArgs->onTimeSamples = 0;
   // isOn = 0: outputs 0.0 until the first set() call
   memset(&pKerPrivArgs->setArgs, 0, sizeof(AUDIOLIB_pulseGenerator_SetArgs));
   memcpy(&pKerPrivArgs->initArgs, pKerInitArgs, sizeof(AUDIOLIB_pulseGenerator_InitArgs));

   if (bufParamsOut->data_type != AUDIOLIB_FLOAT32) {
      status = AUDIOLIB_ERR_INVALID_TYPE;
   }
   else if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
      pKerPrivArgs->execute = AUDIOLIB_pulseGenerator_exec_cn<float>;
   }
   else {
      pKerPrivArgs->execute = AUDIOLIB_pulseGenerator_exec_ci<float>;
      status                = AUDIOLIB_pulseGenerator_init_ci<float>(handle, bufParamsOut, pKerInitArgs);
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_exec(AUDIOLIB_kernelHandle handle, void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_pulseGenerator_exec \n");

   AUDIOLIB_pulseGenerator_PrivArgs *pKerPrivArgs = (AUDIOLIB_pulseGenerator_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pOut);

   return status;
}
