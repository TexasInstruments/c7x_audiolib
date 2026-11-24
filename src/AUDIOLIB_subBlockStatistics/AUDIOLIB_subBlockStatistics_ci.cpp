// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_inlines.h"
#include "AUDIOLIB_subBlockStatistics_priv.h"
#include <cstring>
#include <limits>

#define SE_PARAM_BASE (0x0000)
#define SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET (SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET (SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET (SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE0_FULL_CHANNEL_STATS_PARAM_OFFSET (SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA0_FULL_CHANNEL_STATS_PARAM_OFFSET (SE_SE0_FULL_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE1_FULL_CHANNEL_STATS_PARAM_OFFSET (SE_SA0_FULL_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_FULL_CHANNEL_STATS_PARAM_OFFSET (SE_SE1_FULL_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE0_FRAME_PARAM_OFFSET (SE_SA1_FULL_CHANNEL_STATS_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE1_FRAME_PARAM_OFFSET (SE_SE0_FRAME_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_PER_CHANNEL_PARAM_BLOCKS    (4U)

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init_ci(AUDIOLIB_kernelHandle         handle,
                                                    const AUDIOLIB_bufParams2D_t *bufParamsIn,
                                                    const AUDIOLIB_bufParams2D_t *bufParamsOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint32_t                              eleCount     = c7x::element_count_of<vec>::value;
   uint32_t                              wBlocks      = AUDIOLIB_ceilingDiv(pKerPrivArgs->subBlockSize, eleCount);

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_subBlockStatistics_init_ci \n");

   __SE_TEMPLATE_v1 se0ParamsPerChanStats  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa0ParamsPerChanStats  = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se1ParamsPerChanStats  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa1ParamsPerChanStats  = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se0ParamsFullChanStats = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa0ParamsFullChanStats = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 se1ParamsFullChanStats = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 sa1ParamsFullChanStats = __gen_SA_TEMPLATE_v1();

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<vec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<vec>::value;
   __SA_VECLEN  SA_VECLEN  = c7x::sa_veclen<vec>::value;

   // /******************************************************************************************/
   // /* Prepare streaming engine 0 to fetch input samples for per channel subBlock statistics  */
   // /******************************************************************************************/
   se0ParamsPerChanStats.ICNT0         = eleCount;
   se0ParamsPerChanStats.DIM1          = eleCount;
   se0ParamsPerChanStats.ICNT1         = wBlocks % 2 == 0 ? wBlocks : wBlocks + 1; // to ensure even number of blocks;
   se0ParamsPerChanStats.DIM2          = pKerPrivArgs->subBlockSize;
   se0ParamsPerChanStats.ICNT2         = pKerPrivArgs->outputBlockSize;
   se0ParamsPerChanStats.DIM3          = pKerPrivArgs->strideInElements * 2;
   se0ParamsPerChanStats.ICNT3         = (pKerPrivArgs->numChannels + 1) / 2;
   se0ParamsPerChanStats.DECDIM1       = __SE_DECDIM_DIM1;
   se0ParamsPerChanStats.DECDIM1_WIDTH = pKerPrivArgs->subBlockSize;
   se0ParamsPerChanStats.FILLVAL       = __SE_FILLVAL_USER;
   se0ParamsPerChanStats.DIMFMT        = __SE_DIMFMT_4D;
   se0ParamsPerChanStats.ELETYPE       = SE_ELETYPE;
   se0ParamsPerChanStats.VECLEN        = SE_VECLEN;

   // /******************************************************************************************/
   // /* Prepare streaming engine 1 to fetch input samples for per channel subBlock statistics  */
   // /******************************************************************************************/
   se1ParamsPerChanStats.ICNT0 = eleCount; // 8
   se1ParamsPerChanStats.DIM1  = eleCount;
   se1ParamsPerChanStats.ICNT1 = wBlocks % 2 == 0 ? wBlocks : wBlocks + 1; // to ensure even number of blocks
   se1ParamsPerChanStats.DIM2  = pKerPrivArgs->subBlockSize;
   se1ParamsPerChanStats.ICNT2 = pKerPrivArgs->outputBlockSize;
   se1ParamsPerChanStats.DIM3  = pKerPrivArgs->strideInElements * 2;
   se1ParamsPerChanStats.ICNT3 =
       pKerPrivArgs->numChannels == 1 ? (pKerPrivArgs->numChannels + 1) / 2 : (pKerPrivArgs->numChannels) / 2;
   se1ParamsPerChanStats.DECDIM1       = __SE_DECDIM_DIM1;
   se1ParamsPerChanStats.DECDIM1_WIDTH = pKerPrivArgs->subBlockSize;
   se1ParamsPerChanStats.FILLVAL       = __SE_FILLVAL_USER;
   se1ParamsPerChanStats.DIMFMT        = __SE_DIMFMT_4D;
   se1ParamsPerChanStats.ELETYPE       = SE_ELETYPE;
   se1ParamsPerChanStats.VECLEN        = SE_VECLEN;

   // /******************************************************************************************/
   // /* Prepare streaming engine 0 to fetch input samples for full channel subBlock statistics */
   // /******************************************************************************************/
   se0ParamsFullChanStats.ICNT0   = pKerPrivArgs->subBlockSize;
   se0ParamsFullChanStats.DIM1    = pKerPrivArgs->strideInElements;
   se0ParamsFullChanStats.ICNT1   = pKerPrivArgs->numChannels;
   se0ParamsFullChanStats.DIM2    = pKerPrivArgs->subBlockSize * 2;
   se0ParamsFullChanStats.ICNT2   = AUDIOLIB_ceilingDiv(pKerPrivArgs->outputBlockSize, 2);
   se0ParamsFullChanStats.FILLVAL = __SE_FILLVAL_USER;
   se0ParamsFullChanStats.DIMFMT  = __SE_DIMFMT_3D;
   se0ParamsFullChanStats.ELETYPE = SE_ELETYPE;
   se0ParamsFullChanStats.VECLEN  = SE_VECLEN;

   // /******************************************************************************************/
   // /* Prepare streaming engine 1 to fetch input samples for full channel subBlock statistics */
   // /******************************************************************************************/
   se1ParamsFullChanStats.ICNT0 = pKerPrivArgs->subBlockSize;
   se1ParamsFullChanStats.DIM1  = pKerPrivArgs->strideInElements;
   se1ParamsFullChanStats.ICNT1 = pKerPrivArgs->numChannels;
   se1ParamsFullChanStats.DIM2  = pKerPrivArgs->subBlockSize * 2;
   // one sub-block: SE1 reads it as well (SE0 and SE1 give the same result)
   se1ParamsFullChanStats.ICNT2   = (pKerPrivArgs->outputBlockSize == 1) ? 1 : pKerPrivArgs->outputBlockSize / 2;
   se1ParamsFullChanStats.FILLVAL = __SE_FILLVAL_USER;
   se1ParamsFullChanStats.DIMFMT  = __SE_DIMFMT_3D;
   se1ParamsFullChanStats.ELETYPE = SE_ELETYPE;
   se1ParamsFullChanStats.VECLEN  = SE_VECLEN;

   // /******************************************************************************************/
   // /* Prepare SA template to store output for per channel subBlock statistics                */
   // /******************************************************************************************/
   sa0ParamsPerChanStats.ICNT0  = 1;
   sa0ParamsPerChanStats.DIM1   = 1;
   sa0ParamsPerChanStats.ICNT1  = pKerPrivArgs->outputBlockSize;
   sa0ParamsPerChanStats.DIM2   = pKerPrivArgs->strideOutElements * 2;
   sa0ParamsPerChanStats.ICNT2  = AUDIOLIB_ceilingDiv(pKerPrivArgs->numChannels, 2);
   sa0ParamsPerChanStats.DIMFMT = __SA_DIMFMT_3D;
   sa0ParamsPerChanStats.VECLEN = SA_VECLEN;

   // /******************************************************************************************/
   // /* Prepare SA template to store output for per channel subBlock statistics                */
   // /******************************************************************************************/
   sa1ParamsPerChanStats.ICNT0  = 1;
   sa1ParamsPerChanStats.DIM1   = 1;
   sa1ParamsPerChanStats.ICNT1  = pKerPrivArgs->outputBlockSize;
   sa1ParamsPerChanStats.DIM2   = pKerPrivArgs->strideOutElements * 2;
   sa1ParamsPerChanStats.ICNT2  = pKerPrivArgs->numChannels > 2 ? pKerPrivArgs->numChannels / 2 : 1;
   sa1ParamsPerChanStats.DIMFMT = __SA_DIMFMT_3D;
   sa1ParamsPerChanStats.VECLEN = SA_VECLEN;

   // /******************************************************************************************/
   // /* Prepare SA template to store output for full channel subBlock statistics               */
   // /******************************************************************************************/
   sa0ParamsFullChanStats.ICNT0 = 1;
   sa0ParamsFullChanStats.DIM1  = 2;
   sa0ParamsFullChanStats.ICNT1 =
       pKerPrivArgs->outputBlockSize > 2 ? AUDIOLIB_ceilingDiv(pKerPrivArgs->outputBlockSize, 2) : 1;
   sa0ParamsFullChanStats.DIMFMT = __SA_DIMFMT_2D;
   sa0ParamsFullChanStats.VECLEN = SA_VECLEN;

   // /******************************************************************************************/
   // /* Prepare SA template to store output for full channel subBlock statistics               */
   // /******************************************************************************************/
   sa1ParamsFullChanStats.ICNT0  = 1;
   sa1ParamsFullChanStats.DIM1   = 2;
   sa1ParamsFullChanStats.ICNT1  = pKerPrivArgs->outputBlockSize > 2 ? pKerPrivArgs->outputBlockSize / 2 : 1;
   sa1ParamsFullChanStats.DIMFMT = __SA_DIMFMT_2D;
   sa1ParamsFullChanStats.VECLEN = SA_VECLEN;

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET)  = se0ParamsPerChanStats;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET)  = sa0ParamsPerChanStats;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET)  = se1ParamsPerChanStats;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET)  = sa1ParamsPerChanStats;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_FULL_CHANNEL_STATS_PARAM_OFFSET) = se0ParamsFullChanStats;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_FULL_CHANNEL_STATS_PARAM_OFFSET) = sa0ParamsFullChanStats;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_FULL_CHANNEL_STATS_PARAM_OFFSET) = se1ParamsFullChanStats;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_FULL_CHANNEL_STATS_PARAM_OFFSET) = sa1ParamsFullChanStats;

   // Store pIn and pOut offsets, numBlocks, and wBlocks for per-channel and full-channel
   pKerPrivArgs->pInOffsets[0] =
       ((pKerPrivArgs->numChannels == 1) || (pKerPrivArgs->outputBlockSize == 1)) ? 0 : pKerPrivArgs->subBlockSize;
   pKerPrivArgs->pInOffsets[1] = pKerPrivArgs->numChannels == 1 ? 0 : pKerPrivArgs->strideInElements;
   // one sub-block: SA1 writes its (identical) result to output 0, not past the output
   pKerPrivArgs->pOutOffsets[0]   = (pKerPrivArgs->outputBlockSize == 1) ? 0 : 1;
   pKerPrivArgs->pOutOffsets[1]   = pKerPrivArgs->numChannels == 1 ? 0 : pKerPrivArgs->strideOutElements;
   pKerPrivArgs->numBlocks[0]     = (pKerPrivArgs->outputBlockSize + 1) / 2;
   pKerPrivArgs->numBlocks[1]     = pKerPrivArgs->outputBlockSize * ((pKerPrivArgs->numChannels + 1) / 2);
   pKerPrivArgs->wBlocksArray[0]  = wBlocks * pKerPrivArgs->numChannels;
   pKerPrivArgs->wBlocksArray[1]  = wBlocks;
   // vectors each SE delivers per sub-block: all channels of the sub-block (all-channel mode) or one row padded to an
   // even count (per channel, ICNT1 of the per-channel template)
   pKerPrivArgs->vectorsPerSe[0]  = wBlocks * pKerPrivArgs->numChannels;
   pKerPrivArgs->vectorsPerSe[1]  = wBlocks + (wBlocks % 2U);
   pKerPrivArgs->subBlockSizes[0] = pKerPrivArgs->subBlockSize * pKerPrivArgs->numChannels;
   pKerPrivArgs->subBlockSizes[1] = pKerPrivArgs->subBlockSize;
   // exact 1/N of both sample counts, rounded to the data type in exec
   pKerPrivArgs->invSubBlockSizes[0] = 1.0 / (double) pKerPrivArgs->subBlockSizes[0];
   pKerPrivArgs->invSubBlockSizes[1] = 1.0 / (double) pKerPrivArgs->subBlockSizes[1];

   if (pKerPrivArgs->outputBlockSize == 1) {
      // One-sub-block frame read (mode OFF frames of all channels, stream mode): every row, SE0 its even vectors and
      // SE1 its odd ones, DECDIM fills the lanes past dim_x. A row of one vector is read by both SEs (SE1 would have
      // nothing to read) and the doubled sums are halved.
      uint32_t         vectorsPerRow = (wBlocks + 1) / 2;
      uint32_t         vectorsPerSe  = vectorsPerRow * pKerPrivArgs->numChannels;
      __SE_TEMPLATE_v1 se0Frame      = __gen_SE_TEMPLATE_v1();
      se0Frame.ICNT0                 = eleCount;
      se0Frame.DIM1                  = 2 * eleCount;
      se0Frame.ICNT1                 = vectorsPerRow;
      se0Frame.DIM2                  = pKerPrivArgs->strideInElements;
      se0Frame.ICNT2                 = pKerPrivArgs->numChannels;
      se0Frame.DECDIM1               = __SE_DECDIM_DIM1;
      se0Frame.DECDIM1_WIDTH         = pKerPrivArgs->inputBlockSize;
      se0Frame.FILLVAL               = __SE_FILLVAL_USER;
      se0Frame.DIMFMT                = __SE_DIMFMT_3D;
      se0Frame.ELETYPE               = SE_ELETYPE;
      se0Frame.VECLEN                = SE_VECLEN;
      __SE_TEMPLATE_v1 se1Frame      = se0Frame;
      se1Frame.DECDIM1_WIDTH =
          (wBlocks == 1) ? pKerPrivArgs->inputBlockSize : (pKerPrivArgs->inputBlockSize - eleCount);
      *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE0_FRAME_PARAM_OFFSET) = se0Frame;
      *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE1_FRAME_PARAM_OFFSET) = se1Frame;
      pKerPrivArgs->frameSe1Offset                               = (wBlocks == 1) ? 0 : eleCount;
      pKerPrivArgs->frameScale                                   = (wBlocks == 1) ? 0.5 : 1.0;
      pKerPrivArgs->framePairTrips                               = vectorsPerSe / 2;
      pKerPrivArgs->frameOddTrips                                = vectorsPerSe % 2;
      pKerPrivArgs->frameQuadTrips                               = vectorsPerSe / 4;
      pKerPrivArgs->frameQuadTail                                = vectorsPerSe % 4;
   }

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init_ci<float>(AUDIOLIB_kernelHandle         handle,
                                                                    const AUDIOLIB_bufParams2D_t *bufParamsIn,
                                                                    const AUDIOLIB_bufParams2D_t *bufParamsOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init_ci<double>(AUDIOLIB_kernelHandle         handle,
                                                                     const AUDIOLIB_bufParams2D_t *bufParamsIn,
                                                                     const AUDIOLIB_bufParams2D_t *bufParamsOut);

// Fast square root: x * (1/sqrt(x)) from the 8-bit hardware estimate. x is raised to the smallest normal for the
// estimate, so sqrt(0) = 0 instead of NaN. Each Newton step doubles the correct bits: two give full float precision,
// three full double precision.
static inline float fast_sqrt(float x)
{
   float y = __recip_sqrt(__max(x, std::numeric_limits<float>::min())); // C7x intrinsic for 1/sqrt(x)
   y       = y * (1.5f - (x * 0.5f * y * y));
   y       = y * (1.5f - (x * 0.5f * y * y));
   return x * y;
}

static inline double fast_sqrt(double x)
{
   double y = __recip_sqrt(__max(x, std::numeric_limits<double>::min())); // C7x intrinsic for 1/sqrt(x)
   y        = y * (1.5 - (x * 0.5 * y * y));
   y        = y * (1.5 - (x * 0.5 * y * y));
   y        = y * (1.5 - (x * 0.5 * y * y));
   return x * y;
}

// Template struct to provide hex value for std::numeric_limits<dataType>::lowest()
template <typename dataType> struct LowestHexValue {
   static constexpr uint64_t value = 0;
};

// Specialization for float
template <> struct LowestHexValue<float> {
   static constexpr uint64_t value = 0xFF7FFFFF; // Hex for std::numeric_limits<float>::lowest() (-FLT_MAX)
};

// Specialization for double
template <> struct LowestHexValue<double> {
   static constexpr uint64_t value = 0xFFEFFFFFFFFFFFFF; // Hex for std::numeric_limits<double>::lowest() (-DBL_MAX)
};

// Template struct to provide hex value for std::numeric_limits<dataType>::lowest()
template <typename dataType> struct MaxHexValue {
   static constexpr uint64_t value = 0;
};

// Specialization for float
template <> struct MaxHexValue<float> {
   static constexpr uint64_t value = 0x7F7FFFFF; // Hex for std::numeric_limits<float>::max() (FLT_MAX)
};

// Specialization for double
template <> struct MaxHexValue<double> {
   static constexpr uint64_t value = 0x7FEFFFFFFFFFFFFF; // Hex for std::numeric_limits<double>::max() (DBL_MAX)
};

// Template declaration without definition
template <typename dataType>
inline void extract_max_values(typename c7x::make_full_vector<dataType>::type maxVecA,
                               typename c7x::make_full_vector<dataType>::type maxVecB,
                               typename c7x::make_full_vector<dataType>::type maxVecC,
                               typename c7x::make_full_vector<dataType>::type maxVecD,
                               dataType                                      &maxSubBlockValA,
                               dataType                                      &maxSubBlockValB);

// Specialization for float
template <>
inline void extract_max_values<float>(typename c7x::make_full_vector<float>::type maxVecA,
                                      typename c7x::make_full_vector<float>::type maxVecB,
                                      typename c7x::make_full_vector<float>::type maxVecC,
                                      typename c7x::make_full_vector<float>::type maxVecD,
                                      float                                      &maxSubBlockValA,
                                      float                                      &maxSubBlockValB)
{
   using vec   = typename c7x::make_full_vector<float>::type;
   vec maxVec1 = __max(maxVecA, maxVecC);
   vec maxVec2 = __max(maxVecB, maxVecD);

   maxVec1 = __sort_desc(maxVec1);
   maxVec2 = __sort_desc(maxVec2);

   maxSubBlockValA = __get_vector_element(maxVec1, (uint) 0);
   maxSubBlockValB = __get_vector_element(maxVec2, (uint) 0);
}

// Specialization for double
template <>
inline void extract_max_values<double>(typename c7x::make_full_vector<double>::type maxVecA,
                                       typename c7x::make_full_vector<double>::type maxVecB,
                                       typename c7x::make_full_vector<double>::type maxVecC,
                                       typename c7x::make_full_vector<double>::type maxVecD,
                                       double                                      &maxSubBlockValA,
                                       double                                      &maxSubBlockValB)
{
   // Compute max for maxVecA and maxVecC
   double2 inVecA2 = __max(maxVecA.lo(), maxVecA.hi()); // double2 of maxVecA
   double  inVecA1 = __max(inVecA2.lo(), inVecA2.hi()); // double of maxVecA
   double2 inVecC2 = __max(maxVecC.lo(), maxVecC.hi()); // double2 of maxVecC
   double  inVecC1 = __max(inVecC2.lo(), inVecC2.hi()); // double of maxVecC
   maxSubBlockValA = __max(inVecA1, inVecC1);

   // Compute max for maxVecB and maxVecD
   double2 inVecB2 = __max(maxVecB.lo(), maxVecB.hi()); // double2 of maxVecB
   double  inVecB1 = __max(inVecB2.lo(), inVecB2.hi()); // double of maxVecB
   double2 inVecD2 = __max(maxVecD.lo(), maxVecD.hi()); // double2 of maxVecD
   double  inVecD1 = __max(inVecD2.lo(), inVecD2.hi()); // double of maxVecD
   maxSubBlockValB = __max(inVecB1, inVecD1);
}

// Template declaration without definition
template <typename dataType>
inline void extract_min_values(typename c7x::make_full_vector<dataType>::type minVecA,
                               typename c7x::make_full_vector<dataType>::type minVecB,
                               typename c7x::make_full_vector<dataType>::type minVecC,
                               typename c7x::make_full_vector<dataType>::type minVecD,
                               dataType                                      &minSubBlockValA,
                               dataType                                      &minSubBlockValB);

// Specialization for float
template <>
inline void extract_min_values<float>(typename c7x::make_full_vector<float>::type minVecA,
                                      typename c7x::make_full_vector<float>::type minVecB,
                                      typename c7x::make_full_vector<float>::type minVecC,
                                      typename c7x::make_full_vector<float>::type minVecD,
                                      float                                      &minSubBlockValA,
                                      float                                      &minSubBlockValB)
{
   using vec   = typename c7x::make_full_vector<float>::type;
   vec minVec1 = __min(minVecA, minVecC);
   vec minVec2 = __min(minVecB, minVecD);

   minVec1 = __sort_asc(minVec1);
   minVec2 = __sort_asc(minVec2);

   minSubBlockValA = __get_vector_element(minVec1, (uint) 0);
   minSubBlockValB = __get_vector_element(minVec2, (uint) 0);
}

// Specialization for double
template <>
inline void extract_min_values<double>(typename c7x::make_full_vector<double>::type minVecA,
                                       typename c7x::make_full_vector<double>::type minVecB,
                                       typename c7x::make_full_vector<double>::type minVecC,
                                       typename c7x::make_full_vector<double>::type minVecD,
                                       double                                      &minSubBlockValA,
                                       double                                      &minSubBlockValB)
{
   // Compute min for minVecA and minVecC
   double2 inVecA2 = __min(minVecA.lo(), minVecA.hi()); // double2 of minVecA
   double  inVecA1 = __min(inVecA2.lo(), inVecA2.hi()); // double of minVecA
   double2 inVecC2 = __min(minVecC.lo(), minVecC.hi()); // double2 of minVecC
   double  inVecC1 = __min(inVecC2.lo(), inVecC2.hi()); // double of minVecC
   minSubBlockValA = __min(inVecA1, inVecC1);

   // Compute min for minVecB and minVecD
   double2 inVecB2 = __min(minVecB.lo(), minVecB.hi()); // double2 of minVecB
   double  inVecB1 = __min(inVecB2.lo(), inVecB2.hi()); // double of minVecB
   double2 inVecD2 = __min(minVecD.lo(), minVecD.hi()); // double2 of minVecD
   double  inVecD1 = __min(inVecD2.lo(), inVecD2.hi()); // double of minVecD
   minSubBlockValB = __min(inVecB1, inVecD1);
}

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params =
       *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET + seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params =
       *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET + seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params =
       *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET + seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params =
       *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET + seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset  = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks  = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t wBlocks    = pKerPrivArgs->wBlocksArray[flagIndex];

   // Set ECR registers
   __ECR_SE0_SBND = LowestHexValue<dataType>::value;
   __ECR_SE1_SBND = LowestHexValue<dataType>::value;

   vec      vecInA, vecInB, vecInC, vecInD;
   dataType maxSubBlockValA = 0.0f;
   dataType maxSubBlockValB = 0.0f;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec maxVecA = c7x::strm_eng<0, vec>::get_adv();
      vec maxVecB = c7x::strm_eng<1, vec>::get_adv();
      vec maxVecC = c7x::strm_eng<0, vec>::get_adv();
      vec maxVecD = c7x::strm_eng<1, vec>::get_adv();

#pragma MUST_ITERATE(0, , )
      // ii = 2 cycles per 4 vectors (2 per SE) for float and double, C7504 and C7524 (.asm): the SE floor
      for (uint j = 2; j < wBlocks - tailVectors; j += 2) // here wBlocks = (subBlock Size / eleCount)
      {
         vecInA = c7x::strm_eng<0, vec>::get_adv();
         vecInB = c7x::strm_eng<1, vec>::get_adv();

         maxVecA = __max(vecInA, maxVecA);
         maxVecB = __max(vecInB, maxVecB);

         vecInC = c7x::strm_eng<0, vec>::get_adv();
         vecInD = c7x::strm_eng<1, vec>::get_adv();

         maxVecC = __max(vecInC, maxVecC);
         maxVecD = __max(vecInD, maxVecD);
      }
      // odd vector count per sub-block (all channels, odd channel count): the last vector of each SE, so no SE reads
      // into the next sub-block; tailVectors (0 or 1) is a template parameter, so this loop is removed or unrolled
      for (int32_t t = 0; t < tailVectors; t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         maxVecA   = __max(tailA, maxVecA);
         maxVecB   = __max(tailB, maxVecB);
      }

      extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxSubBlockValA, maxSubBlockValB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, maxSubBlockValA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, maxSubBlockValB);
   }

   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset  = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks  = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t wBlocks    = pKerPrivArgs->wBlocksArray[flagIndex];

   __ECR_SE1_SBND = MaxHexValue<dataType>::value;
   __ECR_SE0_SBND = MaxHexValue<dataType>::value;

   vec      vecInA, vecInB, vecInC, vecInD;
   dataType minSubBlockValA = 0.0f;
   dataType minSubBlockValB = 0.0f;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec minVecA = c7x::strm_eng<0, vec>::get_adv();
      ;
      vec minVecB = c7x::strm_eng<1, vec>::get_adv();
      ;
      vec minVecC = c7x::strm_eng<0, vec>::get_adv();
      ;
      vec minVecD = c7x::strm_eng<1, vec>::get_adv();
      ;

