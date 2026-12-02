// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_overwriteControl_priv.h"
#include <cmath>
#include <cstring>

#define AUDIOLIB_OVERWRITECONTROL_KEEP_ALL (0xFFFFFFFFU)

/* Rounds a value up to the next multiple of the region alignment */
static uint32_t AUDIOLIB_overwriteControl_alignUp(uint32_t x)
{
   return AUDIOLIB_ceilingDiv(x, AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN) * AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN;
}

void AUDIOLIB_overwriteControl_getRegionOffsets(uint32_t numChannels, AUDIOLIB_overwriteControl_regions_t *pRegions)
{
   uint32_t wordBytes = AUDIOLIB_overwriteControl_alignUp(
       AUDIOLIB_ceilingDiv(numChannels, AUDIOLIB_OVERWRITECONTROL_WORD_PAD) * AUDIOLIB_OVERWRITECONTROL_WORD_PAD *
       (uint32_t) sizeof(uint32_t));

   pRegions->keep    = AUDIOLIB_overwriteControl_alignUp((uint32_t) sizeof(AUDIOLIB_overwriteControl_PrivArgs));
   /* The word arrays are aligned up inside the handle (see alignPtr), which moves each by less than one
    * alignment unit, so one more unit is left after each of them. */
   pRegions->add     = pRegions->keep + wordBytes + AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN;

   /* the two pattern vectors: one vector each, the widest C7x vector holds WORD_PAD words */
   uint32_t patBytes = AUDIOLIB_overwriteControl_alignUp(AUDIOLIB_OVERWRITECONTROL_WORD_PAD * (uint32_t) sizeof(uint32_t));
   pRegions->keepPat = pRegions->add + wordBytes + AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN;
   pRegions->addPat  = pRegions->keepPat + patBytes + AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN;
   pRegions->totalSize = pRegions->addPat + patBytes + AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN;
}

/* Rounds an address up to the region alignment. malloc only guarantees 16 bytes, but exec_ci loads the keep and
 * add words as whole vectors, so the arrays are aligned inside the handle; getRegionOffsets reserves the slack. */
static uint8_t *AUDIOLIB_overwriteControl_alignPtr(uint8_t *p)
{
   uintptr_t a = (uintptr_t) p;
   a           = (a + (AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN - 1U)) & ~((uintptr_t) AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN - 1U);
   return (uint8_t *) a;
}

/* The 32-bit word arrays of the handle */
static uint32_t *AUDIOLIB_overwriteControl_keepWords(AUDIOLIB_kernelHandle handle, uint32_t numChannels)
{
   AUDIOLIB_overwriteControl_regions_t regions;
   AUDIOLIB_overwriteControl_getRegionOffsets(numChannels, &regions);
   return (uint32_t *) AUDIOLIB_overwriteControl_alignPtr((uint8_t *) handle + regions.keep);
}

static uint32_t *AUDIOLIB_overwriteControl_addWords(AUDIOLIB_kernelHandle handle, uint32_t numChannels)
{
   AUDIOLIB_overwriteControl_regions_t regions;
   AUDIOLIB_overwriteControl_getRegionOffsets(numChannels, &regions);
   return (uint32_t *) AUDIOLIB_overwriteControl_alignPtr((uint8_t *) handle + regions.add);
}

static uint32_t *AUDIOLIB_overwriteControl_patWords(AUDIOLIB_kernelHandle handle, uint32_t numChannels, uint8_t isAdd)
{
   AUDIOLIB_overwriteControl_regions_t regions;
   AUDIOLIB_overwriteControl_getRegionOffsets(numChannels, &regions);
   uint32_t offset = (isAdd != 0U) ? regions.addPat : regions.keepPat;
   return (uint32_t *) AUDIOLIB_overwriteControl_alignPtr((uint8_t *) handle + offset);
}

/* Builds the pattern vectors of the flat stream: lane l of a vector holds channel l % dim_x */
static void AUDIOLIB_overwriteControl_fillPatterns(AUDIOLIB_overwriteControl_PrivArgs *p)
{
   for (uint32_t l = 0; l < p->nElePerVec; l++) {
      p->keepPat[l] = p->keepWords[l % p->dim_x];
      p->addPat[l]  = p->addWords[l % p->dim_x];
   }
}

