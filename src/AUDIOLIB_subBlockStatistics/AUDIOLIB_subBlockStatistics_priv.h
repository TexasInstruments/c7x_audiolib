// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_subBlockStatistics.h"

/**
 * @brief Defines the size of the parameter block buffer.
 * @details This buffer holds pre-calculated hardware configurations for the
 * C7x Streaming Engine (SE) and Stream Address Generator (SA)
 */

#define AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_PBLOCK_SIZE (6 * SE_PARAM_SIZE + 4 * SA_PARAM_SIZE)

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_subBlockStatistics_exec_ci
 *         and @ref AUDIOLIB_subBlockStatistics_exec_cn.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_subBlockStatistics_exec)(AUDIOLIB_kernelHandle handle,
                                                                void *restrict pIn,
                                                                void *restrict pOut);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_subBlockStatistics_init.
 *
 * @details This function determines the configuration for the streaming engine
 *          and MMA hardware resources based on the function call parameters,
 *          and the configuration is saved in bufPBlock array. In the kernel
 *          call sequence, @ref AUDIOLIB_subBlockStatistics_exec_ci would be
 *          called later independently by the application. When
 *          @ref AUDIOLIB_subBlockStatistics_exec_ci runs, it merely retrieves
 *          the configuration from the bufPBlock and uses it to set up the
 *          hardware resources. This arrangement is so that
 *          @ref AUDIOLIB_subBlockStatistics_exec_ci does not lose cycles
 *          to determine the hardware configuration.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of input buffer
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of ouput buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init_ci(AUDIOLIB_kernelHandle         handle,
                                                    const AUDIOLIB_bufParams2D_t *bufParamsIn,
                                                    const AUDIOLIB_bufParams2D_t *bufParamsOut);

/**
 * @defgroup AUDIOLIB_subBlockStatistics_ci C7x Optimized Execution Functions
 * @{
 */

/**
 * @brief      C7x-optimized execution functions for various statistical operations.
 *
 * @details    These functions perform high-performance statistical calculations
 * using C7x vector instructions. Each function corresponds to a
 * specific `statisticsType` and is selected at runtime via the
 * `execute` function pointer.
 *
 * @param[in]  handle      Active handle to the kernel.
 * @param[in]  pIn         Pointer to the input buffer.
 * @param[out] pOut        Pointer to the output buffer where the calculated
 * statistics are stored.
 *
 * @return     Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stdDev_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_avgEnergy_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t tailVectors>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/**
 * @defgroup AUDIOLIB_subBlockStatistics_cn Natural C Execution Functions
 * @{
 */