#pragma MUST_ITERATE(0, , )
      // ii = 2 cycles per 4 vectors (2 per SE) for float and double, C7504 and C7524 (.asm): the SE floor
      for (uint j = 2; j < wBlocks - tailVectors; j += 2) // here wBlocks = (subBlock Size / eleCount)
      {
         vecInA = c7x::strm_eng<0, vec>::get_adv();
         vecInB = c7x::strm_eng<1, vec>::get_adv();

         minVecA = __min(vecInA, minVecA);
         minVecB = __min(vecInB, minVecB);

         vecInC = c7x::strm_eng<0, vec>::get_adv();
         vecInD = c7x::strm_eng<1, vec>::get_adv();

         minVecC = __min(vecInC, minVecC);
         minVecD = __min(vecInD, minVecD);
      }
      // odd vector count per sub-block (all channels, odd channel count): the last vector of each SE, so no SE reads
      // into the next sub-block; tailVectors (0 or 1) is a template parameter, so this loop is removed or unrolled
      for (int32_t t = 0; t < tailVectors; t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         minVecA   = __min(tailA, minVecA);
         minVecB   = __min(tailB, minVecB);
      }

      extract_min_values(minVecA, minVecB, minVecC, minVecD, minSubBlockValA, minSubBlockValB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, minSubBlockValA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, minSubBlockValB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<uint64_t>::type bitsVec;

   // |x| as a bitwise AND that clears the sign bit (VANDW runs on .C/.L/.M/.S, VABSSP/VABSDP only on .L/.S), on the
   // vector viewed as 64-bit lanes: the mask is ~(-0.0) in every float or double lane
   bitsVec magnitudeMask = ~c7x::reinterpret<bitsVec>((vec) (-0.0));

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset  = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks  = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t wBlocks    = pKerPrivArgs->wBlocksArray[flagIndex];

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   vec      vecInA, vecInB, vecInC, vecInD;
   dataType maxSubBlockValA = 0.0f;
   dataType maxSubBlockValB = 0.0f;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec maxVecA = c7x::strm_eng<0, vec>::get_adv();
      vec maxVecB = c7x::strm_eng<1, vec>::get_adv();
      vec maxVecC = c7x::strm_eng<0, vec>::get_adv();
      vec maxVecD = c7x::strm_eng<1, vec>::get_adv();

      maxVecA = c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(maxVecA) & magnitudeMask);
      maxVecB = c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(maxVecB) & magnitudeMask);
      maxVecC = c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(maxVecC) & magnitudeMask);
      maxVecD = c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(maxVecD) & magnitudeMask);