/* Plain integer conversion of a float32 value: round half to even, saturate to int32, NaN and +-Inf give 0. */
static int32_t AUDIOLIB_overwriteControl_floatToInt32(float value)
{
   double  x = (double) value;
   int32_t result;

   if (!(x == x) || (x > 1e308) || (x < -1e308)) {
      result = 0;
   }
   else if (x >= (double) INT32_MAX) {
      result = INT32_MAX;
   }
   else if (x <= (double) INT32_MIN) {
      result = INT32_MIN;
   }
   else {
      /* nearbyint rounds half to even in the default rounding mode */
      result = (int32_t) std::nearbyint(x);
   }
   return result;
}

int32_t AUDIOLIB_overwriteControl_getHandleSize(AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs)
{
   AUDIOLIB_overwriteControl_regions_t regions;
   AUDIOLIB_overwriteControl_getRegionOffsets(pKerInitArgs->numChannels, &regions);
   return (int32_t) regions.totalSize;
}

AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_init_checkParams(AUDIOLIB_kernelHandle                     handle,
                                            const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                            const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                            const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_init_checkParams \n");

   if ((handle == NULL) || (bufParamsIn == NULL) || (bufParamsOut == NULL) || (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      if ((bufParamsIn->data_type != AUDIOLIB_FLOAT32) && (bufParamsIn->data_type != AUDIOLIB_INT32)) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else if (bufParamsIn->data_type != bufParamsOut->data_type) {
         status = AUDIOLIB_ERR_INVALID_TYPE;
      }
      else {
         /* Nothing to do here */
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* The output grid matches the input grid, the copy never changes the shape. */
      if ((bufParamsIn->dim_x != bufParamsOut->dim_x) || (bufParamsIn->dim_y != bufParamsOut->dim_y)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      /* getHandleSize sizes the per-channel arrays from pKerInitArgs->numChannels, but set() and exec index
       * them by the buffer's channel axis (dim_x when interleaved, else dim_y). They must agree, otherwise
       * those arrays overrun the handle. */
      uint32_t numChannels = (pKerInitArgs->isInterleave == 1U) ? bufParamsIn->dim_x : bufParamsIn->dim_y;
      if ((numChannels == 0U) || (numChannels != pKerInitArgs->numChannels)) {
         status = AUDIOLIB_ERR_INVALID_DIMENSION;
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_overwriteControl_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                            const void *restrict pIn,
                                                            const void *restrict pOut)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_exec_checkParams \n");

   if ((handle == NULL) || (pIn == NULL) || (pOut == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_overwriteControl_init(AUDIOLIB_kernelHandle                     handle,
                                                AUDIOLIB_bufParams2D_t                   *bufParamsIn,
                                                AUDIOLIB_bufParams2D_t                   *bufParamsOut,
                                                const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_init \n");

   if ((pKerPrivArgs == NULL) || (bufParamsIn == NULL) || (bufParamsOut == NULL) || (pKerInitArgs == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      uint32_t eleSize = AUDIOLIB_sizeof(bufParamsIn->data_type);

      pKerPrivArgs->dim_x        = bufParamsIn->dim_x;
      pKerPrivArgs->dim_y        = bufParamsIn->dim_y;
      pKerPrivArgs->strideIn     = bufParamsIn->stride_y / eleSize;
      pKerPrivArgs->strideOut    = bufParamsOut->stride_y / eleSize;
      pKerPrivArgs->isInterleave = (pKerInitArgs->isInterleave == 1U) ? 1U : 0U;
      pKerPrivArgs->numChannels  = pKerInitArgs->numChannels;
      pKerPrivArgs->dataType     = (uint8_t) bufParamsIn->data_type;
      pKerPrivArgs->funcStyle = (uint8_t) pKerInitArgs->funcStyle;

      /* No channel is overwritten until the first set(): keep every input word, add nothing. */
      uint32_t *pKeep = AUDIOLIB_overwriteControl_keepWords(handle, pKerPrivArgs->numChannels);
      uint32_t *pAdd  = AUDIOLIB_overwriteControl_addWords(handle, pKerPrivArgs->numChannels);
      pKerPrivArgs->keepWords = pKeep;
      pKerPrivArgs->addWords  = pAdd;
      pKerPrivArgs->keepPat   = AUDIOLIB_overwriteControl_patWords(handle, pKerPrivArgs->numChannels, 0U);
      pKerPrivArgs->addPat    = AUDIOLIB_overwriteControl_patWords(handle, pKerPrivArgs->numChannels, 1U);
      pKerPrivArgs->nElePerVec = c7x::element_count_of<c7x::make_full_vector<uint32_t>::type>::value;

      /* Interleaved and packed, and a vector holds a whole number of frames: the buffer is one contiguous stream
       * whose channel pattern repeats every vector. */
      pKerPrivArgs->customImplementation =
          ((pKerPrivArgs->isInterleave == 1U) && (pKerPrivArgs->dim_x <= pKerPrivArgs->nElePerVec) &&
           ((pKerPrivArgs->nElePerVec % pKerPrivArgs->dim_x) == 0U) && (pKerPrivArgs->strideIn == pKerPrivArgs->dim_x) &&
           (pKerPrivArgs->strideOut == pKerPrivArgs->dim_x))
              ? 1U
              : 0U;
      uint32_t  nWords = AUDIOLIB_ceilingDiv(pKerPrivArgs->numChannels, AUDIOLIB_OVERWRITECONTROL_WORD_PAD) *
                        AUDIOLIB_OVERWRITECONTROL_WORD_PAD;
      for (uint32_t c = 0; c < nWords; c++) {
         pKeep[c] = AUDIOLIB_OVERWRITECONTROL_KEEP_ALL;
         pAdd[c]  = 0U;
      }
      if (pKerPrivArgs->customImplementation != 0U) {
         AUDIOLIB_overwriteControl_fillPatterns(pKerPrivArgs);
      }
   }

   if (status == AUDIOLIB_SUCCESS) {
      if (pKerInitArgs->funcStyle == AUDIOLIB_FUNCTION_NATC) {
         pKerPrivArgs->execute = AUDIOLIB_overwriteControl_exec_cn;
      }
      else {
         pKerPrivArgs->execute = AUDIOLIB_overwriteControl_exec_ci;
         status = AUDIOLIB_overwriteControl_init_ci(handle, bufParamsIn, bufParamsOut, pKerInitArgs);
      }
   }

   return status;
}

AUDIOLIB_STATUS AUDIOLIB_overwriteControl_set(AUDIOLIB_kernelHandle                      handle,
                                               const AUDIOLIB_overwriteControl_SetArgs *pKerSetArgs)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_set \n");

   if ((handle == NULL) || (pKerSetArgs == NULL) || (pKerSetArgs->overwrite == NULL) ||
       (pKerSetArgs->value == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }

   if (status == AUDIOLIB_SUCCESS) {
      uint32_t  numChannels = pKerPrivArgs->numChannels;
      uint32_t *pKeep       = pKerPrivArgs->keepWords;
      uint32_t *pAdd        = pKerPrivArgs->addWords;

      if (pKerPrivArgs->dataType == AUDIOLIB_FLOAT32) {
         for (uint32_t c = 0; c < numChannels; c++) {
            uint32_t bits;
            (void) memcpy(&bits, &pKerSetArgs->value[c], sizeof(bits));
            pAdd[c] = bits;
         }
      }
      else {
         for (uint32_t c = 0; c < numChannels; c++) {
            pAdd[c] = (uint32_t) AUDIOLIB_overwriteControl_floatToInt32(pKerSetArgs->value[c]);
         }
      }

      if (status == AUDIOLIB_SUCCESS) {
         /* From here a channel is either copied (keep all bits, add nothing) or replaced (keep nothing, add the
          * value), so exec is out = (in & keep) | add for every data type. */
         for (uint32_t c = 0; c < numChannels; c++) {
            if (pKerSetArgs->overwrite[c] != 0) {
               pKeep[c] = 0U;
            }
            else {
               pKeep[c] = AUDIOLIB_OVERWRITECONTROL_KEEP_ALL;
               pAdd[c]  = 0U;
            }
         }
         if (pKerPrivArgs->customImplementation != 0U) {
            AUDIOLIB_overwriteControl_fillPatterns(pKerPrivArgs);
         }
      }
   }

   return status;
}

AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS status;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_exec \n");

   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   status = pKerPrivArgs->execute(handle, pIn, pOut);

   return status;
}
