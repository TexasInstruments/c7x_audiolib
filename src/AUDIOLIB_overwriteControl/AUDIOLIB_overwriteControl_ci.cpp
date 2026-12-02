// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_overwriteControl_priv.h"

#define SE_PARAM_BASE (0x0000)
#define SE_SE0_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SE1_PARAM_OFFSET (SE_SE0_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA0_PARAM_OFFSET (SE_SE1_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PARAM_OFFSET (SE_SA0_PARAM_OFFSET + SE_PARAM_SIZE)

/* Both data types are processed as 32-bit words: out = (in & keep) | add, where keep is all ones for a copied
 * channel and 0 for an overwritten one, and add is 0 for a copied channel and the converted value for an
 * overwritten one (see AUDIOLIB_overwriteControl_set). The result is exact for float32 and int32. */
typedef c7x::make_full_vector<uint32_t>::type uvec;

void AUDIOLIB_overwriteControl_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles)
{
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;

   uint64_t nVecs    = pKerPrivArgs->nVecs;
   uint64_t overhead = 0;

   *archCycles = nVecs * AUDIOLIB_OVERWRITECONTROL_CYCLES_PER_VECTOR;

   switch (pKerPrivArgs->mode) {
   case AUDIOLIB_OVERWRITECONTROL_MODE_PATTERN:
      overhead = AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_FLAT;
      break;
   case AUDIOLIB_OVERWRITECONTROL_MODE_IL_UNROLLED:
      overhead = AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_INTERLEAVE;
      break;
   case AUDIOLIB_OVERWRITECONTROL_MODE_STREAMS:
      overhead = AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_STREAMS;
      break;
   case AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS:
      overhead = AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_ROWS_STREAMS;
      break;
   default: /* ROWS_UNROLLED, ROWS */
      overhead = AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES;
      break;
   }
   *estCycles = overhead + *archCycles;
}