#pragma MUST_ITERATE(0, , )
      // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): the SE floor; |x| is an AND on 4
      // units
      for (uint j = 2; j < wBlocks - tailVectors; j += 2) // here wBlocks = (subBlock Size / eleCount)
      {
         vecInA = c7x::strm_eng<0, vec>::get_adv();
         vecInB = c7x::strm_eng<1, vec>::get_adv();

         maxVecA = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(vecInA) & magnitudeMask), maxVecA);
         maxVecB = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(vecInB) & magnitudeMask), maxVecB);

         vecInC = c7x::strm_eng<0, vec>::get_adv();
         vecInD = c7x::strm_eng<1, vec>::get_adv();

         maxVecC = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(vecInC) & magnitudeMask), maxVecC);
         maxVecD = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(vecInD) & magnitudeMask), maxVecD);
      }
      // odd vector count per sub-block (all channels, odd channel count): the last vector of each SE, so no SE reads
      // into the next sub-block; tailVectors (0 or 1) is a template parameter, so this loop is removed or unrolled
      for (int32_t t = 0; t < tailVectors; t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         maxVecA   = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(tailA) & magnitudeMask), maxVecA);
         maxVecB   = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(tailB) & magnitudeMask), maxVecB);
      }

      extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxSubBlockValA, maxSubBlockValB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, maxSubBlockValA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, maxSubBlockValB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset  = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks  = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t vectorsPerSe = pKerPrivArgs->vectorsPerSe[flagIndex];

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

#pragma MUST_ITERATE(0, , )
      // ii = 4 cycles per 8 vectors (4 per SE) for float and double, C7504 and C7524 (.asm): the SE floor. Each SE's
      // 4 vectors go into 2 accumulators through a two-input add, so each add chain spans 8 vectors.
      for (uint j = 2 + tailVectors; j < vectorsPerSe; j += 4) {
         vec inA0 = c7x::strm_eng<0, vec>::get_adv();
         vec inB0 = c7x::strm_eng<1, vec>::get_adv();
         vec inA1 = c7x::strm_eng<0, vec>::get_adv();
         vec inB1 = c7x::strm_eng<1, vec>::get_adv();
         vec inA2 = c7x::strm_eng<0, vec>::get_adv();
         vec inB2 = c7x::strm_eng<1, vec>::get_adv();
         vec inA3 = c7x::strm_eng<0, vec>::get_adv();
         vec inB3 = c7x::strm_eng<1, vec>::get_adv();
         accA += inA0 + inA1;
         accB += inB0 + inB1;
         accC += inA2 + inA3;
         accD += inB2 + inB3;
      }
      // the 0..3 vectors per SE left after the trips (tailVectors, picked in set()), so no SE reads into the next
      // sub-block; both loops have compile-time trip counts and are removed or unrolled
      for (int32_t t = 0; t < (tailVectors / 2); t++) {
         vec tailA0 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB0 = c7x::strm_eng<1, vec>::get_adv();
         vec tailA1 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB1 = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA0;
         accB += tailB0;
         accC += tailA1;
         accD += tailB1;
      }
      for (int32_t t = 0; t < (tailVectors % 2); t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA;
         accB += tailB;
      }

      accA += accC;
      accB += accD;

      // Horizontal add to get the sum of all elements in the vector
      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, sumA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, sumB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<float, 2>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<float, 3>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<double, 2>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_add_exec_ci<double, 3>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset  = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks  = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t vectorsPerSe = pKerPrivArgs->vectorsPerSe[flagIndex];
   // vectors per SE per trip of the sum loop: 4 for float, 2 for double
   const uint32_t vectorsPerTrip = (sizeof(dataType) == sizeof(float)) ? 4U : 2U;

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

      accA = accA * accA;
      accB = accB * accB;
      accC = accC * accC;
      accD = accD * accD;

