// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "../common/AUDIOLIB_inlines.h"
#include "AUDIOLIB_frameStatistics_priv.h"
#include <limits>
#include <type_traits>

// /*******************************************************************************
//  *
//  * INITIALIZATION FUNCTIONS
//  *
//  ******************************************************************************/

void AUDIOLIB_frameStatistics_perfEst(AUDIOLIB_kernelHandle handle,
                                      uint64_t             *archCycles,
                                      uint64_t             *estCycles,
                                      uint32_t              data_type)
{
   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs   = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint32_t                           statisticsType = pKerPrivArgs->setArgs.statisticsType;
   uint64_t                           numTiles       = (uint64_t) pKerPrivArgs->numTiles;
   uint64_t                           numFullPasses  = 0;
   uint64_t                           rowsPerStream  = 4; // up to 8 channels, and per pass beyond

   if (pKerPrivArgs->passVariant == AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS) {
      rowsPerStream = 1;
   }
   else if (pKerPrivArgs->passVariant == AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS) {
      rowsPerStream = 2;
   }
   else if (pKerPrivArgs->passVariant == AUDIOLIB_FRAMESTATISTICS_OVER_8_CHANNELS) {
      numFullPasses = (uint64_t) pKerPrivArgs->numFullPasses;
      rowsPerStream = 4U * (numFullPasses + 1U);
   }
   else {
      /* up to 8 channels: 4 rows per streaming engine */
   }

   /* max, min, maxAbs, minAbs without the index, sum and mean run at the streaming-engine floor */
   uint64_t cyclesPerTileRow = AUDIOLIB_FRAMESTATISTICS_SLOW_CYCLES_PER_TILE_ROW;
   if (((statisticsType <= AUDIOLIB_FRAMESTATISTICS_MIN_ABS) && (pKerPrivArgs->initArgs.outputIndex == 0U)) ||
       (statisticsType == AUDIOLIB_FRAMESTATISTICS_SUM) || (statisticsType == AUDIOLIB_FRAMESTATISTICS_MEAN)) {
      cyclesPerTileRow = AUDIOLIB_FRAMESTATISTICS_CYCLES_PER_TILE_ROW;
   }
   uint64_t loopCycles = numTiles * rowsPerStream * cyclesPerTileRow;
   uint64_t overheadCycles =
       AUDIOLIB_FRAMESTATISTICS_CALL_OVERHEAD_CYCLES + (numFullPasses * AUDIOLIB_FRAMESTATISTICS_PASS_OVERHEAD_CYCLES);

   if ((statisticsType == AUDIOLIB_FRAMESTATISTICS_RMS) || (statisticsType == AUDIOLIB_FRAMESTATISTICS_STDDEV)) {
      loopCycles += numTiles * ((data_type == AUDIOLIB_FLOAT32) ? AUDIOLIB_FRAMESTATISTICS_SP_SQRT_CYCLES_PER_TILE
                                                                : AUDIOLIB_FRAMESTATISTICS_DP_SQRT_CYCLES_PER_TILE);
      overheadCycles += AUDIOLIB_FRAMESTATISTICS_SQRT_CALL_OVERHEAD_CYCLES;
   }

   *archCycles = loopCycles;
   *estCycles  = loopCycles + overheadCycles;
}

template <typename dataType> AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init_ci(AUDIOLIB_kernelHandle handle)
{
   typedef typename c7x::make_full_vector<dataType>::type                              vec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type indexOutVec;

   AUDIOLIB_STATUS                    status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            eleCount     = c7x::element_count_of<vec>::value;
   int32_t                            numChannels  = pKerPrivArgs->numChannels;
   int32_t                            blockSize    = pKerPrivArgs->blockSize;
   int32_t                            strideIn     = pKerPrivArgs->strideInElements;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_frameStatistics_init_ci \n");

   pKerPrivArgs->numTiles = AUDIOLIB_ceilingDiv(blockSize, eleCount);

   /* Up to 8 channels: one pass; streaming engine 0 reads rows 0 .. r-1 and engine 1 rows C-r .. C-1, so for C < 2r the
    * two groups overlap by 2r - C rows. More channels: passes of 8 rows, then a last pass of rows C-8 .. C-1 that
    * overlaps the previous pass by 8 * numPasses - C rows. */
   int32_t rowsPerStream;
   int32_t numPasses = 1;
   if (numChannels <= 2) {
      rowsPerStream             = 1;
      pKerPrivArgs->passVariant = AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS;
   }
   else if (numChannels <= 4) {
      rowsPerStream             = 2;
      pKerPrivArgs->passVariant = AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS;
   }
   else if (numChannels <= AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS) {
      rowsPerStream             = 4;
      pKerPrivArgs->passVariant = AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS;
   }
   else {
      rowsPerStream             = 4;
      pKerPrivArgs->passVariant = AUDIOLIB_FRAMESTATISTICS_OVER_8_CHANNELS;
      numPasses                 = AUDIOLIB_ceilingDiv(numChannels, AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS);
   }

   if (pKerPrivArgs->passVariant == AUDIOLIB_FRAMESTATISTICS_OVER_8_CHANNELS) {
      pKerPrivArgs->numFullPasses   = numPasses - 1;
      pKerPrivArgs->numRepeatedRows = (AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS * numPasses) - numChannels;
      pKerPrivArgs->se1Offset       = 4 * strideIn;
      pKerPrivArgs->lastPassOffset  = (numChannels - AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS) * strideIn;
   }
   else {
      pKerPrivArgs->numFullPasses   = 1;
      pKerPrivArgs->numRepeatedRows = (2 * rowsPerStream) - numChannels;
      pKerPrivArgs->se1Offset       = (numChannels - rowsPerStream) * strideIn;
      pKerPrivArgs->lastPassOffset  = 0;
   }

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<vec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<vec>::value;

   /* Rows of a tile: dim0 = one tile of samples, dim1 = rows, dim2 = tiles, dim3 = passes of 8 rows. DECDIM cuts the
    * last tile of every row at blockSize. Streaming engine 1 uses the same template from its own first row. */
   __SE_TEMPLATE_v1 se0Params = __gen_SE_TEMPLATE_v1();
   se0Params.ICNT0            = eleCount;
   se0Params.DIM1             = strideIn;
   se0Params.ICNT1            = rowsPerStream;
   se0Params.DIM2             = eleCount;
   se0Params.ICNT2            = pKerPrivArgs->numTiles;
   se0Params.DIM3             = AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS * strideIn;
   se0Params.ICNT3            = pKerPrivArgs->numFullPasses;
   se0Params.DIMFMT           = __SE_DIMFMT_4D;
   se0Params.DECDIM1          = __SE_DECDIM_DIM2;
   se0Params.DECDIM1_WIDTH    = blockSize;
   se0Params.ELETYPE          = SE_ELETYPE;
   se0Params.VECLEN           = SE_VECLEN;

   /* The last pass of more than 8 channels: 4 rows per streaming engine, one pass */
   __SE_TEMPLATE_v1 se0LastParams = se0Params;
   se0LastParams.ICNT1            = 4;
   se0LastParams.ICNT3            = 1;

   __SA_TEMPLATE_v1 sa0Params = __gen_SA_TEMPLATE_v1();
   sa0Params.ICNT0            = blockSize;
   sa0Params.DIMFMT           = __SA_DIMFMT_1D;
   sa0Params.VECLEN           = c7x::sa_veclen<vec>::value;

   /* The index is stored as int32_t: as many lanes as the data vector (half a vector for double) */
   __SA_TEMPLATE_v1 sa1Params = __gen_SA_TEMPLATE_v1();
   sa1Params.ICNT0            = blockSize;
   sa1Params.DIMFMT           = __SA_DIMFMT_1D;
   sa1Params.VECLEN           = c7x::sa_veclen<indexOutVec>::value;

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET)      = se0Params;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET)      = se0Params;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET) = se0LastParams;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET) = se0LastParams;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET)      = sa0Params;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET)      = sa1Params;

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init_ci<float>(AUDIOLIB_kernelHandle handle);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init_ci<double>(AUDIOLIB_kernelHandle handle);