AUDIOLIB_STATUS AUDIOLIB_overwriteControl_init_ci(AUDIOLIB_kernelHandle                     handle,
                                                   const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                                   const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                                   const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;
   uint8_t                             *pBlock       = pKerPrivArgs->bufPblock;
   uint32_t                             eleCount     = c7x::element_count_of<uvec>::value;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_init_ci \n");

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<uvec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<uvec>::value;
   __SA_VECLEN  SA_VECLEN  = c7x::sa_veclen<uvec>::value;

   __SE_TEMPLATE_v1 se0Params = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se1Params = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa0Params = __gen_SA_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa1Params = __gen_SA_TEMPLATE_v1();

   se0Params.ELETYPE = SE_ELETYPE;
   se0Params.VECLEN  = SE_VECLEN;
   sa0Params.VECLEN  = SA_VECLEN;

   /* se0 streams the input and se1 the keep vector, sa1 generates the addresses of the add vector (one load per
    * iteration): every iteration takes one vector from each engine plus one load, which fits ii = 1. */
   se1Params.ELETYPE = SE_ELETYPE;
   se1Params.VECLEN  = SE_VECLEN;
   sa1Params.VECLEN  = (pKerPrivArgs->isInterleave == 0U) ? __SA_VECLEN_1ELEM : SA_VECLEN;

   /* Exec variant. The keep and add words of a channel are constant over a row (non-interleaved) or a column
    * (interleaved). The unrolled modes keep them in registers and unroll the vectors of one row / one frame, so the
    * loop over the rows is a single software pipelined loop: no se1/sa1 traffic and no loop restart per row.
    * Only layouts that do not fit the unrolled forms stream keep and add. */
   uint32_t vecsPerRow = AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, eleCount);

   pKerPrivArgs->nUnroll = 0U;
   if (pKerPrivArgs->isInterleave == 0U) {
      if (vecsPerRow <= AUDIOLIB_OVERWRITECONTROL_MAX_ROW_UNROLL) {
         pKerPrivArgs->mode    = AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_UNROLLED;
         pKerPrivArgs->nUnroll = (uint8_t) vecsPerRow;
      }
      else if (vecsPerRow >= AUDIOLIB_OVERWRITECONTROL_MIN_ROW_LOOP) {
         pKerPrivArgs->mode = AUDIOLIB_OVERWRITECONTROL_MODE_ROWS;
      }
      else {
         pKerPrivArgs->mode = AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS;
      }
   }
   else if (pKerPrivArgs->customImplementation != 0U) {
      pKerPrivArgs->mode = AUDIOLIB_OVERWRITECONTROL_MODE_PATTERN;
   }
   else if (vecsPerRow <= AUDIOLIB_OVERWRITECONTROL_MAX_IL_UNROLL) {
      pKerPrivArgs->mode    = AUDIOLIB_OVERWRITECONTROL_MODE_IL_UNROLLED;
      pKerPrivArgs->nUnroll = (uint8_t) vecsPerRow;
   }
   else {
      pKerPrivArgs->mode = AUDIOLIB_OVERWRITECONTROL_MODE_STREAMS;
   }

   if ((pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_UNROLLED) ||
       (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_ROWS) ||
       (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS) ||
       (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_IL_UNROLLED)) {
      /* The buffer is walked row by row: ICNT0 is the width of a row (a partial last vector is predicated off). */
      se0Params.ICNT0  = pKerPrivArgs->dim_x;
      se0Params.DIM1   = pKerPrivArgs->strideIn;
      se0Params.ICNT1  = pKerPrivArgs->dim_y;
      se0Params.DIMFMT = __SE_DIMFMT_2D;

      sa0Params.ICNT0  = pKerPrivArgs->dim_x;
      sa0Params.DIM1   = pKerPrivArgs->strideOut;
      sa0Params.ICNT1  = pKerPrivArgs->dim_y;
      sa0Params.DIMFMT = __SA_DIMFMT_2D;

      pKerPrivArgs->nVecs = pKerPrivArgs->dim_y * vecsPerRow;

      if (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_UNROLLED) {
         /* keep[row] and add[row] both come from se1, one word duplicated over the vector each: per row the stream
          * delivers the keep vector and then the add vector. The words are not loaded by instructions, so there is
          * no memory dependence between the stores of a row and the loads of the next one. */
         se1Params.ELEDUP = c7x::se_eledup<uint32_t, uvec>::value;
         se1Params.ICNT0  = 1;
         se1Params.ICNT1  = 2;
         se1Params.DIM1   = (int32_t) (pKerPrivArgs->addWords - pKerPrivArgs->keepWords);
         se1Params.ICNT2  = pKerPrivArgs->dim_y;
         se1Params.DIM2   = 1;
         se1Params.DIMFMT = __SE_DIMFMT_3D;
      }
      else if (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS) {
         /* One word per row, duplicated over the vector: keep[row] by se1 (ELEDUP) and add[row] by sa1 (one word,
          * duplicated by the load), repeated for every vector of the row, then the next row. */
         se1Params.ELEDUP = c7x::se_eledup<uint32_t, uvec>::value;
         se1Params.ICNT0  = 1;
         se1Params.ICNT1  = vecsPerRow;
         se1Params.DIM1   = 0;
         se1Params.ICNT2  = pKerPrivArgs->dim_y;
         se1Params.DIM2   = 1;
         se1Params.DIMFMT = __SE_DIMFMT_3D;

         sa1Params.ICNT0  = 1;
         sa1Params.ICNT1  = se1Params.ICNT1;
         sa1Params.DIM1   = 0;
         sa1Params.ICNT2  = se1Params.ICNT2;
         sa1Params.DIM2   = 1;
         sa1Params.DIMFMT = __SA_DIMFMT_3D;
      }
   }
   else if (pKerPrivArgs->mode == AUDIOLIB_OVERWRITECONTROL_MODE_PATTERN) {
      /* Packed interleaved buffer with few channels: one contiguous stream of dim_x * dim_y words. The channel
       * pattern repeats every vector, so keep and add are two vectors (built by set()) held in registers. */
      uint32_t blockSize = pKerPrivArgs->dim_x * pKerPrivArgs->dim_y;

      se0Params.ICNT0  = blockSize;
      se0Params.DIMFMT = __SE_DIMFMT_1D;

      sa0Params.ICNT0  = blockSize;
      sa0Params.DIMFMT = __SA_DIMFMT_1D;

      pKerPrivArgs->nVecs = AUDIOLIB_ceilingDiv(blockSize, eleCount);
   }
   else {
      /* One column per channel: a chunk of up to eleCount channels is walked down all rows, then the next
       * chunk, so the keep and add vector of a chunk stay the same while the rows go by. */
      se0Params.ICNT0         = (pKerPrivArgs->dim_x < eleCount) ? pKerPrivArgs->dim_x : eleCount;
      se0Params.DIM1          = pKerPrivArgs->strideIn;
      se0Params.ICNT1         = pKerPrivArgs->dim_y;
      se0Params.ICNT2         = AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, eleCount);
      se0Params.DIM2          = eleCount;
      se0Params.DIMFMT        = __SE_DIMFMT_3D;
      se0Params.DECDIM1_WIDTH = pKerPrivArgs->dim_x;
      se0Params.DECDIM1       = __SE_DECDIM_DIM2;

      sa0Params.ICNT0         = (pKerPrivArgs->dim_x < eleCount) ? pKerPrivArgs->dim_x : eleCount;
      sa0Params.DIM1          = pKerPrivArgs->strideOut;
      sa0Params.ICNT1         = pKerPrivArgs->dim_y;
      sa0Params.ICNT2         = AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, eleCount);
      sa0Params.DIM2          = eleCount;
      sa0Params.DIMFMT        = __SA_DIMFMT_3D;
      sa0Params.DECDIM1_WIDTH = pKerPrivArgs->dim_x;
      sa0Params.DECDIM1       = __SA_DECDIM_DIM2;

      pKerPrivArgs->nVecs = pKerPrivArgs->dim_y * AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, eleCount);

      /* The keep and add vector of a chunk repeat for every row, then the next chunk follows. The words past
       * the last channel are padding inside the handle, their lanes are masked off by the store predicate. */
      se1Params.ICNT0  = eleCount;
      se1Params.ICNT1  = pKerPrivArgs->dim_y;
      se1Params.DIM1   = 0;
      se1Params.ICNT2  = AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, eleCount);
      se1Params.DIM2   = eleCount;
      se1Params.DIMFMT = __SE_DIMFMT_3D;

      sa1Params.ICNT0  = eleCount;
      sa1Params.ICNT1  = se1Params.ICNT1;
      sa1Params.DIM1   = 0;
      sa1Params.ICNT2  = se1Params.ICNT2;
      sa1Params.DIM2   = eleCount;
      sa1Params.DIMFMT = __SA_DIMFMT_3D;
   }

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET) = se0Params;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET) = se1Params;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET) = sa0Params;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = sa1Params;

   return status;
}