/**
 * @brief      Natural C reference implementations for various statistical operations.
 *
 * @details    These functions each implement a specific statistical operation
 *
 * @param[in]  handle      Active handle to the kernel.
 * @param[in]  pIn         Pointer to buffer holding the input buffer.
 * @param[out] pOut        Pointer to buffer holding the output buffer.
 *
 * @return     Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_mean_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_rms_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stdDev_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_variance_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_avgEnergy_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/**
 * @brief C7x functions of mode OFF for all channels with one sub-block per frame (subBlockSize = dim_x).
 *
 * @details The frame is one stream, SE0 the even and SE1 the odd vectors of every row (the per-sub-block read would let
 * SE1 re-read the whole frame). Each statistic is finished as in the per-sub-block functions; only the
 * order of the additions differs.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_maxAbs_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_sqrAdd_frame_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_frame_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut);

/**
 * @brief C7x stream-mode (streamMode ON) execution functions: one running statistic of all channels.
 *
 * @details The whole frame is one stream: SE0 reads the even and SE1 the odd vectors of every row (both SEs read
 * every row when a row is one vector, and the doubled sums are halved, which is exact), into one set of vector
 * accumulators. One horizontal reduction and one scalar float64 merge follow. @c statistic selects the output of a
 * family at compile time (sum or mean; sumSquares, avgEnergy or rms; variance or stdDev).
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_max_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_min_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_maxAbs_stream_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_add_stream_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_sqrAdd_stream_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pOut);

template <typename dataType, int32_t statistic>
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_variance_stream_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pOut);

/**
 * @brief Natural C stream-mode execution function (streamMode ON), all ten statistics.
 *
 * @details Merges the whole frame (all channels) into the running state of the handle (streamCount, streamValue,
 * streamM2) and writes the running statistic, one value. Block sums are taken in float64; variance and stdDev use the
 * shifted-sum Chan merge documented in AUDIOLIB_subBlockStatistics.h.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_stream_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/* Cycle model (perfEst) of one exec call:
 *    per sub-block (mode OFF): vector pairs * cycles per vector pair + numBlocks * cycles per sub-block pair
 *                              + AUDIOLIB_SUBBLOCKSTATISTICS_SUB_BLOCK_CALL_OVERHEAD_CYCLES
 *    one-sub-block frame of all channels (mode OFF) and stream mode: vector pairs * cycles per vector pair
 *                              + cycles to finish the frame + AUDIOLIB_SUBBLOCKSTATISTICS_FRAME_CALL_OVERHEAD_CYCLES
 *                              (+ AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_MERGE_CYCLES in stream mode)
 * A vector pair is one vector from each streaming engine. The cycles per vector pair are the streaming-engine floor of
 * the compiled .asm (C7504 and C7524 equal); the other terms are a least-squares fit to the Loki warm cycles of the 281
 * test cases on both SoCs: mean error 8.0 %, 96 % of the cases within 25 %, worst +38 %. */