// /*******************************************************************************
//  *
//  * LANE OPERATIONS
//  *
//  ******************************************************************************/

/* Fast square root: x * (1/sqrt(x)) from the 8-bit hardware estimate. The estimate and the Newton steps use x clamped
 * to [smallest normal, largest finite], so sqrt(0) = 0 and sqrt(+inf) = +inf instead of NaN. Each Newton step doubles
 * the correct bits: two give full float precision, three full double precision. */
static inline c7x::float_vec fast_sqrt(c7x::float_vec x)
{
   c7x::float_vec raised  = __max(x, (c7x::float_vec) std::numeric_limits<float>::min());
   c7x::float_vec clamped = __min(raised, (c7x::float_vec) std::numeric_limits<float>::max());
   c7x::float_vec y       = __recip_sqrt(clamped);
   y                      = y * ((c7x::float_vec) 1.5f - (clamped * (c7x::float_vec) 0.5f * y * y));
   y                      = y * ((c7x::float_vec) 1.5f - (clamped * (c7x::float_vec) 0.5f * y * y));
   return x * y;
}
static inline c7x::double_vec fast_sqrt(c7x::double_vec x)
{
   c7x::double_vec raised  = __max(x, (c7x::double_vec) std::numeric_limits<double>::min());
   c7x::double_vec clamped = __min(raised, (c7x::double_vec) std::numeric_limits<double>::max());
   c7x::double_vec y       = __recip_sqrt(clamped);
   y                       = y * ((c7x::double_vec) 1.5 - (clamped * (c7x::double_vec) 0.5 * y * y));
   y                       = y * ((c7x::double_vec) 1.5 - (clamped * (c7x::double_vec) 0.5 * y * y));
   y                       = y * ((c7x::double_vec) 1.5 - (clamped * (c7x::double_vec) 0.5 * y * y));
   return x * y;
}

/* Lanes with the mask clear become 0. With the sign bit clear in the mask this is |x| (a NaN stays NaN and is then
 * ignored); the exec functions read that mask from the handle, so it is held in a register: as an immediate, every AND
 * would need a constant extension, which keeps the float maxAbs / minAbs loops above their streaming-engine bound. */
template <typename vec, typename indexVec>
static inline vec AUDIOLIB_frameStatistics_maskLanes(vec inVec, indexVec mask)
{
   return c7x::reinterpret<vec>(c7x::reinterpret<indexVec>(inVec) & mask);
}

/* One row of a maximum or minimum without the index: |row| for MAX_ABS and MIN_ABS (absMask: every bit but the sign
 * bit), then __max (MAX, MAX_ABS) or __min (MIN, MIN_ABS), which ignore a NaN operand. op is a template constant: the
 * choice is made at compile time. */