#pragma MUST_ITERATE(0, , )
      // ii = 4 cycles per 8 vectors (4 per SE) for float, 4 per 4 vectors (2 per SE) for double, C7504 and C7524
      // (.asm): the SE floor (float), VMPYDP on .N2 only (double; a 4-vector trip would only add pipeline fill)
      for (uint j = 2 + tailVectors; j < vectorsPerSe; j += vectorsPerTrip) {
         vec inA0  = c7x::strm_eng<0, vec>::get_adv();
         vec inB0  = c7x::strm_eng<1, vec>::get_adv();
         vec inA1  = c7x::strm_eng<0, vec>::get_adv();
         vec inB1  = c7x::strm_eng<1, vec>::get_adv();
         vec termA = inA0 * inA0;
         vec termB = inB0 * inB0;
         vec termC = inA1 * inA1;
         vec termD = inB1 * inB1;
         // second pair of a float trip (vectorsPerTrip is a compile-time constant: no loop for double)
         for (uint32_t k = 2; k < vectorsPerTrip; k += 2) {
            vec inA2 = c7x::strm_eng<0, vec>::get_adv();
            vec inB2 = c7x::strm_eng<1, vec>::get_adv();
            vec inA3 = c7x::strm_eng<0, vec>::get_adv();
            vec inB3 = c7x::strm_eng<1, vec>::get_adv();
            termA += inA2 * inA2;
            termB += inB2 * inB2;
            termC += inA3 * inA3;
            termD += inB3 * inB3;
         }
         accA += termA;
         accB += termB;
         accC += termC;
         accD += termD;
      }
      // the vectors per SE left after the trips (0..3 float, 0..1 double; tailVectors, picked in set()), so no SE
      // reads into the next sub-block; both loops have compile-time trip counts and are removed or unrolled
      for (int32_t t = 0; t < (tailVectors / 2); t++) {
         vec tailA0 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB0 = c7x::strm_eng<1, vec>::get_adv();
         vec tailA1 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB1 = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA0 * tailA0;
         accB += tailB0 * tailB0;
         accC += tailA1 * tailA1;
         accD += tailB1 * tailB1;
      }
      for (int32_t t = 0; t < (tailVectors % 2); t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA * tailA;
         accB += tailB * tailB;
      }

      accA += accC;
      accB += accD;

      // Horizontal add to get the sum of all elements in the vector
      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, sumA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, sumB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<float, 2>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<float, 3>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset    = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset   = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks    = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t vectorsPerSe = pKerPrivArgs->vectorsPerSe[flagIndex];

   // exact 1/N of the sub-block, computed in init_ci
   dataType recip = (dataType) pKerPrivArgs->invSubBlockSizes[flagIndex];

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0;

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

#pragma MUST_ITERATE(0, , )
      // ii = 4 cycles per 8 vectors (4 per SE) for float and double, C7504 and C7524 (.asm): the SE floor. Each SE's
      // 4 vectors go into 2 accumulators through a two-input add, so each add chain spans 8 vectors.
      for (uint j = 2 + tailVectors; j < vectorsPerSe; j += 4) {
         vec inA0 = c7x::strm_eng<0, vec>::get_adv();
         vec inB0 = c7x::strm_eng<1, vec>::get_adv();
         vec inA1 = c7x::strm_eng<0, vec>::get_adv();
         vec inB1 = c7x::strm_eng<1, vec>::get_adv();
         vec inA2 = c7x::strm_eng<0, vec>::get_adv();
         vec inB2 = c7x::strm_eng<1, vec>::get_adv();
         vec inA3 = c7x::strm_eng<0, vec>::get_adv();
         vec inB3 = c7x::strm_eng<1, vec>::get_adv();
         accA += inA0 + inA1;
         accB += inB0 + inB1;
         accC += inA2 + inA3;
         accD += inB2 + inB3;
      }
      // the 0..3 vectors per SE left after the trips (tailVectors, picked in set()), so no SE reads into the next
      // sub-block; both loops have compile-time trip counts and are removed or unrolled
      for (int32_t t = 0; t < (tailVectors / 2); t++) {
         vec tailA0 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB0 = c7x::strm_eng<1, vec>::get_adv();
         vec tailA1 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB1 = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA0;
         accB += tailB0;
         accC += tailA1;
         accD += tailB1;
      }
      for (int32_t t = 0; t < (tailVectors % 2); t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA;
         accB += tailB;
      }

      accA += accC;
      accB += accD;

      // Horizontal add to get the sum of all elements in the vector
      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);

      dataType meanA = sumA * recip;
      dataType meanB = sumB * recip;

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, meanA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, meanB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<float, 2>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<float, 3>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<double, 2>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_mean_exec_ci<double, 3>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset    = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset   = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks    = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t vectorsPerSe = pKerPrivArgs->vectorsPerSe[flagIndex];
   // vectors per SE per trip of the sum loop: 4 for float, 2 for double
   const uint32_t vectorsPerTrip = (sizeof(dataType) == sizeof(float)) ? 4U : 2U;

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0;
   // exact 1/N of the sub-block, computed in init_ci
   dataType recip = (dataType) pKerPrivArgs->invSubBlockSizes[flagIndex];

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

      // Square the input vectors to calculate energy
      accA = accA * accA;
      accB = accB * accB;
      accC = accC * accC;
      accD = accD * accD;

#pragma MUST_ITERATE(0, , )
      // ii = 4 cycles per 8 vectors (4 per SE) for float, 4 per 4 vectors (2 per SE) for double, C7504 and C7524
      // (.asm): the SE floor (float), VMPYDP on .N2 only (double; a 4-vector trip would only add pipeline fill)
      for (uint j = 2 + tailVectors; j < vectorsPerSe; j += vectorsPerTrip) {
         vec inA0  = c7x::strm_eng<0, vec>::get_adv();
         vec inB0  = c7x::strm_eng<1, vec>::get_adv();
         vec inA1  = c7x::strm_eng<0, vec>::get_adv();
         vec inB1  = c7x::strm_eng<1, vec>::get_adv();
         vec termA = inA0 * inA0;
         vec termB = inB0 * inB0;
         vec termC = inA1 * inA1;
         vec termD = inB1 * inB1;
         // second pair of a float trip (vectorsPerTrip is a compile-time constant: no loop for double)
         for (uint32_t k = 2; k < vectorsPerTrip; k += 2) {
            vec inA2 = c7x::strm_eng<0, vec>::get_adv();
            vec inB2 = c7x::strm_eng<1, vec>::get_adv();
            vec inA3 = c7x::strm_eng<0, vec>::get_adv();
            vec inB3 = c7x::strm_eng<1, vec>::get_adv();
            termA += inA2 * inA2;
            termB += inB2 * inB2;
            termC += inA3 * inA3;
            termD += inB3 * inB3;
         }
         accA += termA;
         accB += termB;
         accC += termC;
         accD += termD;
      }
      // the vectors per SE left after the trips (0..3 float, 0..1 double; tailVectors, picked in set()), so no SE
      // reads into the next sub-block; both loops have compile-time trip counts and are removed or unrolled
      for (int32_t t = 0; t < (tailVectors / 2); t++) {
         vec tailA0 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB0 = c7x::strm_eng<1, vec>::get_adv();
         vec tailA1 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB1 = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA0 * tailA0;
         accB += tailB0 * tailB0;
         accC += tailA1 * tailA1;
         accD += tailB1 * tailB1;
      }
      for (int32_t t = 0; t < (tailVectors % 2); t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA * tailA;
         accB += tailB * tailB;
      }

      accA += accC;
      accB += accD;

      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);

      dataType avgEnergyA = sumA * recip;
      dataType avgEnergyB = sumB * recip;

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, avgEnergyA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, avgEnergyB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<float, 2>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<float, 3>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset    = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset   = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks    = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t vectorsPerSe = pKerPrivArgs->vectorsPerSe[flagIndex];
   // vectors per SE per trip of the sum loop: 4 for float, 2 for double
   const uint32_t vectorsPerTrip = (sizeof(dataType) == sizeof(float)) ? 4U : 2U;

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0;
   // exact 1/N of the sub-block, computed in init_ci
   dataType recip = (dataType) pKerPrivArgs->invSubBlockSizes[flagIndex];

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

      accA = accA * accA;
      accB = accB * accB;
      accC = accC * accC;
      accD = accD * accD;