/* One vector of the stream: out = (in & keep) | add, stored under the predicate of the output stream */
static inline void AUDIOLIB_overwriteControl_vec(uvec keepVec, uvec addVec, uint32_t *pOut)
{
   uvec    inVec  = c7x::strm_eng<0, uvec>::get_adv();
   uvec    outVec = (inVec & keepVec) | addVec;
   __vpred vpred  = c7x::strm_agen<0, uvec>::get_vpred();
   uvec   *addr   = c7x::strm_agen<0, uvec>::get_adv(pOut);
   __vstore_pred(vpred, addr, outVec);
}

/* Non-interleaved: the N vectors of one row share the keep and add word of the row, which come from se1 / sa1 once
 * per row (not once per vector). N is a template constant and the vectors are written out one after the other, so the loop over the
 * rows is one software pipelined loop with N vectors per iteration. */
template <uint32_t N>
static inline void AUDIOLIB_overwriteControl_rowsUnrolled(uint32_t rows, uint32_t *restrict pOut)
{
   for (uint32_t row = 0; row < rows; row++) {
      uvec keepVec = c7x::strm_eng<1, uvec>::get_adv();
      uvec addVec  = c7x::strm_eng<1, uvec>::get_adv();

      AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 1) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 2) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 3) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 4) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 5) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 6) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
      if (N > 7) AUDIOLIB_overwriteControl_vec(keepVec, addVec, pOut);
   }
}

/* Interleaved: a frame is N vectors of channels, vector j always carries the same channels, so the N keep and N add
 * vectors are loaded once and the loop over the frames is software pipelined with N vectors per iteration. */