template <typename vec, typename indexVec, int32_t op>
static inline vec AUDIOLIB_frameStatistics_combine(vec best, vec row, indexVec absMask)
{
   vec value = (op >= AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? AUDIOLIB_frameStatistics_maskLanes(row, absMask) : row;
   return ((op == AUDIOLIB_FRAMESTATISTICS_MAX) || (op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS)) ? __max(best, value)
                                                                                             : __min(best, value);
}

/* One row of a maximum or minimum with the index: a strict compare in channel order keeps the lowest channel on ties,
 * and a NaN never compares true (ignored) */
template <typename vec, typename indexVec, int32_t op>
static inline void
AUDIOLIB_frameStatistics_combineIndex(vec &best, indexVec &bestIndex, vec row, indexVec rowIndex, indexVec absMask)
{
   vec     value  = (op >= AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? AUDIOLIB_frameStatistics_maskLanes(row, absMask) : row;
   __vpred better = ((op == AUDIOLIB_FRAMESTATISTICS_MAX) || (op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS))
                        ? __cmp_gt_pred(value, best)
                        : __cmp_lt_pred(value, best);
   best           = __select(better, value, best);
   bestIndex      = __select(better, rowIndex, bestIndex);
}

/* The index lanes as int32_t: float keeps its 32-bit lanes; double keeps the index in the low word of each 64-bit
 * lane, so the low words are dealt into the lower half of the vector */
static inline c7x::int_vec AUDIOLIB_frameStatistics_indexWords(c7x::uint_vec indexVec)
{
   return c7x::reinterpret<c7x::int_vec>(indexVec);
}
static inline c7x::make_vector<int32_t, c7x::element_count_of<c7x::double_vec>::value>::type
AUDIOLIB_frameStatistics_indexWords(c7x::ulong_vec indexVec)
{
   return c7x::reinterpret<c7x::int_vec>(__deal_stride2(c7x::reinterpret<c7x::uint_vec>(indexVec))).lo();
}

// /*******************************************************************************
//  *
//  * EXECUTION FUNCTIONS: MAX, MIN, MAX_ABS, MIN_ABS
//  *
//  ******************************************************************************/

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec start                                       = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));

   /* One channel reads row 0 on both streaming engines; a row read twice does not change a maximum or minimum */
   /* ii per tile (C7504 and C7524, compiled .asm): 1 for float and double, every op. Bound by the two streaming engines
    * (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0          = c7x::strm_eng<0, vec>::get_adv();
      vec row1          = c7x::strm_eng<1, vec>::get_adv();
      vec best          = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(start, row0, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec start                                       = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): 2 for float and double, every op. Bound by the two streaming engines
    * (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0          = c7x::strm_eng<0, vec>::get_adv();
      vec row1          = c7x::strm_eng<0, vec>::get_adv();
      vec row2          = c7x::strm_eng<1, vec>::get_adv();
      vec row3          = c7x::strm_eng<1, vec>::get_adv();
      vec best          = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(start, row0, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row2, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row3, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec start                                       = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): 4 for float and double, every op. Bound by the two streaming engines
    * (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0          = c7x::strm_eng<0, vec>::get_adv();
      vec row1          = c7x::strm_eng<0, vec>::get_adv();
      vec row2          = c7x::strm_eng<0, vec>::get_adv();
      vec row3          = c7x::strm_eng<0, vec>::get_adv();
      vec row4          = c7x::strm_eng<1, vec>::get_adv();
      vec row5          = c7x::strm_eng<1, vec>::get_adv();
      vec row6          = c7x::strm_eng<1, vec>::get_adv();
      vec row7          = c7x::strm_eng<1, vec>::get_adv();
      vec best          = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(start, row0, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row2, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row3, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row4, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row5, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row6, absMask);
      best              = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row7, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();

   return AUDIOLIB_SUCCESS;
}

/* Passes of 8 rows into the accumulator row of the handle (one stream over all of them), then a last pass of rows
 * C-8 .. C-1 into the output; rows the last pass reads again do not change a maximum or minimum */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs  = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock        = pKerPrivArgs->bufPblock;
   int32_t                            numTiles      = pKerPrivArgs->numTiles;
   int32_t                            numFullPasses = pKerPrivArgs->numFullPasses;
   dataType *restrict pInLocal                      = (dataType *) pIn;
   dataType *restrict pLastRows                     = pInLocal + pKerPrivArgs->lastPassOffset;
   vec *restrict pOutVec                            = (vec *) pOut;
   vec *restrict pBest                              = (vec *) pKerPrivArgs->pScratch;
   vec start                                        = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                 ? -std::numeric_limits<dataType>::infinity()
                                                                 : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                             : std::numeric_limits<dataType>::infinity()));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): first pass 4 for float and double. Bound by the two streaming
    * engines (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0 = c7x::strm_eng<0, vec>::get_adv();
      vec row1 = c7x::strm_eng<0, vec>::get_adv();
      vec row2 = c7x::strm_eng<0, vec>::get_adv();
      vec row3 = c7x::strm_eng<0, vec>::get_adv();
      vec row4 = c7x::strm_eng<1, vec>::get_adv();
      vec row5 = c7x::strm_eng<1, vec>::get_adv();
      vec row6 = c7x::strm_eng<1, vec>::get_adv();
      vec row7 = c7x::strm_eng<1, vec>::get_adv();
      vec best = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(start, row0, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row2, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row3, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row4, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row5, absMask);
      best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row6, absMask);
      pBest[t] = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row7, absMask);
   }
#pragma MUST_ITERATE(0, , )
   for (int32_t pass = 1; pass < numFullPasses; pass++) {
      /* ii per tile (C7504 and C7524, compiled .asm): middle passes 6 for float, 4 for double. Float misses 4: the
       * pipeliner cannot encode the address offsets of the accumulator row load and store at ii 4 or 5. */
#pragma MUST_ITERATE(1, , )
      for (int32_t t = 0; t < numTiles; t++) {
         vec row0 = c7x::strm_eng<0, vec>::get_adv();
         vec row1 = c7x::strm_eng<0, vec>::get_adv();
         vec row2 = c7x::strm_eng<0, vec>::get_adv();
         vec row3 = c7x::strm_eng<0, vec>::get_adv();
         vec row4 = c7x::strm_eng<1, vec>::get_adv();
         vec row5 = c7x::strm_eng<1, vec>::get_adv();
         vec row6 = c7x::strm_eng<1, vec>::get_adv();
         vec row7 = c7x::strm_eng<1, vec>::get_adv();
         vec best = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(pBest[t], row0, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row2, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row3, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row4, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row5, absMask);
         best     = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row6, absMask);
         pBest[t] = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row7, absMask);
      }
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   __SE0_OPEN(pLastRows, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET));
   __SE1_OPEN(pLastRows + pKerPrivArgs->se1Offset,
              *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): last pass 4 for float and double. Bound by the two streaming engines
    * (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0        = c7x::strm_eng<0, vec>::get_adv();
      vec row1        = c7x::strm_eng<0, vec>::get_adv();
      vec row2        = c7x::strm_eng<0, vec>::get_adv();
      vec row3        = c7x::strm_eng<0, vec>::get_adv();
      vec row4        = c7x::strm_eng<1, vec>::get_adv();
      vec row5        = c7x::strm_eng<1, vec>::get_adv();
      vec row6        = c7x::strm_eng<1, vec>::get_adv();
      vec row7        = c7x::strm_eng<1, vec>::get_adv();
      vec best        = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(pBest[t], row0, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row1, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row2, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row3, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row4, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row5, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row6, absMask);
      best            = AUDIOLIB_frameStatistics_combine<vec, indexVec, op>(best, row7, absMask);
      __vpred outPred = c7x::strm_agen<0, vec>::get_vpred();
      c7x::strm_agen<0, vec>::get_adv(pOutVec + t);
      __vstore_pred(outPred, pOutVec + t, best);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();

   return AUDIOLIB_SUCCESS;
}