#pragma MUST_ITERATE(0, , )
      // ii = 4 cycles per 8 vectors (4 per SE) for float, 4 per 4 vectors (2 per SE) for double, C7504 and C7524
      // (.asm): the SE floor (float), VMPYDP on .N2 only (double; a 4-vector trip would only add pipeline fill)
      for (uint j = 2 + tailVectors; j < vectorsPerSe; j += vectorsPerTrip) {
         vec inA0  = c7x::strm_eng<0, vec>::get_adv();
         vec inB0  = c7x::strm_eng<1, vec>::get_adv();
         vec inA1  = c7x::strm_eng<0, vec>::get_adv();
         vec inB1  = c7x::strm_eng<1, vec>::get_adv();
         vec termA = inA0 * inA0;
         vec termB = inB0 * inB0;
         vec termC = inA1 * inA1;
         vec termD = inB1 * inB1;
         // second pair of a float trip (vectorsPerTrip is a compile-time constant: no loop for double)
         for (uint32_t k = 2; k < vectorsPerTrip; k += 2) {
            vec inA2 = c7x::strm_eng<0, vec>::get_adv();
            vec inB2 = c7x::strm_eng<1, vec>::get_adv();
            vec inA3 = c7x::strm_eng<0, vec>::get_adv();
            vec inB3 = c7x::strm_eng<1, vec>::get_adv();
            termA += inA2 * inA2;
            termB += inB2 * inB2;
            termC += inA3 * inA3;
            termD += inB3 * inB3;
         }
         accA += termA;
         accB += termB;
         accC += termC;
         accD += termD;
      }
      // the vectors per SE left after the trips (0..3 float, 0..1 double; tailVectors, picked in set()), so no SE
      // reads into the next sub-block; both loops have compile-time trip counts and are removed or unrolled
      for (int32_t t = 0; t < (tailVectors / 2); t++) {
         vec tailA0 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB0 = c7x::strm_eng<1, vec>::get_adv();
         vec tailA1 = c7x::strm_eng<0, vec>::get_adv();
         vec tailB1 = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA0 * tailA0;
         accB += tailB0 * tailB0;
         accC += tailA1 * tailA1;
         accD += tailB1 * tailB1;
      }
      for (int32_t t = 0; t < (tailVectors % 2); t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA * tailA;
         accB += tailB * tailB;
      }

      accA += accC;
      accB += accD;

      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);

      dataType meanA = sumA * recip;
      dataType meanB = sumB * recip;

      dataType rmsA = fast_sqrt(meanA);
      dataType rmsB = fast_sqrt(meanB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, rmsA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, rmsB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<float, 2>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<float, 3>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_rms_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stdDev_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset    = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset   = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks    = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t wBlocks      = pKerPrivArgs->wBlocksArray[flagIndex];

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0, sumSqrA = 0, sumSqrB = 0;
   // exact 1/N of the sub-block, computed in init_ci
   dataType recip = (dataType) pKerPrivArgs->invSubBlockSizes[flagIndex];

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

      vec accSqrA = accA * accA;
      vec accSqrB = accB * accB;
      vec accSqrC = accC * accC;
      vec accSqrD = accD * accD;

#pragma MUST_ITERATE(0, , )
      // ii = 3 cycles per 4 vectors for float, 4 for double, C7504 and C7524 (.asm): add chain (float), VMPYDP on .N2
      // (double)
      for (uint j = 2; j < wBlocks - tailVectors; j += 2) // here wBlocks = (subBlock Size / eleCount)
      {
         vec vecInA = c7x::strm_eng<0, vec>::get_adv();
         vec vecInB = c7x::strm_eng<1, vec>::get_adv();
         vec vecInC = c7x::strm_eng<0, vec>::get_adv();
         vec vecInD = c7x::strm_eng<1, vec>::get_adv();

         accA += vecInA;
         accB += vecInB;
         accC += vecInC;
         accD += vecInD;

         accSqrA += vecInA * vecInA;
         accSqrB += vecInB * vecInB;
         accSqrC += vecInC * vecInC;
         accSqrD += vecInD * vecInD;
      }
      // odd vector count per sub-block (all channels, odd channel count): the last vector of each SE, so no SE reads
      // into the next sub-block; tailVectors (0 or 1) is a template parameter, so this loop is removed or unrolled
      for (int32_t t = 0; t < tailVectors; t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA;
         accB += tailB;
         accSqrA += tailA * tailA;
         accSqrB += tailB * tailB;
      }

      accA += accC;
      accB += accD;
      accSqrA += accSqrC;
      accSqrB += accSqrD;

      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);
      c7x_horizontal_add((accSqrA), &sumSqrA);
      c7x_horizontal_add((accSqrB), &sumSqrB);

      // Calculate average energy and mean
      dataType avgEnergyA = sumSqrA * recip;
      dataType avgEnergyB = sumSqrB * recip;

      dataType meanA = sumA * recip;
      dataType meanB = sumB * recip;

      // calculate variance
      dataType varianceA = __max(avgEnergyA - (meanA * meanA), (dataType) 0); // rounding can go below 0
      dataType varianceB = __max(avgEnergyB - (meanB * meanB), (dataType) 0); // rounding can go below 0

      // calculate standard deviation
      dataType stdDevA = fast_sqrt(varianceA);
      dataType stdDevB = fast_sqrt(varianceB);

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, stdDevA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, stdDevB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_stdDev_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                              *pBlock       = pKerPrivArgs->bufPblock;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;

   uint16_t seTemplateOffset = (flagIndex == 1) ? 0 : SE_PER_CHANNEL_PARAM_BLOCKS * SE_PARAM_SIZE;
   // Load parameters from pBlock using flagIndex to adjust offset (1 for per-channel, 0 for full-channel)
   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa0Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);
   __SA_TEMPLATE_v1 sa1Params = *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PER_CHANNEL_STATS_PARAM_OFFSET +
                                                       seTemplateOffset);

   // Load parameters from pKerPrivArgs using flagPerChanStats as index
   uint32_t pInOffset    = pKerPrivArgs->pInOffsets[flagIndex];
   uint32_t pOutOffset   = pKerPrivArgs->pOutOffsets[flagIndex];
   uint32_t numBlocks    = pKerPrivArgs->numBlocks[flagIndex];
   uint32_t wBlocks      = pKerPrivArgs->wBlocksArray[flagIndex];

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;

   dataType sumA = 0, sumB = 0, sumSqrA = 0, sumSqrB = 0;
   // exact 1/N of the sub-block, computed in init_ci
   dataType recip = (dataType) pKerPrivArgs->invSubBlockSizes[flagIndex];

   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pInOffset, se1Params);
   __SA0_OPEN(sa0Params);
   __SA1_OPEN(sa1Params);
#pragma MUST_ITERATE(1, , )
   for (uint i = 0; i < numBlocks; i++) {
      vec accA = c7x::strm_eng<0, vec>::get_adv();
      vec accB = c7x::strm_eng<1, vec>::get_adv();
      vec accC = c7x::strm_eng<0, vec>::get_adv();
      vec accD = c7x::strm_eng<1, vec>::get_adv();

      vec accSqrA = accA * accA;
      vec accSqrB = accB * accB;
      vec accSqrC = accC * accC;
      vec accSqrD = accD * accD;

#pragma MUST_ITERATE(0, , )
      // ii = 3 cycles per 4 vectors for float, 4 for double, C7504 and C7524 (.asm): add chain (float), VMPYDP on .N2
      // (double)
      for (uint j = 2; j < wBlocks - tailVectors; j += 2) // here wBlocks = (subBlock Size / eleCount)
      {
         vec vecInA = c7x::strm_eng<0, vec>::get_adv();
         vec vecInB = c7x::strm_eng<1, vec>::get_adv();
         vec vecInC = c7x::strm_eng<0, vec>::get_adv();
         vec vecInD = c7x::strm_eng<1, vec>::get_adv();

         accA += vecInA;
         accB += vecInB;
         accC += vecInC;
         accD += vecInD;

         accSqrA += vecInA * vecInA;
         accSqrB += vecInB * vecInB;
         accSqrC += vecInC * vecInC;
         accSqrD += vecInD * vecInD;
      }
      // odd vector count per sub-block (all channels, odd channel count): the last vector of each SE, so no SE reads
      // into the next sub-block; tailVectors (0 or 1) is a template parameter, so this loop is removed or unrolled
      for (int32_t t = 0; t < tailVectors; t++) {
         vec tailA = c7x::strm_eng<0, vec>::get_adv();
         vec tailB = c7x::strm_eng<1, vec>::get_adv();
         accA += tailA;
         accB += tailB;
         accSqrA += tailA * tailA;
         accSqrB += tailB * tailB;
      }

      accA += accC;
      accB += accD;
      accSqrA += accSqrC;
      accSqrB += accSqrD;

      // Horizontal add to get the sum of all elements in the vector
      c7x_horizontal_add((accA), &sumA);
      c7x_horizontal_add((accB), &sumB);
      c7x_horizontal_add((accSqrA), &sumSqrA);
      c7x_horizontal_add((accSqrB), &sumSqrB);

      // calculate average energy
      dataType avgEnergyA = sumSqrA * recip;
      dataType avgEnergyB = sumSqrB * recip;

      // Calculate mean
      dataType meanA = sumA * recip;
      dataType meanB = sumB * recip;

      // Calculate variance
      dataType varianceA = __max(avgEnergyA - (meanA * meanA), (dataType) 0); // rounding can go below 0
      dataType varianceB = __max(avgEnergyB - (meanB * meanB), (dataType) 0); // rounding can go below 0

      __vpred   vpred = c7x::strm_agen<0, dataType>::get_vpred();
      dataType *addr  = c7x::strm_agen<0, dataType>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, varianceA);

      vpred = c7x::strm_agen<1, dataType>::get_vpred();
      addr  = c7x::strm_agen<1, dataType>::get_adv(pOutLocal + pOutOffset);
      __vstore_pred(vpred, addr, varianceB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA0_CLOSE();
   __SA1_CLOSE();

   return status;
}
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_ci<float, 0>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_ci<float, 1>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_ci<double, 0>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_exec_ci<double, 1>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);

/******************************************************************************************************************/
/* Mode OFF, all channels, one sub-block per frame (subBlockSize = dim_x)                                         */
/*                                                                                                                */
/* The frame is one stream, SE0 the even and SE1 the odd vectors of every row (the frame read of init_ci), so     */
/* both SEs carry half of the samples instead of SE1 re-reading the whole frame. Only the order in which the sums */
/* are added changes; each statistic is finished with the same arithmetic as the per-sub-block functions above   */
/* (the exact 1/N of the sample count, fast_sqrt, the clamp of avgEnergy - mean * mean).                         */
/******************************************************************************************************************/

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = LowestHexValue<dataType>::value;
   __ECR_SE1_SBND = LowestHexValue<dataType>::value;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec maxVecA = (vec) (std::numeric_limits<dataType>::lowest());
   vec maxVecB = maxVecA;
   vec maxVecC = maxVecA;
   vec maxVecD = maxVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): the SE floor of 2 vectors per cycle
   for (uint32_t i = 0; i < pairTrips; i++) {
      maxVecA = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecA);
      maxVecB = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecB);
      maxVecC = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecC);
      maxVecD = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      maxVecA = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecA);
      maxVecB = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType maxAC, maxBD;
   extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxAC, maxBD);
   pOutLocal[0] = __max(maxAC, maxBD);

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = MaxHexValue<dataType>::value;
   __ECR_SE1_SBND = MaxHexValue<dataType>::value;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec minVecA = (vec) (std::numeric_limits<dataType>::max());
   vec minVecB = minVecA;
   vec minVecC = minVecA;
   vec minVecD = minVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): the SE floor of 2 vectors per cycle
   for (uint32_t i = 0; i < pairTrips; i++) {
      minVecA = __min(c7x::strm_eng<0, vec>::get_adv(), minVecA);
      minVecB = __min(c7x::strm_eng<1, vec>::get_adv(), minVecB);
      minVecC = __min(c7x::strm_eng<0, vec>::get_adv(), minVecC);
      minVecD = __min(c7x::strm_eng<1, vec>::get_adv(), minVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      minVecA = __min(c7x::strm_eng<0, vec>::get_adv(), minVecA);
      minVecB = __min(c7x::strm_eng<1, vec>::get_adv(), minVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType minAC, minBD;
   extract_min_values(minVecA, minVecB, minVecC, minVecD, minAC, minBD);
   pOutLocal[0] = __min(minAC, minBD);

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<uint64_t>::type bitsVec;

   // |x| as a bitwise AND that clears the sign bit (VANDW runs on .C/.L/.M/.S, VABSSP/VABSDP only on .L/.S), on the
   // vector viewed as 64-bit lanes: the mask is ~(-0.0) in every float or double lane
   bitsVec magnitudeMask = ~c7x::reinterpret<bitsVec>((vec) (-0.0));

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec maxVecA = (vec) 0;
   vec maxVecB = maxVecA;
   vec maxVecC = maxVecA;
   vec maxVecD = maxVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): 4 AND + 4 max on .C/.L/.M/.S
   for (uint32_t i = 0; i < pairTrips; i++) {
      maxVecA = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<0, vec>::get_adv()) & magnitudeMask), maxVecA);
      maxVecB = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<1, vec>::get_adv()) & magnitudeMask), maxVecB);
      maxVecC = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<0, vec>::get_adv()) & magnitudeMask), maxVecC);
      maxVecD = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<1, vec>::get_adv()) & magnitudeMask), maxVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      maxVecA = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<0, vec>::get_adv()) & magnitudeMask), maxVecA);
      maxVecB = __max(
          c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(c7x::strm_eng<1, vec>::get_adv()) & magnitudeMask), maxVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType maxAC, maxBD;
   extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxAC, maxBD);
   pOutLocal[0] = __max(maxAC, maxBD);

   return status;
}

