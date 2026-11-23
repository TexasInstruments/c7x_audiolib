// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_frameStatistics.h"

/*!
 * @brief Macro to define the size of bufPblock array of
 *        @ref AUDIOLIB_frameStatistics_PrivArgs structure.
 *
 */
#define AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_PBLOCK_SIZE (6 * SE_PARAM_SIZE)
#define SE_PARAM_BASE (0x0000)
/* Streams of the only pass (up to 8 channels) or of the passes of 8 rows into the handle (more channels) */
#define SE_SE0_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SE1_PARAM_OFFSET (SE_SE0_PARAM_OFFSET + SE_PARAM_SIZE)
/* Streams of the last pass of more than 8 channels (rows dim_y - 8 to dim_y - 1) */
#define SE_SE0_LAST_PARAM_OFFSET (SE_SE1_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE1_LAST_PARAM_OFFSET (SE_SE0_LAST_PARAM_OFFSET + SE_PARAM_SIZE)
/* Output and index stores (dim_x elements) */
#define SE_SA0_PARAM_OFFSET (SE_SE1_LAST_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PARAM_OFFSET (SE_SA0_PARAM_OFFSET + SE_PARAM_SIZE)

/** @brief Most channels one pass combines (4 rows from each streaming engine) */
#define AUDIOLIB_FRAMESTATISTICS_ROWS_PER_PASS (8)

/** @brief Accumulator rows kept in the handle for more than 8 channels (value or S1, index or S2, x0) */
#define AUDIOLIB_FRAMESTATISTICS_SCRATCH_ROWS (3)

/** @brief Alignment of the accumulator rows inside the handle, in bytes */
#define AUDIOLIB_FRAMESTATISTICS_SCRATCH_ALIGN_BYTES (64U)

/** @brief Channel ranges of the exec functions: up to 2, 4 or 8 channels in one pass, or over 8 channels in passes of
 *         8 rows into the handle */
#define AUDIOLIB_FRAMESTATISTICS_UP_TO_2_CHANNELS (0)
#define AUDIOLIB_FRAMESTATISTICS_UP_TO_4_CHANNELS (1)
#define AUDIOLIB_FRAMESTATISTICS_UP_TO_8_CHANNELS (2)
#define AUDIOLIB_FRAMESTATISTICS_OVER_8_CHANNELS (3)

/* Cycle model (perfEst) of one exec call, numTiles = ceil(B / eleCount) tiles of B samples per channel (eleCount 8
 * float, 4 double), r rows per streaming engine and tile (1, 2 or 4 up to 8 channels, 4 per pass of 8 rows beyond):
 *    numTiles * r * cycles per tile row (+ numTiles * square-root cycles per tile for rms and stdDev)
 *    + call overhead (+ square-root call overhead) + numFullPasses * PASS_OVERHEAD_CYCLES
 * The cycles per tile row are the streaming-engine floor of the compiled .asm (CGT 6.2.1, C7504 and C7524 identical);
 * the other terms are a least-squares fit to the Loki warm cycles of the 356 test cases on both SoCs: mean error
 * 9.9 %, 99 % of the cases within 25 %, worst -31 % (blocks of one to three tiles, where the call overhead dominates).
 */