// /*******************************************************************************
//  *
//  * EXECUTION FUNCTIONS: MAX, MIN, MAX_ABS, MIN_ABS WITH THE INDEX
//  *
//  ******************************************************************************/

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   int32_t *restrict pIndexLocal                   = (int32_t *) pIndex;
   vec      start                                  = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));
   indexVec lastRow                                = (indexVec) ((indexType) (pKerPrivArgs->numChannels - 1));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* Rows in channel order; a row read twice never wins again (strict compare), so its first index stays */
   /* ii per tile (C7504 and C7524, compiled .asm): 2 for float, 3 for double. Bound by the compare (.L/.S) and
    * the two selects (.C/.L/.M/.S) of every row. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec      row0      = c7x::strm_eng<0, vec>::get_adv();
      vec      row1      = c7x::strm_eng<1, vec>::get_adv();
      vec      best      = start;
      indexVec bestIndex = (indexVec) (0);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, (indexVec) (0), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, lastRow, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, AUDIOLIB_frameStatistics_indexWords(bestIndex));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   int32_t *restrict pIndexLocal                   = (int32_t *) pIndex;
   vec      start                                  = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));
   indexVec se1Row0                                = (indexVec) ((indexType) (pKerPrivArgs->numChannels - 2));
   indexVec se1Row1                                = se1Row0 + (indexVec) (1);

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): 4 for float, 5 for double. Bound by the compares (.L/.S) and
    * the two selects (.C/.L/.M/.S) of every row. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec      row0      = c7x::strm_eng<0, vec>::get_adv();
      vec      row1      = c7x::strm_eng<0, vec>::get_adv();
      vec      row2      = c7x::strm_eng<1, vec>::get_adv();
      vec      row3      = c7x::strm_eng<1, vec>::get_adv();
      vec      best      = start;
      indexVec bestIndex = (indexVec) (0);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, (indexVec) (0), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, (indexVec) (1), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row2, se1Row0, absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row3, se1Row1, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, AUDIOLIB_frameStatistics_indexWords(bestIndex));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   int32_t *restrict pIndexLocal                   = (int32_t *) pIndex;
   vec      start                                  = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                                                ? -std::numeric_limits<dataType>::infinity()
                                                                : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                                            : std::numeric_limits<dataType>::infinity()));
   indexVec se1Row0                                = (indexVec) ((indexType) (pKerPrivArgs->numChannels - 4));
   indexVec se1Row1                                = se1Row0 + (indexVec) (1);
   indexVec se1Row2                                = se1Row0 + (indexVec) (2);
   indexVec se1Row3                                = se1Row0 + (indexVec) (3);

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): 8 for float, 10 for double. Bound by the compares (.L/.S)
    * and the two selects (.C/.L/.M/.S) of every row. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec      row0      = c7x::strm_eng<0, vec>::get_adv();
      vec      row1      = c7x::strm_eng<0, vec>::get_adv();
      vec      row2      = c7x::strm_eng<0, vec>::get_adv();
      vec      row3      = c7x::strm_eng<0, vec>::get_adv();
      vec      row4      = c7x::strm_eng<1, vec>::get_adv();
      vec      row5      = c7x::strm_eng<1, vec>::get_adv();
      vec      row6      = c7x::strm_eng<1, vec>::get_adv();
      vec      row7      = c7x::strm_eng<1, vec>::get_adv();
      vec      best      = start;
      indexVec bestIndex = (indexVec) (0);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, (indexVec) (0), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, (indexVec) (1), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row2, (indexVec) (2), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row3, (indexVec) (3), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row4, se1Row0, absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row5, se1Row1, absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row6, se1Row2, absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row7, se1Row3, absMask);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, best);
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, AUDIOLIB_frameStatistics_indexWords(bestIndex));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs  = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock        = pKerPrivArgs->bufPblock;
   int32_t                            numTiles      = pKerPrivArgs->numTiles;
   int32_t                            numFullPasses = pKerPrivArgs->numFullPasses;
   dataType *restrict pInLocal                      = (dataType *) pIn;
   dataType *restrict pLastRows                     = pInLocal + pKerPrivArgs->lastPassOffset;
   vec *restrict pOutVec                            = (vec *) pOut;
   indexOutVec *restrict pIndexVec                  = (indexOutVec *) pIndex;
   vec *restrict pBest                              = (vec *) pKerPrivArgs->pScratch;
   indexVec *restrict pBestIndex = (indexVec *) (pKerPrivArgs->pScratch + pKerPrivArgs->scratchRowBytes);
   vec      start                = (vec) ((op == AUDIOLIB_FRAMESTATISTICS_MAX)
                                              ? -std::numeric_limits<dataType>::infinity()
                                              : ((op == AUDIOLIB_FRAMESTATISTICS_MAX_ABS) ? (dataType) 0
                                                                                          : std::numeric_limits<dataType>::infinity()));
   indexVec lastRow0             = (indexVec) ((indexType) (pKerPrivArgs->numChannels - 8));

   indexVec absMask = (indexVec) ((indexType) pKerPrivArgs->absMask);

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): first pass 8 for float, 10 for double. Bound by the compares
    * (.L/.S) and the two selects (.C/.L/.M/.S) of every row. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec      row0      = c7x::strm_eng<0, vec>::get_adv();
      vec      row1      = c7x::strm_eng<0, vec>::get_adv();
      vec      row2      = c7x::strm_eng<0, vec>::get_adv();
      vec      row3      = c7x::strm_eng<0, vec>::get_adv();
      vec      row4      = c7x::strm_eng<1, vec>::get_adv();
      vec      row5      = c7x::strm_eng<1, vec>::get_adv();
      vec      row6      = c7x::strm_eng<1, vec>::get_adv();
      vec      row7      = c7x::strm_eng<1, vec>::get_adv();
      vec      best      = start;
      indexVec bestIndex = (indexVec) (0);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, (indexVec) (0), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, (indexVec) (1), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row2, (indexVec) (2), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row3, (indexVec) (3), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row4, (indexVec) (4), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row5, (indexVec) (5), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row6, (indexVec) (6), absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row7, (indexVec) (7), absMask);
      pBest[t]      = best;
      pBestIndex[t] = bestIndex;
   }
   /* Channels of the 8 rows of the middle passes, advanced by 8 after each pass */
   indexVec row0Index = (indexVec) (AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS);
   indexVec row1Index = row0Index + (indexVec) (1);
   indexVec row2Index = row0Index + (indexVec) (2);
   indexVec row3Index = row0Index + (indexVec) (3);
   indexVec row4Index = row0Index + (indexVec) (4);
   indexVec row5Index = row0Index + (indexVec) (5);
   indexVec row6Index = row0Index + (indexVec) (6);
   indexVec row7Index = row0Index + (indexVec) (7);
   indexVec passStep  = (indexVec) (AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS);