// sum (statistic = AUDIOLIB_STAT_SUM) or mean (AUDIOLIB_STAT_MEAN) of a one-sub-block frame of all channels
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t quadTrips           = pKerPrivArgs->frameQuadTrips;
   uint32_t quadTail            = pKerPrivArgs->frameQuadTail;
   dataType recip               = (dataType) pKerPrivArgs->invSubBlockSizes[0]; // exact 1/N from init_ci

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec accA = (vec) 0;
   vec accB = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 4 cycles per 8 vectors for float and double, C7504 and C7524 (.asm): the SE floor; one accumulator per SE
   // takes a 4-vector tree per trip
   for (uint32_t i = 0; i < quadTrips; i++) {
      vec inA0 = c7x::strm_eng<0, vec>::get_adv();
      vec inB0 = c7x::strm_eng<1, vec>::get_adv();
      vec inA1 = c7x::strm_eng<0, vec>::get_adv();
      vec inB1 = c7x::strm_eng<1, vec>::get_adv();
      vec inA2 = c7x::strm_eng<0, vec>::get_adv();
      vec inB2 = c7x::strm_eng<1, vec>::get_adv();
      vec inA3 = c7x::strm_eng<0, vec>::get_adv();
      vec inB3 = c7x::strm_eng<1, vec>::get_adv();
      accA += (inA0 + inA1) + (inA2 + inA3);
      accB += (inB0 + inB1) + (inB2 + inB3);
   }
#pragma MUST_ITERATE(0, 3, )
   for (uint32_t i = 0; i < quadTail; i++) {
      accA += c7x::strm_eng<0, vec>::get_adv();
      accB += c7x::strm_eng<1, vec>::get_adv();
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType sum;
   c7x_horizontal_add(accA + accB, &sum);
   sum = sum * (dataType) pKerPrivArgs->frameScale;
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0] = (statistic == AUDIOLIB_STAT_SUM) ? sum : (sum * recip);

   return status;
}

// sum of squares (AUDIOLIB_STAT_SUM_SQUARES), average energy (AUDIOLIB_STAT_AVG_ENERGY) or rms (AUDIOLIB_STAT_RMS)
// of a one-sub-block frame of all channels
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t quadTrips           = pKerPrivArgs->frameQuadTrips;
   uint32_t quadTail            = pKerPrivArgs->frameQuadTail;
   dataType recip               = (dataType) pKerPrivArgs->invSubBlockSizes[0]; // exact 1/N from init_ci

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec accA = (vec) 0;
   vec accB = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 4 cycles per 8 vectors for float (VMPYSP on .M/.N), 8 for double (VMPYDP on .N only), C7504 and C7524
   for (uint32_t i = 0; i < quadTrips; i++) {
      vec inA0 = c7x::strm_eng<0, vec>::get_adv();
      vec inB0 = c7x::strm_eng<1, vec>::get_adv();
      vec inA1 = c7x::strm_eng<0, vec>::get_adv();
      vec inB1 = c7x::strm_eng<1, vec>::get_adv();
      vec inA2 = c7x::strm_eng<0, vec>::get_adv();
      vec inB2 = c7x::strm_eng<1, vec>::get_adv();
      vec inA3 = c7x::strm_eng<0, vec>::get_adv();
      vec inB3 = c7x::strm_eng<1, vec>::get_adv();
      accA += ((inA0 * inA0) + (inA1 * inA1)) + ((inA2 * inA2) + (inA3 * inA3));
      accB += ((inB0 * inB0) + (inB1 * inB1)) + ((inB2 * inB2) + (inB3 * inB3));
   }
#pragma MUST_ITERATE(0, 3, )
   for (uint32_t i = 0; i < quadTail; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      accA += inA * inA;
      accB += inB * inB;
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType sumSquares;
   c7x_horizontal_add(accA + accB, &sumSquares);
   sumSquares         = sumSquares * (dataType) pKerPrivArgs->frameScale;
   dataType avgEnergy = sumSquares * recip;
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0] = (statistic == AUDIOLIB_STAT_SUM_SQUARES)  ? sumSquares
                  : (statistic == AUDIOLIB_STAT_AVG_ENERGY) ? avgEnergy
                                                            : fast_sqrt(avgEnergy);

   return status;
}

// variance (AUDIOLIB_STAT_VARIANCE) or standard deviation (AUDIOLIB_STAT_STDDEV) of a one-sub-block frame of all
// channels: avgEnergy - mean * mean, clamped at 0, as the per-sub-block functions
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_frame_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;
   dataType recip               = (dataType) pKerPrivArgs->invSubBlockSizes[0]; // exact 1/N from init_ci

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec sumA = (vec) 0;
   vec sumB = (vec) 0;
   vec sumC = (vec) 0;
   vec sumD = (vec) 0;
   vec sqA  = (vec) 0;
   vec sqB  = (vec) 0;
   vec sqC  = (vec) 0;
   vec sqD  = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 3 cycles per 4 vectors for float, 4 for double, C7504 and C7524 (.asm), as the per-sub-block function
   for (uint32_t i = 0; i < pairTrips; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      vec inC = c7x::strm_eng<0, vec>::get_adv();
      vec inD = c7x::strm_eng<1, vec>::get_adv();
      sumA += inA;
      sumB += inB;
      sumC += inC;
      sumD += inD;
      sqA += inA * inA;
      sqB += inB * inB;
      sqC += inC * inC;
      sqD += inD * inD;
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      sumA += inA;
      sumB += inB;
      sqA += inA * inA;
      sqB += inB * inB;
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType sum, sumSquares;
   c7x_horizontal_add((sumA + sumC) + (sumB + sumD), &sum);
   c7x_horizontal_add((sqA + sqC) + (sqB + sqD), &sumSquares);
   dataType scale     = (dataType) pKerPrivArgs->frameScale;
   dataType avgEnergy = (sumSquares * scale) * recip;
   dataType mean      = (sum * scale) * recip;
   dataType variance  = __max(avgEnergy - (mean * mean), (dataType) 0); // rounding can go below 0
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0] = (statistic == AUDIOLIB_STAT_VARIANCE) ? variance : fast_sqrt(variance);

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_frame_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_frame_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_frame_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_frame_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_frame_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_frame_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci<float, AUDIOLIB_STAT_MEAN>(AUDIOLIB_kernelHandle handle,
                                                                         void *restrict pIn,
                                                                         void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci<float, AUDIOLIB_STAT_SUM>(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci<double, AUDIOLIB_STAT_MEAN>(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci<double, AUDIOLIB_STAT_SUM>(AUDIOLIB_kernelHandle handle,
                                                                         void *restrict pIn,
                                                                         void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<float, AUDIOLIB_STAT_SUM_SQUARES>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<float, AUDIOLIB_STAT_AVG_ENERGY>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<float, AUDIOLIB_STAT_RMS>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<double, AUDIOLIB_STAT_SUM_SQUARES>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<double, AUDIOLIB_STAT_AVG_ENERGY>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci<double, AUDIOLIB_STAT_RMS>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<float, AUDIOLIB_STAT_VARIANCE>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<float, AUDIOLIB_STAT_STDDEV>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<double, AUDIOLIB_STAT_VARIANCE>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_frame_exec_ci<double, AUDIOLIB_STAT_STDDEV>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);

/******************************************************************************************************************/
/* Stream mode (streamMode ON): one running statistic of all channels since init/set                             */
/*                                                                                                                */
/* The frame is one stream: SE0 reads the even and SE1 the odd vectors of every row, so no channel is reduced on  */
/* its own. Lanes past dim_x are SE fill: the identity of the statistic (variance: the shift K, so the shifted    */
/* lanes are exactly 0). A row of one vector is read by both SEs and the doubled sums are halved by frameScale,   */
/* which is exact. The merge into the float64 state is straight-line scalar code.                                 */
/******************************************************************************************************************/

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   // SE fill: -inf, so a lane past dim_x never wins against any input, including -inf
   __ECR_SE0_SBND = (sizeof(dataType) == sizeof(float)) ? 0xFF800000ULL : 0xFFF0000000000000ULL;
   __ECR_SE1_SBND = (sizeof(dataType) == sizeof(float)) ? 0xFF800000ULL : 0xFFF0000000000000ULL;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec maxVecA = (vec) (-std::numeric_limits<dataType>::infinity());
   vec maxVecB = maxVecA;
   vec maxVecC = maxVecA;
   vec maxVecD = maxVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): the SE floor of 2 vectors per cycle
   for (uint32_t i = 0; i < pairTrips; i++) {
      maxVecA = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecA);
      maxVecB = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecB);
      maxVecC = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecC);
      maxVecD = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      maxVecA = __max(c7x::strm_eng<0, vec>::get_adv(), maxVecA);
      maxVecB = __max(c7x::strm_eng<1, vec>::get_adv(), maxVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType maxAC, maxBD;
   extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxAC, maxBD);
   double value              = __max(pKerPrivArgs->streamValue, (double) __max(maxAC, maxBD));
   pKerPrivArgs->streamValue = value;
   pOutLocal[0]              = (dataType) value;
   pKerPrivArgs->streamCount = pKerPrivArgs->streamCount + (double) pKerPrivArgs->subBlockSizes[0];

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   // SE fill: +inf, so a lane past dim_x never wins against any input, including +inf
   __ECR_SE0_SBND = (sizeof(dataType) == sizeof(float)) ? 0x7F800000ULL : 0x7FF0000000000000ULL;
   __ECR_SE1_SBND = (sizeof(dataType) == sizeof(float)) ? 0x7F800000ULL : 0x7FF0000000000000ULL;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   vec minVecA = (vec) (std::numeric_limits<dataType>::infinity());
   vec minVecB = minVecA;
   vec minVecC = minVecA;
   vec minVecD = minVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): the SE floor of 2 vectors per cycle
   for (uint32_t i = 0; i < pairTrips; i++) {
      minVecA = __min(c7x::strm_eng<0, vec>::get_adv(), minVecA);
      minVecB = __min(c7x::strm_eng<1, vec>::get_adv(), minVecB);
      minVecC = __min(c7x::strm_eng<0, vec>::get_adv(), minVecC);
      minVecD = __min(c7x::strm_eng<1, vec>::get_adv(), minVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      minVecA = __min(c7x::strm_eng<0, vec>::get_adv(), minVecA);
      minVecB = __min(c7x::strm_eng<1, vec>::get_adv(), minVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType minAC, minBD;
   extract_min_values(minVecA, minVecB, minVecC, minVecD, minAC, minBD);
   double value              = __min(pKerPrivArgs->streamValue, (double) __min(minAC, minBD));
   pKerPrivArgs->streamValue = value;
   pOutLocal[0]              = (dataType) value;
   pKerPrivArgs->streamCount = pKerPrivArgs->streamCount + (double) pKerPrivArgs->subBlockSizes[0];

   return status;
}

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<uint64_t>::type bitsVec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   // |x| as a bitwise AND that clears the sign bit (VANDW runs on .C/.L/.M/.S, VABSSP/VABSDP only on .L/.S), on the
   // vector viewed as 64-bit lanes: the mask is ~(-0.0) in every float or double lane
   bitsVec magnitudeMask = ~c7x::reinterpret<bitsVec>((vec) (-0.0));
   vec     maxVecA       = (vec) 0;
   vec     maxVecB       = maxVecA;
   vec     maxVecC       = maxVecA;
   vec     maxVecD       = maxVecA;
#pragma MUST_ITERATE(0, , )
   // ii = 2 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): 4 AND + 4 max on .C/.L/.M/.S
   for (uint32_t i = 0; i < pairTrips; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      vec inC = c7x::strm_eng<0, vec>::get_adv();
      vec inD = c7x::strm_eng<1, vec>::get_adv();
      maxVecA = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inA) & magnitudeMask), maxVecA);
      maxVecB = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inB) & magnitudeMask), maxVecB);
      maxVecC = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inC) & magnitudeMask), maxVecC);
      maxVecD = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inD) & magnitudeMask), maxVecD);
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      maxVecA = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inA) & magnitudeMask), maxVecA);
      maxVecB = __max(c7x::reinterpret<vec>(c7x::reinterpret<bitsVec>(inB) & magnitudeMask), maxVecB);
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType maxAC, maxBD;
   extract_max_values(maxVecA, maxVecB, maxVecC, maxVecD, maxAC, maxBD);
   double value              = __max(pKerPrivArgs->streamValue, (double) __max(maxAC, maxBD));
   pKerPrivArgs->streamValue = value;
   pOutLocal[0]              = (dataType) value;
   pKerPrivArgs->streamCount = pKerPrivArgs->streamCount + (double) pKerPrivArgs->subBlockSizes[0];

   return status;
}