/** @brief Cycles per tile row of max, min, maxAbs, minAbs without the index, sum and mean (.asm ii) */
#define AUDIOLIB_FRAMESTATISTICS_CYCLES_PER_TILE_ROW (1)
/** @brief Cycles per tile row of the extremes with the index and of the square sums and variance family (.asm ii) */
#define AUDIOLIB_FRAMESTATISTICS_SLOW_CYCLES_PER_TILE_ROW (2)
/** @brief Cycles per tile of the square root of rms and stdDev, float (Loki fit) */
#define AUDIOLIB_FRAMESTATISTICS_SP_SQRT_CYCLES_PER_TILE (3)
/** @brief Cycles per tile of the square root of rms and stdDev, double (Loki fit) */
#define AUDIOLIB_FRAMESTATISTICS_DP_SQRT_CYCLES_PER_TILE (13)
/** @brief Cycles per call outside the loops (Loki fit) */
#define AUDIOLIB_FRAMESTATISTICS_CALL_OVERHEAD_CYCLES (76)
/** @brief Cycles per call outside the loops added by the square root of rms and stdDev (Loki fit) */
#define AUDIOLIB_FRAMESTATISTICS_SQRT_CALL_OVERHEAD_CYCLES (58)
/** @brief Cycles per pass of 8 rows into the handle, beyond its loop (Loki fit) */
#define AUDIOLIB_FRAMESTATISTICS_PASS_OVERHEAD_CYCLES (34)

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of the exec variants of @ref AUDIOLIB_frameStatistics.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_frameStatistics_exec)(AUDIOLIB_kernelHandle handle,
                                                             void *restrict pIn,
                                                             void *restrict pOut,
                                                             void *restrict pIndex);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_frameStatistics_init.
 *
 * @details This function determines the pass structure and the configuration of the streaming engines and address
 *          generators, and saves them in the handle, so that the exec variants only load them.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType> AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init_ci(AUDIOLIB_kernelHandle handle);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op, @ref AUDIOLIB_frameStatistics_type) without the index output,
 * up to 2 channels in one pass (one row from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op, @ref AUDIOLIB_frameStatistics_type) without the index output,
 * up to 4 channels in one pass (two rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op, @ref AUDIOLIB_frameStatistics_type) without the index output,
 * up to 8 channels in one pass (four rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op, @ref AUDIOLIB_frameStatistics_type) without the index output,
 * more than 8 channels: passes of 8 rows into the accumulator rows of the handle, then a last pass of rows dim_y - 8 to
 * dim_y - 1 that writes the output. The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMax_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pOut,
                                                                      void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op) with the int32_t index output, up to 2 channels in one pass
 * (one row from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op) with the int32_t index output, up to 4 channels in one pass
 * (two rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op) with the int32_t index output, up to 8 channels in one pass
 * (four rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex);

/*!
 *  @brief C7x exec of MAX, MIN, MAX_ABS or MIN_ABS (op) with the int32_t index output, more than 8 channels: passes of
 * 8 rows into the accumulator rows of the handle, then a last pass of rows dim_y - 8 to dim_y - 1 that writes the
 * output. The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t op>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_minMaxIndex_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                           void *restrict pIn,
                                                                           void *restrict pOut,
                                                                           void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM and MEAN (the sum times outputScale), up to 2 channels in one pass (one row from each
 * streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM and MEAN (the sum times outputScale), up to 4 channels in one pass (two rows from each
 * streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM and MEAN (the sum times outputScale), up to 8 channels in one pass (four rows from each
 * streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM and MEAN (the sum times outputScale), more than 8 channels: passes of 8 rows into the
 * accumulator rows of the handle, then a last pass of rows dim_y - 8 to dim_y - 1 that writes the output. The
 * declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sum_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pOut,
                                                                   void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM_SQUARES and AVG_ENERGY (withSqrt 0) or RMS (withSqrt 1), up to 2 channels in one pass (one
 * row from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM_SQUARES and AVG_ENERGY (withSqrt 0) or RMS (withSqrt 1), up to 4 channels in one pass (two
 * rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM_SQUARES and AVG_ENERGY (withSqrt 0) or RMS (withSqrt 1), up to 8 channels in one pass (four
 * rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex);

/*!
 *  @brief C7x exec of SUM_SQUARES and AVG_ENERGY (withSqrt 0) or RMS (withSqrt 1), more than 8 channels: passes of 8
 * rows into the accumulator rows of the handle, then a last pass of rows dim_y - 8 to dim_y - 1 that writes the output.
 * The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_sumSquares_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pOut,
                                                                          void *restrict pIndex);

/*!
 *  @brief C7x exec of VARIANCE (withSqrt 0) or STDDEV (withSqrt 1), from sums shifted by channel 0, up to 2 channels in
 * one pass (one row from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo2Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex);

/*!
 *  @brief C7x exec of VARIANCE (withSqrt 0) or STDDEV (withSqrt 1), from sums shifted by channel 0, up to 4 channels in
 * one pass (two rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo4Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex);

/*!
 *  @brief C7x exec of VARIANCE (withSqrt 0) or STDDEV (withSqrt 1), from sums shifted by channel 0, up to 8 channels in
 * one pass (four rows from each streaming engine). The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_upTo8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex);

/*!
 *  @brief C7x exec of VARIANCE (withSqrt 0) or STDDEV (withSqrt 1), from sums shifted by channel 0, more than 8
 * channels: passes of 8 rows into the accumulator rows of the handle, then a last pass of rows dim_y - 8 to dim_y - 1
 * that writes the output. The declaration conforms to
 *         @ref AUDIOLIB_frameStatistics_exec.
 */