#pragma MUST_ITERATE(0, , )
   for (int32_t pass = 1; pass < numFullPasses; pass++) {
      /* ii per tile (C7504 and C7524, compiled .asm): middle passes 8 for float and double, bound as the first pass. */
#pragma MUST_ITERATE(1, , )
      for (int32_t t = 0; t < numTiles; t++) {
         vec      row0      = c7x::strm_eng<0, vec>::get_adv();
         vec      row1      = c7x::strm_eng<0, vec>::get_adv();
         vec      row2      = c7x::strm_eng<0, vec>::get_adv();
         vec      row3      = c7x::strm_eng<0, vec>::get_adv();
         vec      row4      = c7x::strm_eng<1, vec>::get_adv();
         vec      row5      = c7x::strm_eng<1, vec>::get_adv();
         vec      row6      = c7x::strm_eng<1, vec>::get_adv();
         vec      row7      = c7x::strm_eng<1, vec>::get_adv();
         vec      best      = pBest[t];
         indexVec bestIndex = pBestIndex[t];
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, row0Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, row1Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row2, row2Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row3, row3Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row4, row4Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row5, row5Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row6, row6Index, absMask);
         AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row7, row7Index, absMask);
         pBest[t]      = best;
         pBestIndex[t] = bestIndex;
      }
      row0Index = row0Index + passStep;
      row1Index = row1Index + passStep;
      row2Index = row2Index + passStep;
      row3Index = row3Index + passStep;
      row4Index = row4Index + passStep;
      row5Index = row5Index + passStep;
      row6Index = row6Index + passStep;
      row7Index = row7Index + passStep;
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   __SE0_OPEN(pLastRows, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET));
   __SE1_OPEN(pLastRows + pKerPrivArgs->se1Offset,
              *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* Rows C-8 .. C-1; the rows already read in the previous pass never win again */
   /* ii per tile (C7504 and C7524, compiled .asm): last pass 8 for float, 9 for double, bound as the first pass. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec      row0      = c7x::strm_eng<0, vec>::get_adv();
      vec      row1      = c7x::strm_eng<0, vec>::get_adv();
      vec      row2      = c7x::strm_eng<0, vec>::get_adv();
      vec      row3      = c7x::strm_eng<0, vec>::get_adv();
      vec      row4      = c7x::strm_eng<1, vec>::get_adv();
      vec      row5      = c7x::strm_eng<1, vec>::get_adv();
      vec      row6      = c7x::strm_eng<1, vec>::get_adv();
      vec      row7      = c7x::strm_eng<1, vec>::get_adv();
      vec      best      = pBest[t];
      indexVec bestIndex = pBestIndex[t];
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row0, lastRow0, absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row1, lastRow0 + (indexVec) (1),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row2, lastRow0 + (indexVec) (2),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row3, lastRow0 + (indexVec) (3),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row4, lastRow0 + (indexVec) (4),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row5, lastRow0 + (indexVec) (5),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row6, lastRow0 + (indexVec) (6),
                                                               absMask);
      AUDIOLIB_frameStatistics_combineIndex<vec, indexVec, op>(best, bestIndex, row7, lastRow0 + (indexVec) (7),
                                                               absMask);
      __vpred outPred = c7x::strm_agen<0, vec>::get_vpred();
      c7x::strm_agen<0, vec>::get_adv(pOutVec + t);
      __vstore_pred(outPred, pOutVec + t, best);
      __vpred indexPred = c7x::strm_agen<1, indexOutVec>::get_vpred();
      c7x::strm_agen<1, indexOutVec>::get_adv(pIndexVec + t);
      __vstore_pred(indexPred, pIndexVec + t, AUDIOLIB_frameStatistics_indexWords(bestIndex));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

// /*******************************************************************************
//  *
//  * EXECUTION FUNCTIONS: SUM, MEAN
//  *
//  ******************************************************************************/

/* sum * outputScale: 1 for SUM, 1 / C for MEAN. Rows read by both streaming engines are masked out on engine 1. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask1                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): 1 for float and double. Bound by the two streaming engines (one
    * vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0      = c7x::strm_eng<0, vec>::get_adv();
      vec     row1      = c7x::strm_eng<1, vec>::get_adv();
      vec     sum       = row0 + AUDIOLIB_frameStatistics_maskLanes(row1, mask1);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, sum * scale);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask2                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* 3 channels: engine 1 reads rows 1 and 2, row 1 is masked */
   /* ii per tile (C7504 and C7524, compiled .asm): 2 for float and double. Bound by the two streaming engines (one
    * vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0      = c7x::strm_eng<0, vec>::get_adv();
      vec     row1      = c7x::strm_eng<0, vec>::get_adv();
      vec     row2      = c7x::strm_eng<1, vec>::get_adv();
      vec     row3      = c7x::strm_eng<1, vec>::get_adv();
      vec     sum       = (row0 + row1) + (AUDIOLIB_frameStatistics_maskLanes(row2, mask2) + row3);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, sum * scale);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask4                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask5                                  = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask6                                  = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* 5 to 7 channels: the first 8 - C rows of engine 1 repeat rows of engine 0 and are masked */
   /* ii per tile (C7504 and C7524, compiled .asm): 4 for float and double. Bound by the two streaming engines (one
    * vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0 = c7x::strm_eng<0, vec>::get_adv();
      vec row1 = c7x::strm_eng<0, vec>::get_adv();
      vec row2 = c7x::strm_eng<0, vec>::get_adv();
      vec row3 = c7x::strm_eng<0, vec>::get_adv();
      vec row4 = c7x::strm_eng<1, vec>::get_adv();
      vec row5 = c7x::strm_eng<1, vec>::get_adv();
      vec row6 = c7x::strm_eng<1, vec>::get_adv();
      vec row7 = c7x::strm_eng<1, vec>::get_adv();
      vec sum0 = (row0 + row1) + (row2 + row3);
      vec sum1 = (AUDIOLIB_frameStatistics_maskLanes(row4, mask4) + AUDIOLIB_frameStatistics_maskLanes(row5, mask5)) +
                 (AUDIOLIB_frameStatistics_maskLanes(row6, mask6) + row7);
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (sum0 + sum1) * scale);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs  = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock        = pKerPrivArgs->bufPblock;
   int32_t                            numTiles      = pKerPrivArgs->numTiles;
   int32_t                            numFullPasses = pKerPrivArgs->numFullPasses;
   int32_t                            repeated      = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                      = (dataType *) pIn;
   dataType *restrict pLastRows                     = pInLocal + pKerPrivArgs->lastPassOffset;
   vec *restrict pOutVec                            = (vec *) pOut;
   vec *restrict pSum                               = (vec *) pKerPrivArgs->pScratch;
   vec      scale                                   = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask0                                   = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask1                                   = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask2                                   = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));
   indexVec mask3                                   = (indexVec) ((indexType) 0 - (indexType) (3 >= repeated));
   indexVec mask4                                   = (indexVec) ((indexType) 0 - (indexType) (4 >= repeated));
   indexVec mask5                                   = (indexVec) ((indexType) 0 - (indexType) (5 >= repeated));
   indexVec mask6                                   = (indexVec) ((indexType) 0 - (indexType) (6 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): first pass 4 for float and double. Bound by the two streaming
    * engines (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0 = c7x::strm_eng<0, vec>::get_adv();
      vec row1 = c7x::strm_eng<0, vec>::get_adv();
      vec row2 = c7x::strm_eng<0, vec>::get_adv();
      vec row3 = c7x::strm_eng<0, vec>::get_adv();
      vec row4 = c7x::strm_eng<1, vec>::get_adv();
      vec row5 = c7x::strm_eng<1, vec>::get_adv();
      vec row6 = c7x::strm_eng<1, vec>::get_adv();
      vec row7 = c7x::strm_eng<1, vec>::get_adv();
      pSum[t]  = ((row0 + row1) + (row2 + row3)) + ((row4 + row5) + (row6 + row7));
   }
#pragma MUST_ITERATE(0, , )
   for (int32_t pass = 1; pass < numFullPasses; pass++) {
      /* ii per tile (C7504 and C7524, compiled .asm): middle passes 4 for float and double. Bound by the two streaming
       * engines (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
      for (int32_t t = 0; t < numTiles; t++) {
         vec row0 = c7x::strm_eng<0, vec>::get_adv();
         vec row1 = c7x::strm_eng<0, vec>::get_adv();
         vec row2 = c7x::strm_eng<0, vec>::get_adv();
         vec row3 = c7x::strm_eng<0, vec>::get_adv();
         vec row4 = c7x::strm_eng<1, vec>::get_adv();
         vec row5 = c7x::strm_eng<1, vec>::get_adv();
         vec row6 = c7x::strm_eng<1, vec>::get_adv();
         vec row7 = c7x::strm_eng<1, vec>::get_adv();
         pSum[t]  = pSum[t] + (((row0 + row1) + (row2 + row3)) + ((row4 + row5) + (row6 + row7)));
      }
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   __SE0_OPEN(pLastRows, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET));
   __SE1_OPEN(pLastRows + pKerPrivArgs->se1Offset,
              *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* Rows C-8 .. C-1; the first 8 * numPasses - C of them were summed in the previous pass and are masked */
   /* ii per tile (C7504 and C7524, compiled .asm): last pass 4 for float and double. Bound by the two streaming engines
    * (one vector each per cycle). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask0);
      vec     row1    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask1);
      vec     row2    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask2);
      vec     row3    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask3);
      vec     row4    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask4);
      vec     row5    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask5);
      vec     row6    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask6);
      vec     row7    = c7x::strm_eng<1, vec>::get_adv();
      vec     sum     = pSum[t] + (((row0 + row1) + (row2 + row3)) + ((row4 + row5) + (row6 + row7)));
      __vpred outPred = c7x::strm_agen<0, vec>::get_vpred();
      c7x::strm_agen<0, vec>::get_adv(pOutVec + t);
      __vstore_pred(outPred, pOutVec + t, sum * scale);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

// /*******************************************************************************
//  *
//  * EXECUTION FUNCTIONS: SUM_SQUARES, AVG_ENERGY, RMS
//  *
//  ******************************************************************************/

/* sumSquares * outputScale (1 for SUM_SQUARES, 1 / C for AVG_ENERGY and RMS), with the square root for RMS (withSqrt is
 * a template constant: the choice is made at compile time) */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask1                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 2 (rms 6), double 3 (rms 15). Bound by the multipliers
    * (.M/.N; double multiplies run on .N only); rms adds the estimate and the Newton steps of the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0      = c7x::strm_eng<0, vec>::get_adv();
      vec     row1      = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask1);
      vec     sum       = ((row0 * row0) + (row1 * row1)) * scale;
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(sum) : sum);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask2                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 3 (rms 8), double 5 (rms 16). Bound by the multipliers
    * (.M/.N; double multiplies run on .N only); rms adds the estimate and the Newton steps of the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0      = c7x::strm_eng<0, vec>::get_adv();
      vec     row1      = c7x::strm_eng<0, vec>::get_adv();
      vec     row2      = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask2);
      vec     row3      = c7x::strm_eng<1, vec>::get_adv();
      vec     sum       = (((row0 * row0) + (row1 * row1)) + ((row2 * row2) + (row3 * row3))) * scale;
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(sum) : sum);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      scale                                  = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask4                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask5                                  = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask6                                  = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 5 (rms 9), double 9 (rms 20). Bound by the multipliers
    * (.M/.N; double multiplies run on .N only); rms adds the estimate and the Newton steps of the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0      = c7x::strm_eng<0, vec>::get_adv();
      vec     row1      = c7x::strm_eng<0, vec>::get_adv();
      vec     row2      = c7x::strm_eng<0, vec>::get_adv();
      vec     row3      = c7x::strm_eng<0, vec>::get_adv();
      vec     row4      = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask4);
      vec     row5      = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask5);
      vec     row6      = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask6);
      vec     row7      = c7x::strm_eng<1, vec>::get_adv();
      vec     sum0      = ((row0 * row0) + (row1 * row1)) + ((row2 * row2) + (row3 * row3));
      vec     sum1      = ((row4 * row4) + (row5 * row5)) + ((row6 * row6) + (row7 * row7));
      vec     sum       = (sum0 + sum1) * scale;
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(sum) : sum);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs  = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock        = pKerPrivArgs->bufPblock;
   int32_t                            numTiles      = pKerPrivArgs->numTiles;
   int32_t                            numFullPasses = pKerPrivArgs->numFullPasses;
   int32_t                            repeated      = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                      = (dataType *) pIn;
   dataType *restrict pLastRows                     = pInLocal + pKerPrivArgs->lastPassOffset;
   vec *restrict pOutVec                            = (vec *) pOut;
   vec *restrict pSum                               = (vec *) pKerPrivArgs->pScratch;
   vec      scale                                   = (vec) ((dataType) pKerPrivArgs->outputScale);
   indexVec mask0                                   = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask1                                   = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask2                                   = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));
   indexVec mask3                                   = (indexVec) ((indexType) 0 - (indexType) (3 >= repeated));
   indexVec mask4                                   = (indexVec) ((indexType) 0 - (indexType) (4 >= repeated));
   indexVec mask5                                   = (indexVec) ((indexType) 0 - (indexType) (5 >= repeated));
   indexVec mask6                                   = (indexVec) ((indexType) 0 - (indexType) (6 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): first pass 4 for float, 8 for double. Bound by the streaming
    * engines for float and by the double multiplies (.N only) for double. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec row0 = c7x::strm_eng<0, vec>::get_adv();
      vec row1 = c7x::strm_eng<0, vec>::get_adv();
      vec row2 = c7x::strm_eng<0, vec>::get_adv();
      vec row3 = c7x::strm_eng<0, vec>::get_adv();
      vec row4 = c7x::strm_eng<1, vec>::get_adv();
      vec row5 = c7x::strm_eng<1, vec>::get_adv();
      vec row6 = c7x::strm_eng<1, vec>::get_adv();
      vec row7 = c7x::strm_eng<1, vec>::get_adv();
      vec sum0 = ((row0 * row0) + (row1 * row1)) + ((row2 * row2) + (row3 * row3));
      vec sum1 = ((row4 * row4) + (row5 * row5)) + ((row6 * row6) + (row7 * row7));
      pSum[t]  = sum0 + sum1;
   }