/** @brief Cycles per vector pair of max, min, maxAbs, sum, mean and of the float square sums (.asm ii) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_CYCLES_PER_VECTOR_PAIR (1)
/** @brief Cycles per vector pair of variance, stdDev and of the double square sums (.asm ii) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SLOW_CYCLES_PER_VECTOR_PAIR (2)
/** @brief Cycles per pair of sub-blocks outside the vector loop: max, min, maxAbs (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_EXTREME_CYCLES_PER_SUB_BLOCK_PAIR (24)
/** @brief Cycles per pair of sub-blocks outside the vector loop: sum, mean, sumSquares (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SUM_CYCLES_PER_SUB_BLOCK_PAIR (36)
/** @brief Cycles per pair of sub-blocks outside the vector loop: avgEnergy, variance (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_DIVIDE_CYCLES_PER_SUB_BLOCK_PAIR (46)
/** @brief Cycles per pair of sub-blocks outside the vector loop: rms, stdDev (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SQRT_CYCLES_PER_SUB_BLOCK_PAIR (94)
/** @brief Cycles per call of the per-sub-block functions outside their loops (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SUB_BLOCK_CALL_OVERHEAD_CYCLES (50)
/** @brief Cycles to finish a frame beyond the call overhead: sum, mean, sumSquares (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SUM_FRAME_CYCLES (25)
/** @brief Cycles to finish a frame beyond the call overhead: avgEnergy, variance (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_DIVIDE_FRAME_CYCLES (36)
/** @brief Cycles to finish a frame beyond the call overhead: rms, stdDev (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_SQRT_FRAME_CYCLES (92)
/** @brief Cycles per call of the frame and stream functions outside their loops, max, min, maxAbs (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_FRAME_CALL_OVERHEAD_CYCLES (55)
/** @brief Cycles per stream-mode call to merge the frame into the running statistic (Loki fit) */
#define AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_MERGE_CYCLES (41)

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Function pointer to point to the right execution variant between
    *         @ref AUDIOLIB_subBlockStatistics_exec_cn and
    *         @ref AUDIOLIB_subBlockStatistics_exec_ci.                        */
   pFxnAUDIOLIB_subBlockStatistics_exec execute;
   uint32_t                             inputBlockSize;  /**< Samples per channel*/
   uint32_t                             outputBlockSize; /**< Samples per channel*/
   uint32_t                             subBlockSize;    /**< Samples per subblock per channel*/
   uint32_t                             numChannels;     /**< Number of Input Channels*/
   uint8_t                              statisticsType;  /**
                                                          * @brief Selects the statistic to compute for each sub-block.
                                                          * @details The valid options are defined in the
                                                          * ::AUDIOLIB_StatisticsType enum.
                                                          */
   uint32_t strideInElements;                            /**< Stride in Y dimension for input*/
   uint32_t strideOutElements;                           /**< Stride in Y dimension for output*/
   uint8_t  flagPerChanStats;                            /**< Selects channel processing mode: 0 for all-channel
                                                             statistics (single-channel output), 1 for per-channel statistics
                                                             (multi-channel output).*/
   uint32_t pInOffsets[2];                               /**
                                                          * @brief Pre-calculated offsets for the input data pointer.
                                                          * @details Index `[0]` is for all-channel mode, index `[1]` is for per-channel mode.
                                                          */
   uint32_t pOutOffsets[2];                              /**
                                                          * @brief Pre-calculated offsets for the output data pointer.
                                                          * @details Index `[0]` is for all-channel mode, index `[1]` is for per-channel mode.
                                                          */
   uint32_t numBlocks[2];                                /**
                                                          * @brief Pre-calculated loop counter for the number of blocks.
                                                          * @details Index `[0]` is for all-channel mode, index `[1]` is for per-channel mode.
                                                          */
   uint32_t wBlocksArray[2];                             /**
                                                          * @brief Pre-calculated processing width in vector-sized chunks.
                                                          * @details Index `[0]` is for all-channel mode, index `[1]` is for per-channel mode.
                                                          */
   double   invSubBlockSizes[2]; /**< Exact 1 / subBlockSizes[k], computed in init; same indexing */
   uint32_t vectorsPerSe[2];     /**< Vectors each SE delivers per sub-block (same indexing as wBlocksArray) */
   uint32_t subBlockSizes[2];                            /**
                                                          * @brief Pre-calculated number of samples per sub-block calculation.
                                                          * @details Index `[0]` is for all-channel mode, index `[1]` is for per-channel mode.
                                                          */
   uint32_t                             dataType;        /**< Data type of the input and output buffers */
   AUDIOLIB_subBlockStatistics_InitArgs initArgs;        /**< Structure holding initialization parameters  */
   AUDIOLIB_subBlockStatistics_SetArgs  setArgs;         /**< Structure to hold the set parameters*/
   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_PBLOCK_SIZE];
   /* the one-sub-block frame read (outputBlockSize = 1): SE0 the even and SE1 the odd vectors of every row, as one
      stream; used by the frame functions (mode OFF, all channels) and by stream mode */
   uint32_t frameSe1Offset; /**< Element offset of SE1: one vector, or 0 when a row is one vector (both SEs then read
                                 every row and the sums are doubled) */
   uint32_t framePairTrips; /**< Vectors per SE / 2: trips of the 2-vector-per-SE loops */
   uint32_t frameOddTrips;  /**< Vectors per SE % 2 */
   uint32_t frameQuadTrips; /**< Vectors per SE / 4: trips of the 4-vector-per-SE loops */
   uint32_t frameQuadTail;  /**< Vectors per SE % 4 */
   double   frameScale;     /**< 0.5 when both SEs read every row (halves the doubled sums exactly), else 1 */
   uint8_t  streamMode;     /**< Build-time mode from the init args, see @ref AUDIOLIB_subBlockStatistics_StreamMode */
   /* stream mode (streamMode ON): the running statistic of all channels since init/set */
   double streamCount; /**< Samples merged since init/set: dim_x * numChannels per call */
   double streamValue; /**< The extreme (max, min, maxAbs), the sum (sum, mean), the sum of squares (sumSquares,
                            avgEnergy, rms) or the mean (variance, stdDev) */
   double streamM2;    /**< Sum of squared deviations from the mean (variance, stdDev only) */
} AUDIOLIB_subBlockStatistics_PrivArgs;

#endif /* AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_PRIV_H_ */