template <typename dataType, int32_t withSqrt>
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_variance_over8Channels_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pOut,
                                                                        void *restrict pIndex);

/*!
 *  @brief This function is the main execution function for the NATC implementation of the kernel. The function
 * declaration conforms to the declaration of @ref AUDIOLIB_frameStatistics_exec.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the src buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *  @param [out] pIndex      : Pointer to buffer holding the index output
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType>
extern AUDIOLIB_STATUS AUDIOLIB_frameStatistics_exec_cn(AUDIOLIB_kernelHandle handle,
                                                        void *restrict pIn,
                                                        void *restrict pOut,
                                                        void *restrict pIndex);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Function pointer to the exec variant of the statistic, chosen by
    *         @ref AUDIOLIB_frameStatistics_init and @ref AUDIOLIB_frameStatistics_set */
   pFxnAUDIOLIB_frameStatistics_exec execute;
   uint32_t                          dataType;         /**< Input and output data type */
   int32_t                           numChannels;      /**< Number of channels (dim_y of the input) */
   int32_t                           blockSize;        /**< Samples per channel (dim_x of the input) */
   int32_t                           strideInElements; /**< Stride between channels of the input, in elements */
   int32_t                           numTiles;         /**< Tiles (vectors of samples) per channel */
   int32_t  passVariant;     /**< Pass structure: up to 2, 4 or 8 channels in one pass, or passes of 8 rows */
   int32_t  numFullPasses;   /**< Passes of 8 rows before the last pass (more than 8 channels) */
   int32_t  numRepeatedRows; /**< Rows of the only or the last pass read twice; they are masked out of the sums */
   int32_t  se1Offset;       /**< Start of the streaming engine 1 rows in the one-pass variants, in elements */
   int32_t  lastPassOffset;  /**< Start of the last pass (row dim_y - 8) for more than 8 channels, in elements */
   double   recipChannels;   /**< 1 / numChannels, computed exactly */
   uint64_t absMask;         /**< Every bit of a lane but the sign bit (|x| of the abs statistics) */
   double   outputScale;     /**< Factor on the sums at the output: 1 / numChannels for mean, rms, avgEnergy, else 1 */
   uint8_t *pScratch;        /**< Accumulator rows for more than 8 channels (64-byte aligned, inside the handle) */
   int32_t  scratchRowBytes; /**< Bytes of one accumulator row */
   AUDIOLIB_frameStatistics_InitArgs initArgs; /**< Structure holding initialization parameters  */
   AUDIOLIB_frameStatistics_SetArgs  setArgs;  /**< Structure holding the last-set runtime parameters */
   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_PBLOCK_SIZE]; /**< Array to hold SE/SA template */
} AUDIOLIB_frameStatistics_PrivArgs;

#endif /* AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_PRIV_H_ */