#pragma MUST_ITERATE(0, , )
   for (int32_t pass = 1; pass < numFullPasses; pass++) {
      /* ii per tile (C7504 and C7524, compiled .asm): middle passes 4 for float, 8 for double, bound as the first pass.
       */
#pragma MUST_ITERATE(1, , )
      for (int32_t t = 0; t < numTiles; t++) {
         vec row0 = c7x::strm_eng<0, vec>::get_adv();
         vec row1 = c7x::strm_eng<0, vec>::get_adv();
         vec row2 = c7x::strm_eng<0, vec>::get_adv();
         vec row3 = c7x::strm_eng<0, vec>::get_adv();
         vec row4 = c7x::strm_eng<1, vec>::get_adv();
         vec row5 = c7x::strm_eng<1, vec>::get_adv();
         vec row6 = c7x::strm_eng<1, vec>::get_adv();
         vec row7 = c7x::strm_eng<1, vec>::get_adv();
         vec sum0 = ((row0 * row0) + (row1 * row1)) + ((row2 * row2) + (row3 * row3));
         vec sum1 = ((row4 * row4) + (row5 * row5)) + ((row6 * row6) + (row7 * row7));
         pSum[t]  = pSum[t] + (sum0 + sum1);
      }
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   __SE0_OPEN(pLastRows, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET));
   __SE1_OPEN(pLastRows + pKerPrivArgs->se1Offset,
              *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* Rows C-8 .. C-1; the first 8 * numPasses - C of them were summed in the previous pass and are masked */
   /* ii per tile (C7504 and C7524, compiled .asm): last pass float 6 (rms 10), double 9 (rms 20). Bound by the
    * multipliers (.M/.N); rms adds the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     row0    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask0);
      vec     row1    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask1);
      vec     row2    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask2);
      vec     row3    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv(), mask3);
      vec     row4    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask4);
      vec     row5    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask5);
      vec     row6    = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv(), mask6);
      vec     row7    = c7x::strm_eng<1, vec>::get_adv();
      vec     sum0    = ((row0 * row0) + (row1 * row1)) + ((row2 * row2) + (row3 * row3));
      vec     sum1    = ((row4 * row4) + (row5 * row5)) + ((row6 * row6) + (row7 * row7));
      vec     sum     = (pSum[t] + (sum0 + sum1)) * scale;
      __vpred outPred = c7x::strm_agen<0, vec>::get_vpred();
      c7x::strm_agen<0, vec>::get_adv(pOutVec + t);
      __vstore_pred(outPred, pOutVec + t, (withSqrt == 1) ? fast_sqrt(sum) : sum);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

// /*******************************************************************************
//  *
//  * EXECUTION FUNCTIONS: VARIANCE, STDDEV
//  *
//  ******************************************************************************/

/* Shifted sums over the channels: d_c = x_c - x_0, S1 = sum d_c, S2 = sum d_c^2, then
 * var = max((S2 - S1^2 / C) / C, 0) and, for STDDEV (withSqrt), std = sqrt(var). Row 0 of engine 0 is the shift. */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      rc                                     = (vec) ((dataType) pKerPrivArgs->recipChannels);
   indexVec mask1                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 2 (std 7), double 3 (std 14). Bound by the multipliers
    * (.M/.N; double multiplies run on .N only); std adds the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     x0        = c7x::strm_eng<0, vec>::get_adv();
      vec     d1        = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask1);
      vec     variance  = __max(((d1 * d1) - (d1 * d1 * rc)) * rc, (vec) (0));
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(variance) : variance);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      rc                                     = (vec) ((dataType) pKerPrivArgs->recipChannels);
   indexVec mask2                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 4 (std 8), double 6 (std 17). Bound by the subtracts and
    * adds (.C/.L/.S) and the multipliers (.M/.N); std adds the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     x0        = c7x::strm_eng<0, vec>::get_adv();
      vec     d1        = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec     d2        = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask2);
      vec     d3        = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec     s1        = (d1 + d2) + d3;
      vec     s2        = ((d1 * d1) + (d2 * d2)) + (d3 * d3);
      vec     variance  = __max((s2 - (s1 * s1 * rc)) * rc, (vec) (0));
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(variance) : variance);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock       = pKerPrivArgs->bufPblock;
   int32_t                            numTiles     = pKerPrivArgs->numTiles;
   int32_t                            repeated     = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                     = (dataType *) pIn;
   dataType *restrict pOutLocal                    = (dataType *) pOut;
   vec      rc                                     = (vec) ((dataType) pKerPrivArgs->recipChannels);
   indexVec mask4                                  = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask5                                  = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask6                                  = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): float 8 (std 12), double 10 (std 21). Bound by the subtracts
    * and adds (.C/.L/.S) and the multipliers (.M/.N); std adds the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     x0        = c7x::strm_eng<0, vec>::get_adv();
      vec     d1        = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec     d2        = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec     d3        = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec     d4        = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask4);
      vec     d5        = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask5);
      vec     d6        = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask6);
      vec     d7        = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec     s1        = ((d1 + d2) + (d3 + d4)) + ((d5 + d6) + d7);
      vec     s2        = (((d1 * d1) + (d2 * d2)) + ((d3 * d3) + (d4 * d4))) + (((d5 * d5) + (d6 * d6)) + (d7 * d7));
      vec     variance  = __max((s2 - (s1 * s1 * rc)) * rc, (vec) (0));
      __vpred outPred   = c7x::strm_agen<0, vec>::get_vpred();
      vec    *pOutStore = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(outPred, pOutStore, (withSqrt == 1) ? fast_sqrt(variance) : variance);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