// sum (statistic = AUDIOLIB_STAT_SUM) or mean (AUDIOLIB_STAT_MEAN), one running state
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t quadTrips           = pKerPrivArgs->frameQuadTrips;
   uint32_t quadTail            = pKerPrivArgs->frameQuadTail;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   // 1 / (samples so far): the 8-bit hardware estimate refined by Newton steps, 16 -> 32 -> 52 bits; a float
   // output needs two, a double three (a compile-time choice)
   double count     = pKerPrivArgs->streamCount + (double) pKerPrivArgs->subBlockSizes[0];
   double invCount1 = __recip(count);
   invCount1        = invCount1 * (2.0 - (count * invCount1));
   double invCount2 = invCount1 * (2.0 - (count * invCount1));
   double invCount3 = invCount2 * (2.0 - (count * invCount2));
   double invCount  = (sizeof(dataType) == sizeof(double)) ? invCount3 : invCount2;

   // one accumulator per SE: each trip adds a tree of 4 vectors, so the loop-carried add (latency 3) is one per trip
   vec accA = (vec) 0;
   vec accB = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 4 cycles per 8 vectors for float and double, C7504 and C7524 (.asm): the SE floor
   for (uint32_t i = 0; i < quadTrips; i++) {
      vec inA0 = c7x::strm_eng<0, vec>::get_adv();
      vec inB0 = c7x::strm_eng<1, vec>::get_adv();
      vec inA1 = c7x::strm_eng<0, vec>::get_adv();
      vec inB1 = c7x::strm_eng<1, vec>::get_adv();
      vec inA2 = c7x::strm_eng<0, vec>::get_adv();
      vec inB2 = c7x::strm_eng<1, vec>::get_adv();
      vec inA3 = c7x::strm_eng<0, vec>::get_adv();
      vec inB3 = c7x::strm_eng<1, vec>::get_adv();
      accA += (inA0 + inA1) + (inA2 + inA3);
      accB += (inB0 + inB1) + (inB2 + inB3);
   }
#pragma MUST_ITERATE(0, 3, )
   for (uint32_t i = 0; i < quadTail; i++) {
      accA += c7x::strm_eng<0, vec>::get_adv();
      accB += c7x::strm_eng<1, vec>::get_adv();
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType frameSum;
   c7x_horizontal_add(accA + accB, &frameSum);
   double sum                = pKerPrivArgs->streamValue + ((double) frameSum * pKerPrivArgs->frameScale);
   pKerPrivArgs->streamValue = sum;
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0]              = (dataType) ((statistic == AUDIOLIB_STAT_SUM) ? sum : (sum * invCount));
   pKerPrivArgs->streamCount = count;

   return status;
}

// sum of squares (AUDIOLIB_STAT_SUM_SQUARES), average energy (AUDIOLIB_STAT_AVG_ENERGY) or rms (AUDIOLIB_STAT_RMS),
// one running state
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t quadTrips           = pKerPrivArgs->frameQuadTrips;
   uint32_t quadTail            = pKerPrivArgs->frameQuadTail;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   __ECR_SE0_SBND = 0;
   __ECR_SE1_SBND = 0;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   // 1 / (samples so far), as in the add family
   double count     = pKerPrivArgs->streamCount + (double) pKerPrivArgs->subBlockSizes[0];
   double invCount1 = __recip(count);
   invCount1        = invCount1 * (2.0 - (count * invCount1));
   double invCount2 = invCount1 * (2.0 - (count * invCount1));
   double invCount3 = invCount2 * (2.0 - (count * invCount2));
   double invCount  = (sizeof(dataType) == sizeof(double)) ? invCount3 : invCount2;

   vec accA = (vec) 0;
   vec accB = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 4 cycles per 8 vectors for float (.M/.N multiplies), 8 for double (VMPYDP on .N only), C7504 and C7524
   for (uint32_t i = 0; i < quadTrips; i++) {
      vec inA0 = c7x::strm_eng<0, vec>::get_adv();
      vec inB0 = c7x::strm_eng<1, vec>::get_adv();
      vec inA1 = c7x::strm_eng<0, vec>::get_adv();
      vec inB1 = c7x::strm_eng<1, vec>::get_adv();
      vec inA2 = c7x::strm_eng<0, vec>::get_adv();
      vec inB2 = c7x::strm_eng<1, vec>::get_adv();
      vec inA3 = c7x::strm_eng<0, vec>::get_adv();
      vec inB3 = c7x::strm_eng<1, vec>::get_adv();
      accA += ((inA0 * inA0) + (inA1 * inA1)) + ((inA2 * inA2) + (inA3 * inA3));
      accB += ((inB0 * inB0) + (inB1 * inB1)) + ((inB2 * inB2) + (inB3 * inB3));
   }
#pragma MUST_ITERATE(0, 3, )
   for (uint32_t i = 0; i < quadTail; i++) {
      vec inA = c7x::strm_eng<0, vec>::get_adv();
      vec inB = c7x::strm_eng<1, vec>::get_adv();
      accA += inA * inA;
      accB += inB * inB;
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType frameSquares;
   c7x_horizontal_add(accA + accB, &frameSquares);
   double sumSquares         = pKerPrivArgs->streamValue + ((double) frameSquares * pKerPrivArgs->frameScale);
   pKerPrivArgs->streamValue = sumSquares;
   dataType avgEnergy        = (dataType) (sumSquares * invCount);
   // sqrt(x) = x / sqrt(x) in the output type, with the zero guard and two (float) or three (double) Newton steps
   dataType safe = __max(avgEnergy, std::numeric_limits<dataType>::min());
   dataType rsq  = __recip_sqrt(safe);
   rsq           = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   rsq           = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   // a third step only for a double output (8 -> 16 -> 32 -> 64 bits; a compile-time choice)
   dataType rsqThirdStep = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   rsq                   = (sizeof(dataType) == sizeof(double)) ? rsqThirdStep : rsq;
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0]              = (statistic == AUDIOLIB_STAT_SUM_SQUARES)  ? (dataType) sumSquares
                               : (statistic == AUDIOLIB_STAT_AVG_ENERGY) ? avgEnergy
                                                                         : (avgEnergy * rsq);
   pKerPrivArgs->streamCount = count;

   return status;
}

