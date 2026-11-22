// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_overwriteControl_priv.h"
#include <cstdint>
#include <cstring>

/* The handle holds, per channel, a keep word and an add word (see AUDIOLIB_overwriteControl_set): a
 * channel is copied when keep is non-zero and replaced by the add word when keep is 0. */

template <typename dataType>
static inline dataType AUDIOLIB_overwriteControl_wordToValue(uint32_t word)
{
   dataType value;
   (void) memcpy(&value, &word, sizeof(value));
   return value;
}

template <typename dataType>
static AUDIOLIB_STATUS AUDIOLIB_overwriteControl_exec_cn_impl(AUDIOLIB_kernelHandle handle,
                                                               void *restrict        pIn,
                                                               void *restrict        pOut)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Enter AUDIOLIB_overwriteControl_exec_cn");

   const dataType *restrict pInLocal  = (const dataType *) pIn;
   dataType *restrict pOutLocal       = (dataType *) pOut;
   const uint32_t *keep               = pKerPrivArgs->keepWords;
   const uint32_t *add                = pKerPrivArgs->addWords;

   uint32_t dim_x     = pKerPrivArgs->dim_x;
   uint32_t dim_y     = pKerPrivArgs->dim_y;
   int32_t  strideIn  = pKerPrivArgs->strideIn;
   int32_t  strideOut = pKerPrivArgs->strideOut;

   if (pKerPrivArgs->isInterleave == 0U) {
      /* one row per channel */
      for (uint32_t i = 0; i < dim_y; i++) {
         bool     overwrite = (keep[i] == 0U);
         dataType value     = AUDIOLIB_overwriteControl_wordToValue<dataType>(add[i]);
         for (uint32_t j = 0; j < dim_x; j++) {
            pOutLocal[i * strideOut + j] = overwrite ? value : pInLocal[i * strideIn + j];
         }
      }
   }
   else {
      /* one column per channel */
      for (uint32_t i = 0; i < dim_x; i++) {
         bool     overwrite = (keep[i] == 0U);
         dataType value     = AUDIOLIB_overwriteControl_wordToValue<dataType>(add[i]);
         for (uint32_t j = 0; j < dim_y; j++) {
            pOutLocal[j * strideOut + i] = overwrite ? value : pInLocal[j * strideIn + i];
         }
      }
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   return (pKerPrivArgs->dataType == AUDIOLIB_FLOAT32)
              ? AUDIOLIB_overwriteControl_exec_cn_impl<float>(handle, pIn, pOut)
              : AUDIOLIB_overwriteControl_exec_cn_impl<int32_t>(handle, pIn, pOut);
}