/* The shift x0 (row 0) and the shifted sums S1, S2 are kept in three accumulator rows of the handle between passes */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex)
{
   typedef typename c7x::make_full_vector<dataType>::type                                         vec;
   typedef typename std::conditional<sizeof(dataType) == sizeof(float), uint32_t, uint64_t>::type indexType;
   typedef typename c7x::make_full_vector<indexType>::type                                        indexVec;
   typedef typename c7x::make_vector<int32_t, c7x::element_count_of<vec>::value>::type            indexOutVec;

   AUDIOLIB_frameStatistics_PrivArgs *pKerPrivArgs  = (AUDIOLIB_frameStatistics_PrivArgs *) handle;
   uint8_t                           *pBlock        = pKerPrivArgs->bufPblock;
   int32_t                            numTiles      = pKerPrivArgs->numTiles;
   int32_t                            numFullPasses = pKerPrivArgs->numFullPasses;
   int32_t                            repeated      = pKerPrivArgs->numRepeatedRows;
   dataType *restrict pInLocal                      = (dataType *) pIn;
   dataType *restrict pLastRows                     = pInLocal + pKerPrivArgs->lastPassOffset;
   vec *restrict pOutVec                            = (vec *) pOut;
   vec *restrict pS1                                = (vec *) pKerPrivArgs->pScratch;
   vec *restrict pS2                                = (vec *) (pKerPrivArgs->pScratch + pKerPrivArgs->scratchRowBytes);
   vec *restrict pX0 = (vec *) (pKerPrivArgs->pScratch + (2 * pKerPrivArgs->scratchRowBytes));
   vec      rc       = (vec) ((dataType) pKerPrivArgs->recipChannels);
   indexVec mask0    = (indexVec) ((indexType) 0 - (indexType) (0 >= repeated));
   indexVec mask1    = (indexVec) ((indexType) 0 - (indexType) (1 >= repeated));
   indexVec mask2    = (indexVec) ((indexType) 0 - (indexType) (2 >= repeated));
   indexVec mask3    = (indexVec) ((indexType) 0 - (indexType) (3 >= repeated));
   indexVec mask4    = (indexVec) ((indexType) 0 - (indexType) (4 >= repeated));
   indexVec mask5    = (indexVec) ((indexType) 0 - (indexType) (5 >= repeated));
   indexVec mask6    = (indexVec) ((indexType) 0 - (indexType) (6 >= repeated));

   __SE0_OPEN(pInLocal, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET));
   __SE1_OPEN(pInLocal + pKerPrivArgs->se1Offset, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET));

   /* ii per tile (C7504 and C7524, compiled .asm): first pass 7 for float and double. Bound by the subtracts and
    * adds (.C/.L/.S). */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec x0 = c7x::strm_eng<0, vec>::get_adv();
      vec d1 = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec d2 = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec d3 = c7x::strm_eng<0, vec>::get_adv() - x0;
      vec d4 = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec d5 = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec d6 = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec d7 = c7x::strm_eng<1, vec>::get_adv() - x0;
      pX0[t] = x0;
      pS1[t] = ((d1 + d2) + (d3 + d4)) + ((d5 + d6) + d7);
      pS2[t] = (((d1 * d1) + (d2 * d2)) + ((d3 * d3) + (d4 * d4))) + (((d5 * d5) + (d6 * d6)) + (d7 * d7));
   }