template <uint32_t N>
static inline void AUDIOLIB_overwriteControl_ilUnrolled(uint32_t                rows,
                                                        const uint32_t *restrict keep,
                                                        const uint32_t *restrict add,
                                                        uint32_t *restrict       pOut)
{
   const uint32_t ele = c7x::element_count_of<uvec>::value;

   uvec k0 = *(const uvec *) (keep);
   uvec a0 = *(const uvec *) (add);
   uvec k1 = (N > 1) ? *(const uvec *) (keep + 1 * ele) : k0;
   uvec a1 = (N > 1) ? *(const uvec *) (add + 1 * ele) : a0;
   uvec k2 = (N > 2) ? *(const uvec *) (keep + 2 * ele) : k0;
   uvec a2 = (N > 2) ? *(const uvec *) (add + 2 * ele) : a0;
   uvec k3 = (N > 3) ? *(const uvec *) (keep + 3 * ele) : k0;
   uvec a3 = (N > 3) ? *(const uvec *) (add + 3 * ele) : a0;

   for (uint32_t row = 0; row < rows; row++) {
      AUDIOLIB_overwriteControl_vec(k0, a0, pOut);
      if (N > 1) AUDIOLIB_overwriteControl_vec(k1, a1, pOut);
      if (N > 2) AUDIOLIB_overwriteControl_vec(k2, a2, pOut);
      if (N > 3) AUDIOLIB_overwriteControl_vec(k3, a3, pOut);
   }
}

AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_overwriteControl_PrivArgs *pKerPrivArgs = (AUDIOLIB_overwriteControl_PrivArgs *) handle;
   uint8_t                             *pBlock       = pKerPrivArgs->bufPblock;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_overwriteControl_exec_ci nVecs %d\n", pKerPrivArgs->nVecs);

   uint32_t *restrict pInLocal  = (uint32_t *) pIn;
   uint32_t *restrict pOutLocal = (uint32_t *) pOut;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET);

   /* the loop bound is copied to a local: the stores through pOut could alias the handle for the compiler, which
    * would reload it from the handle every iteration */
   uint32_t nVecs = pKerPrivArgs->nVecs;

   __SE0_OPEN(pInLocal, se0Params);
   __SA0_OPEN(sa0Params);

   /* restrict: the words are read only and never overlap the output buffer, without it the scalar loads of the next
    * row are ordered behind the stores of this one and the loop is not pipelined across rows */
   const uint32_t *restrict keep  = pKerPrivArgs->keepWords;
   const uint32_t *restrict add   = pKerPrivArgs->addWords;
   uint32_t                 dim_y = pKerPrivArgs->dim_y;

   switch (pKerPrivArgs->mode) {
   case AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_UNROLLED: {
      __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);

      __SE1_OPEN((const uint32_t *) keep, se1Params);

      switch (pKerPrivArgs->nUnroll) {
      case 1: AUDIOLIB_overwriteControl_rowsUnrolled<1>(dim_y, pOutLocal); break;
      case 2: AUDIOLIB_overwriteControl_rowsUnrolled<2>(dim_y, pOutLocal); break;
      case 3: AUDIOLIB_overwriteControl_rowsUnrolled<3>(dim_y, pOutLocal); break;
      case 4: AUDIOLIB_overwriteControl_rowsUnrolled<4>(dim_y, pOutLocal); break;
      case 5: AUDIOLIB_overwriteControl_rowsUnrolled<5>(dim_y, pOutLocal); break;
      case 6: AUDIOLIB_overwriteControl_rowsUnrolled<6>(dim_y, pOutLocal); break;
      case 7: AUDIOLIB_overwriteControl_rowsUnrolled<7>(dim_y, pOutLocal); break;
      default: AUDIOLIB_overwriteControl_rowsUnrolled<8>(dim_y, pOutLocal); break;
      }

      __SE1_CLOSE();
      break;
   }

   case AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS: {
      __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
      __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

      __SE1_OPEN((const uint32_t *) keep, se1Params);
      __SA1_OPEN(sa1Params);

      for (uint32_t v = 0; v < nVecs; v++) {
         uvec    keepVec = c7x::strm_eng<1, uvec>::get_adv();
         uvec    addVec  = __vload_dup(c7x::strm_agen<1, uint32_t>::get_adv(add));
         uvec    inVec   = c7x::strm_eng<0, uvec>::get_adv();
         uvec    outVec  = (inVec & keepVec) | addVec;
         __vpred vpred   = c7x::strm_agen<0, uvec>::get_vpred();
         uvec   *addr    = c7x::strm_agen<0, uvec>::get_adv(pOutLocal);
         __vstore_pred(vpred, addr, outVec);
      }

      __SE1_CLOSE();
      __SA1_CLOSE();
      break;
   }

   case AUDIOLIB_OVERWRITECONTROL_MODE_ROWS: {
      /* long rows: the restart of the loop per row is small against the vectors of a row */
      uint32_t vecsPerRow = AUDIOLIB_ceilingDiv(pKerPrivArgs->dim_x, (uint32_t) c7x::element_count_of<uvec>::value);

      for (uint32_t row = 0; row < dim_y; row++) {
         uvec keepVec = (uvec) keep[row];
         uvec addVec  = (uvec) add[row];

         for (uint32_t v = 0; v < vecsPerRow; v++) {
            uvec    inVec  = c7x::strm_eng<0, uvec>::get_adv();
            uvec    outVec = (inVec & keepVec) | addVec;
            __vpred vpred  = c7x::strm_agen<0, uvec>::get_vpred();
            uvec   *addr   = c7x::strm_agen<0, uvec>::get_adv(pOutLocal);
            __vstore_pred(vpred, addr, outVec);
         }
      }
      break;
   }

   case AUDIOLIB_OVERWRITECONTROL_MODE_IL_UNROLLED:
      switch (pKerPrivArgs->nUnroll) {
      case 1: AUDIOLIB_overwriteControl_ilUnrolled<1>(dim_y, keep, add, pOutLocal); break;
      case 2: AUDIOLIB_overwriteControl_ilUnrolled<2>(dim_y, keep, add, pOutLocal); break;
      case 3: AUDIOLIB_overwriteControl_ilUnrolled<3>(dim_y, keep, add, pOutLocal); break;
      default: AUDIOLIB_overwriteControl_ilUnrolled<4>(dim_y, keep, add, pOutLocal); break;
      }
      break;

   case AUDIOLIB_OVERWRITECONTROL_MODE_PATTERN: {
      uvec keepVec = *(const uvec *) pKerPrivArgs->keepPat;
      uvec addVec  = *(const uvec *) pKerPrivArgs->addPat;

      for (uint32_t v = 0; v < nVecs; v++) {
         uvec    inVec  = c7x::strm_eng<0, uvec>::get_adv();
         uvec    outVec = (inVec & keepVec) | addVec;
         __vpred vpred  = c7x::strm_agen<0, uvec>::get_vpred();
         uvec   *addr   = c7x::strm_agen<0, uvec>::get_adv(pOutLocal);
         __vstore_pred(vpred, addr, outVec);
      }
      break;
   }

   default: {
      __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET);
      __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET);

      __SE1_OPEN((const uint32_t *) keep, se1Params);
      __SA1_OPEN(sa1Params);

      /* interleaved with many channels: chunks of channels are walked down all rows, the keep and add vector of a
       * chunk are fetched in step with the input */
      for (uint32_t v = 0; v < nVecs; v++) {
         uvec    keepVec = c7x::strm_eng<1, uvec>::get_adv();
         uvec    addVec  = *c7x::strm_agen<1, uvec>::get_adv(add);
         uvec    inVec   = c7x::strm_eng<0, uvec>::get_adv();
         uvec    outVec  = (inVec & keepVec) | addVec;
         __vpred vpred   = c7x::strm_agen<0, uvec>::get_vpred();
         uvec   *addr    = c7x::strm_agen<0, uvec>::get_adv(pOutLocal);
         __vstore_pred(vpred, addr, outVec);
      }

      __SE1_CLOSE();
      __SA1_CLOSE();
      break;
   }
   }

   __SE0_CLOSE();
   __SA0_CLOSE();

   return status;
}