// variance (AUDIOLIB_STAT_VARIANCE) or standard deviation (AUDIOLIB_STAT_STDDEV), one running state: the frame's
// sums are taken about K = the first sample of channel 0, which is also the SE fill, so a filled lane adds 0
template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_stream_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   typedef typename c7x::make_full_vector<uint64_t>::type bitsVec;

   AUDIOLIB_STATUS                       status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;

   dataType *restrict pInLocal  = (dataType *) pIn;
   dataType *restrict pOutLocal = (dataType *) pOut;
   uint32_t pairTrips           = pKerPrivArgs->framePairTrips;
   uint32_t oddTrips            = pKerPrivArgs->frameOddTrips;
   double   frameCount          = (double) pKerPrivArgs->subBlockSizes[0];
   double   invFrameCount       = pKerPrivArgs->invSubBlockSizes[0];
   double   countBefore         = pKerPrivArgs->streamCount;
   double   count               = countBefore + frameCount;

   __SE_TEMPLATE_v1 se0Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE0_FRAME_PARAM_OFFSET);
   __SE_TEMPLATE_v1 se1Params = *(__SE_TEMPLATE_v1 *) (pKerPrivArgs->bufPblock + SE_SE1_FRAME_PARAM_OFFSET);

   // the fill value is K: the bits of lane 0 of the broadcast, masked to one element
   dataType shift     = pInLocal[0];
   vec      shiftVec  = (vec) shift;
   uint64_t shiftBits = __get_vector_element(c7x::reinterpret<bitsVec>(shiftVec), 0) &
                        ((sizeof(dataType) == sizeof(double)) ? ~0ULL : 0xFFFFFFFFULL);
   __ECR_SE0_SBND = shiftBits;
   __ECR_SE1_SBND = shiftBits;
   __SE0_OPEN(pInLocal, se0Params);
   __SE1_OPEN(pInLocal + pKerPrivArgs->frameSe1Offset, se1Params);

   // merge weights of this call: 1 / n from the 8-bit estimate refined by two (float) or three (double) Newton steps
   double invCount1   = __recip(count);
   invCount1          = invCount1 * (2.0 - (count * invCount1));
   double invCount2   = invCount1 * (2.0 - (count * invCount1));
   double invCount3   = invCount2 * (2.0 - (count * invCount2));
   double invCount    = (sizeof(dataType) == sizeof(double)) ? invCount3 : invCount2;
   double frameWeight = frameCount * invCount;     // nb / n
   double crossWeight = countBefore * frameWeight; // na * nb / n

   vec sumA = (vec) 0;
   vec sumB = (vec) 0;
   vec sumC = (vec) 0;
   vec sumD = (vec) 0;
   vec sqA  = (vec) 0;
   vec sqB  = (vec) 0;
   vec sqC  = (vec) 0;
   vec sqD  = (vec) 0;
#pragma MUST_ITERATE(0, , )
   // ii = 4 cycles per 4 vectors for float and double, C7504 and C7524 (.asm): 12 subtract/add on the 3 .C/.L/.S
   // units, the floor of this loop (no fused multiply-add)
   for (uint32_t i = 0; i < pairTrips; i++) {
      vec dA = c7x::strm_eng<0, vec>::get_adv() - shiftVec;
      vec dB = c7x::strm_eng<1, vec>::get_adv() - shiftVec;
      vec dC = c7x::strm_eng<0, vec>::get_adv() - shiftVec;
      vec dD = c7x::strm_eng<1, vec>::get_adv() - shiftVec;
      sumA += dA;
      sumB += dB;
      sumC += dC;
      sumD += dD;
      sqA += dA * dA;
      sqB += dB * dB;
      sqC += dC * dC;
      sqD += dD * dD;
   }
#pragma MUST_ITERATE(0, 1, )
   for (uint32_t i = 0; i < oddTrips; i++) {
      vec dA = c7x::strm_eng<0, vec>::get_adv() - shiftVec;
      vec dB = c7x::strm_eng<1, vec>::get_adv() - shiftVec;
      sumA += dA;
      sumB += dB;
      sqA += dA * dA;
      sqB += dB * dB;
   }
   __SE0_CLOSE();
   __SE1_CLOSE();

   dataType s1, s2;
   c7x_horizontal_add((sumA + sumC) + (sumB + sumD), &s1);
   c7x_horizontal_add((sqA + sqC) + (sqB + sqD), &s2);
   double frameSum     = (double) s1 * pKerPrivArgs->frameScale;
   double frameSquares = (double) s2 * pKerPrivArgs->frameScale;
   double frameMean    = (double) shift + (frameSum * invFrameCount);
   double frameM2      = __max(frameSquares - (frameSum * frameSum * invFrameCount), 0.0); // rounding can go below 0
   double delta        = frameMean - pKerPrivArgs->streamValue;
   double mean         = pKerPrivArgs->streamValue + (delta * frameWeight);
   double m2           = pKerPrivArgs->streamM2 + frameM2 + (delta * delta * crossWeight);
   pKerPrivArgs->streamValue = mean;
   pKerPrivArgs->streamM2    = m2;
   dataType variance         = (dataType) (m2 * invCount);
   // sqrt in the output type, with the zero guard and two (float) or three (double) Newton steps
   dataType safe = __max(variance, std::numeric_limits<dataType>::min());
   dataType rsq  = __recip_sqrt(safe);
   rsq           = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   rsq           = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   // a third step only for a double output (8 -> 16 -> 32 -> 64 bits; a compile-time choice)
   dataType rsqThirdStep = rsq * ((dataType) 1.5 - ((dataType) 0.5 * safe * rsq * rsq));
   rsq                   = (sizeof(dataType) == sizeof(double)) ? rsqThirdStep : rsq;
   // statistic is a template parameter: the compiler keeps only the selected expression (no branch, no select)
   pOutLocal[0]              = (statistic == AUDIOLIB_STAT_VARIANCE) ? variance : (variance * rsq);
   pKerPrivArgs->streamCount = count;

   return status;
}

template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_stream_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_max_stream_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_stream_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                               void *restrict pIn,
                                                                               void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_min_stream_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_stream_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);
template AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_stream_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci<float, AUDIOLIB_STAT_MEAN>(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci<float, AUDIOLIB_STAT_SUM>(AUDIOLIB_kernelHandle handle,
                                                                         void *restrict pIn,
                                                                         void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci<double, AUDIOLIB_STAT_MEAN>(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci<double, AUDIOLIB_STAT_SUM>(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<float, AUDIOLIB_STAT_SUM_SQUARES>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<float, AUDIOLIB_STAT_AVG_ENERGY>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<float, AUDIOLIB_STAT_RMS>(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<double, AUDIOLIB_STAT_SUM_SQUARES>(AUDIOLIB_kernelHandle handle,
                                                                                     void *restrict pIn,
                                                                                     void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<double, AUDIOLIB_STAT_AVG_ENERGY>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci<double, AUDIOLIB_STAT_RMS>(AUDIOLIB_kernelHandle handle,
                                                                             void *restrict pIn,
                                                                             void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<float, AUDIOLIB_STAT_VARIANCE>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<float, AUDIOLIB_STAT_STDDEV>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<double, AUDIOLIB_STAT_VARIANCE>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pOut);
template AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_stream_exec_ci<double, AUDIOLIB_STAT_STDDEV>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pOut);

void AUDIOLIB_subBlockStatistics_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles)
{
   AUDIOLIB_subBlockStatistics_PrivArgs *pKerPrivArgs = (AUDIOLIB_subBlockStatistics_PrivArgs *) handle;
   uint8_t                               statistic    = pKerPrivArgs->statisticsType;
   uint8_t                               flagIndex    = pKerPrivArgs->flagPerChanStats;
   uint32_t                              isDouble     = (pKerPrivArgs->dataType == AUDIOLIB_FLOAT64) ? 1U : 0U;

   // variance, stdDev and the double square sums take 2 cycles per vector pair, the others the streaming-engine floor
   uint64_t cyclesPerVectorPair = AUDIOLIB_SUBBLOCKSTATISTICS_CYCLES_PER_VECTOR_PAIR;
   if ((statistic == AUDIOLIB_STAT_VARIANCE) || (statistic == AUDIOLIB_STAT_STDDEV) ||
       ((isDouble == 1U) && ((statistic == AUDIOLIB_STAT_SUM_SQUARES) || (statistic == AUDIOLIB_STAT_AVG_ENERGY) ||
                             (statistic == AUDIOLIB_STAT_RMS)))) {
      cyclesPerVectorPair = AUDIOLIB_SUBBLOCKSTATISTICS_SLOW_CYCLES_PER_VECTOR_PAIR;
   }

   // cycles to finish the results of a pair of sub-blocks, or of a frame beyond the call overhead
   uint64_t subBlockPairCycles = AUDIOLIB_SUBBLOCKSTATISTICS_EXTREME_CYCLES_PER_SUB_BLOCK_PAIR;
   uint64_t frameCycles        = 0;
   if ((statistic == AUDIOLIB_STAT_SUM) || (statistic == AUDIOLIB_STAT_MEAN) ||
       (statistic == AUDIOLIB_STAT_SUM_SQUARES)) {
      subBlockPairCycles = AUDIOLIB_SUBBLOCKSTATISTICS_SUM_CYCLES_PER_SUB_BLOCK_PAIR;
      frameCycles        = AUDIOLIB_SUBBLOCKSTATISTICS_SUM_FRAME_CYCLES;
   }
   else if ((statistic == AUDIOLIB_STAT_AVG_ENERGY) || (statistic == AUDIOLIB_STAT_VARIANCE)) {
      subBlockPairCycles = AUDIOLIB_SUBBLOCKSTATISTICS_DIVIDE_CYCLES_PER_SUB_BLOCK_PAIR;
      frameCycles        = AUDIOLIB_SUBBLOCKSTATISTICS_DIVIDE_FRAME_CYCLES;
   }
   else if ((statistic == AUDIOLIB_STAT_RMS) || (statistic == AUDIOLIB_STAT_STDDEV)) {
      subBlockPairCycles = AUDIOLIB_SUBBLOCKSTATISTICS_SQRT_CYCLES_PER_SUB_BLOCK_PAIR;
      frameCycles        = AUDIOLIB_SUBBLOCKSTATISTICS_SQRT_FRAME_CYCLES;
   }
   else {
      /* max, min, maxAbs: the defaults above */
   }

   if ((pKerPrivArgs->streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) ||
       ((pKerPrivArgs->flagPerChanStats == 0) && (pKerPrivArgs->outputBlockSize == 1))) {
      // the frame read: one vector pair per trip of the 2-vector-per-SE loops and one more for the odd trip
      uint64_t vectorPairs = (2U * (uint64_t) pKerPrivArgs->framePairTrips) + pKerPrivArgs->frameOddTrips;
      *archCycles          = vectorPairs * cyclesPerVectorPair;
      *estCycles           = *archCycles + AUDIOLIB_SUBBLOCKSTATISTICS_FRAME_CALL_OVERHEAD_CYCLES + frameCycles;
      if (pKerPrivArgs->streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
         *estCycles += AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_MERGE_CYCLES;
      }
   }
   else {
      // per sub-block: each SE reads one sub-block of a pair
      uint64_t numBlocks   = pKerPrivArgs->numBlocks[flagIndex];
      uint64_t vectorPairs = numBlocks * pKerPrivArgs->vectorsPerSe[flagIndex];
      *archCycles          = (vectorPairs * cyclesPerVectorPair) + (numBlocks * subBlockPairCycles);
      *estCycles           = *archCycles + AUDIOLIB_SUBBLOCKSTATISTICS_SUB_BLOCK_CALL_OVERHEAD_CYCLES;
   }
}