#pragma MUST_ITERATE(0, , )
   for (int32_t pass = 1; pass < numFullPasses; pass++) {
      /* ii per tile (C7504 and C7524, compiled .asm): middle passes 8 for float and double, bound as the first pass. */
#pragma MUST_ITERATE(1, , )
      for (int32_t t = 0; t < numTiles; t++) {
         vec x0 = pX0[t];
         vec d0 = c7x::strm_eng<0, vec>::get_adv() - x0;
         vec d1 = c7x::strm_eng<0, vec>::get_adv() - x0;
         vec d2 = c7x::strm_eng<0, vec>::get_adv() - x0;
         vec d3 = c7x::strm_eng<0, vec>::get_adv() - x0;
         vec d4 = c7x::strm_eng<1, vec>::get_adv() - x0;
         vec d5 = c7x::strm_eng<1, vec>::get_adv() - x0;
         vec d6 = c7x::strm_eng<1, vec>::get_adv() - x0;
         vec d7 = c7x::strm_eng<1, vec>::get_adv() - x0;
         pS1[t] = pS1[t] + (((d0 + d1) + (d2 + d3)) + ((d4 + d5) + (d6 + d7)));
         pS2[t] = pS2[t] + ((((d0 * d0) + (d1 * d1)) + ((d2 * d2) + (d3 * d3))) +
                            (((d4 * d4) + (d5 * d5)) + ((d6 * d6) + (d7 * d7))));
      }
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   __SE0_OPEN(pLastRows, *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_LAST_PARAM_OFFSET));
   __SE1_OPEN(pLastRows + pKerPrivArgs->se1Offset,
              *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_LAST_PARAM_OFFSET));
   __SA0_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET));
   __SA1_OPEN(*(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET));

   /* Rows C-8 .. C-1; the first 8 * numPasses - C of them were summed in the previous pass and are masked */
   /* ii per tile (C7504 and C7524, compiled .asm): last pass float 10 (std 15), double 12 (std 24). Bound by the
    * subtracts and adds (.C/.L/.S) and the multipliers (.M/.N); std adds the square root. */
#pragma MUST_ITERATE(1, , )
   for (int32_t t = 0; t < numTiles; t++) {
      vec     x0       = pX0[t];
      vec     d0       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv() - x0, mask0);
      vec     d1       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv() - x0, mask1);
      vec     d2       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv() - x0, mask2);
      vec     d3       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<0, vec>::get_adv() - x0, mask3);
      vec     d4       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask4);
      vec     d5       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask5);
      vec     d6       = AUDIOLIB_frameStatistics_maskLanes(c7x::strm_eng<1, vec>::get_adv() - x0, mask6);
      vec     d7       = c7x::strm_eng<1, vec>::get_adv() - x0;
      vec     s1       = pS1[t] + (((d0 + d1) + (d2 + d3)) + ((d4 + d5) + (d6 + d7)));
      vec     s2       = pS2[t] + ((((d0 * d0) + (d1 * d1)) + ((d2 * d2) + (d3 * d3))) +
                         (((d4 * d4) + (d5 * d5)) + ((d6 * d6) + (d7 * d7))));
      vec     variance = __max((s2 - (s1 * s1 * rc)) * rc, (vec) (0));
      __vpred outPred  = c7x::strm_agen<0, vec>::get_vpred();
      c7x::strm_agen<0, vec>::get_adv(pOutVec + t);
      __vstore_pred(outPred, pOutVec + t, (withSqrt == 1) ? fast_sqrt(variance) : variance);
   }

   /* The statistics without an index write index 0 when the index output is enabled (0 tiles otherwise) */
   int32_t numIndexTiles         = (int32_t) pKerPrivArgs->initArgs.outputIndex * numTiles;
   int32_t *restrict pIndexLocal = (int32_t *) pIndex;
   /* ii = 1 cycle per tile (float and double, C7504 and C7524, compiled .asm): one predicated store */
#pragma MUST_ITERATE(0, , )
   for (int32_t t = 0; t < numIndexTiles; t++) {
      __vpred      indexPred   = c7x::strm_agen<1, indexOutVec>::get_vpred();
      indexOutVec *pIndexStore = c7x::strm_agen<1, indexOutVec>::get_adv(pIndexLocal);
      __vstore_pred(indexPred, pIndexStore, (indexOutVec) (0));
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return AUDIOLIB_SUCCESS;
}

// /*******************************************************************************
//  *
//  * EXPLICIT INSTANTIATIONS
//  *
//  ******************************************************************************/

template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<float, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo2Channels_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut,
                                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo4Channels_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut,
                                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo8Channels_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut,
                                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_over8Channels_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut,
                                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut,
                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MAX_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci<double, AUDIOLIB_FRAMESTATISTICS_MIN_ABS>(
    AUDIOLIB_kernelHandle handle,
    void *restrict pIn,
    void *restrict pOut,
    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo2Channels_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut,
                                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo4Channels_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut,
                                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo8Channels_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut,
                                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_over8Channels_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut,
                                                                                    void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pOut,
                                                                     void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
template AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);
