// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_H_
#define AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_subBlockStatistics AUDIOLIB_subBlockStatistics
 * @brief Statistics of the sub-blocks of a multichannel frame, or one running statistic over all frames
 *
 * @details
 * The input is a 2D frame: `dim_y` channels (rows) of `dim_x` samples (columns). Each exec call computes the
 * statistic selected by `statisticsType` (max, min, maxAbs, mean, rms, stdDev, variance, avgEnergy, sum, sumSquares)
 * in one of three ways, fixed by `streamMode` (init) and `flagPerChanStats` / `subBlockSize`:
 *
 * | streamMode | flagPerChanStats | subBlockSize | Output of one exec call | Exec variant |
 * |---|---|---|---|---|
 * | 0 (OFF) | 1 (per channel) | divides `dim_x` | `dim_y` rows of `dim_x / subBlockSize` values | `*_exec_ci` |
 * | 0 (OFF) | 0 (all channels) | divides `dim_x`, below it | 1 row of `dim_x / subBlockSize` values | `*_exec_ci` |
 * | 0 (OFF) | 0 (all channels) | `dim_x` | 1 value: this frame | `*_frame_exec_ci` |
 * | 1 (ON) | 0 (all channels) | `dim_x` (required) | 1 value: every frame since init/set | `*_stream_exec_ci` |
 *
 * The exec variant is internal and chosen by set(); `*` stands for `AUDIOLIB_subBlockStatistics_<statistic>`, for
 * example `AUDIOLIB_subBlockStatistics_max_frame_exec_ci`.
 *
 * With one channel, flagPerChanStats is forced to 1 (the results are the same). In stream mode, flagPerChanStats = 1
 * with two or more channels is rejected by set().
 *
 * - **Per sub-block** (first two rows): each sub-block of `subBlockSize` samples gives one value, per channel or over
 *   all channels. Every call is independent.
 *
 * @image html AUDIOLIB_subBlockStatistics_subBlocks.svg "streamMode = 0: one statistic per sub-block" width=1000px
 *
 * - **Frame** (third row): the special case of one sub-block per frame over all channels, so one value per call. It
 *   gives the same result as the per-sub-block rule; it has its own variant only because it reads the frame faster
 *   (the two streaming engines share the frame instead of one of them re-reading it).
 * - **Stream** (last row): the only mode with memory. Each call merges the whole frame into a running state in the
 *   handle and writes the statistic of every sample since init or the last set(); set() restarts it.
 *
 * @image html AUDIOLIB_subBlockStatistics_frameStream.svg "One value per call: frame and stream" width=1000px
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/**
 * @brief Table of supported statistics for sub-blocks.
 *
 * @details
 * This kernel computes statistics over sub-blocks of the input signal.
 * In the formulas below, let \f$x_i\f$ represent the i-th sample within the set of samples being processed, and let
 * \f$N\f$ be the total number of samples in that set. The mean, \f$\mu\f$, is defined as \f$\mu = \frac{1}{N}
 * \sum_{i=1}^{N} x_i\f$.
 *
 * The definition of \f$N\f$ depends on the `flagPerChanStats` parameter:
 * - When `flagPerChanStats = 0` (FALSE), statistics are computed across all channels combined.
 * In this case, \f$N = \text{subBlockSize} \times \text{numChannels}\f$.
 * - When `flagPerChanStats = 1` (TRUE), statistics are computed for each channel independently.
 * In this case, \f$N = \text{subBlockSize}\f$.
 *
 * ---
 *
 * - **Maximum** (`AUDIOLIB_STAT_MAX`)
 * \f[ \max(x_1, x_2, ..., x_N) \f]
 *
 * - **Minimum** (`AUDIOLIB_STAT_MIN`)
 * \f[ \min(x_1, x_2, ..., x_N) \f]
 *
 * - **Maximum Absolute** (`AUDIOLIB_STAT_MAX_ABS`)
 * \f[ \max(|x_1|, |x_2|, ..., |x_N|) \f]
 *
 * - **Mean** (`AUDIOLIB_STAT_MEAN`)
 * \f[ \mu = \frac{1}{N} \sum_{i=1}^{N} x_i \f]
 *
 * - **Root Mean Square (RMS)** (`AUDIOLIB_STAT_RMS`)
 * \f[ \sqrt{\frac{1}{N} \sum_{i=1}^{N} x_i^2} \f]
 *
 * - **Standard Deviation** (`AUDIOLIB_STAT_STDDEV`)
 * \f[ \sigma = \sqrt{\frac{1}{N} \sum_{i=1}^{N} (x_i - \mu)^2} \f]
 *
 * - **Variance** (`AUDIOLIB_STAT_VARIANCE`)
 * \f[ \sigma^2 = \frac{1}{N} \sum_{i=1}^{N} (x_i - \mu)^2 \f]
 *
 * - **Average Energy** (`AUDIOLIB_STAT_AVG_ENERGY`)
 * \f[ \frac{1}{N} \sum_{i=1}^{N} x_i^2 \f]
 *
 * - **Sum** (`AUDIOLIB_STAT_SUM`)
 * \f[ \sum_{i=1}^{N} x_i \f]
 *
 * - **Sum of Squares** (`AUDIOLIB_STAT_SUM_SQUARES`)
 * \f[ \sum_{i=1}^{N} x_i^2 \f]
 *
 * ---
 *
 * **Stream mode** (`streamMode = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON` in
 * @ref AUDIOLIB_subBlockStatistics_InitArgs): the set of samples is every sample passed to
 * @ref AUDIOLIB_subBlockStatistics_exec since the last @ref AUDIOLIB_subBlockStatistics_init or
 * @ref AUDIOLIB_subBlockStatistics_set, over all channels together, so \f$N\f$ grows by
 * `dim_x * numChannels` on every exec call. Each call merges the whole frame into one running state kept in the
 * handle and writes the running statistic, one value:
 *
 * | Statistic | Running state (float64) | Output after each call |
 * |---|---|---|
 * | max, min, maxAbs | extreme so far | the extreme |
 * | sum, sumSquares | \f$\sum x\f$ or \f$\sum x^2\f$ | the sum |
 * | mean, avgEnergy, rms | \f$\sum x\f$ or \f$\sum x^2\f$ | sum / N (rms: its square root) |
 * | variance, stdDev | mean and \f$M_2 = \sum (x - \mu)^2\f$, merged per call (Chan et al.) | \f$M_2 / N\f$ (stdDev:
 * its square root) |
 *
 * The variance merge of a frame with \f$n_b\f$ samples into a state of \f$n_a\f$ samples, with the frame sums
 * taken about its first sample \f$K\f$ (\f$S_1 = \sum (x - K)\f$, \f$S_2 = \sum (x - K)^2\f$):
 * \f[ \mu_b = K + S_1 / n_b, \quad M_{2,b} = \max(S_2 - S_1^2 / n_b, 0), \quad \delta = \mu_b - \mu_a \f]
 * \f[ \mu = \mu_a + \delta \, n_b / n, \quad M_2 = M_{2,a} + M_{2,b} + \delta^2 n_a n_b / n, \quad n = n_a + n_b \f]
 * init and set restore the identity state (count 0, sums 0, max \f$-\infty\f$, min \f$+\infty\f$, maxAbs 0), so
 * the first call needs no special case.
 *
 * ### Implementation Details (C7x)
 *
 * - **Square roots** (rms, stdDev): the 8-bit hardware estimate of \f$1/\sqrt{x}\f$ refined by Newton steps (two
 *   for float, three for double), so the result has the full precision of the data type; \f$\sqrt{0}\f$ is 0.
 * - **1/N** (mean, rms, stdDev, variance, avgEnergy) is computed exactly once in init.
 * - **Per sub-block (mode OFF):** SE0 and SE1 each read whole sub-blocks (per channel: one channel each; all channels:
 *   alternate sub-blocks). Sums take 4 vectors per SE per trip into two accumulators (double square sums: 2), max, min,
 *   maxAbs, variance and stdDev 2. The vectors left over after the trips are read by a variant chosen in set(), so no
 *   engine reads into the next sub-block. maxAbs clears the sign bit with an AND.
 * - **Mode OFF, all channels, one sub-block per frame** (`subBlockSize = dim_x`, `flagPerChanStats = 0`):
 *   the two streaming engines split the frame (one reads the even and one the odd vectors of every row).
 * - **Stream mode:** the frame is read as one stream (one streaming engine reads the even and one the odd vectors of
 *   every row); its sums are accumulated in the data type, then merged into the float64 state.
 */

/**
 * @brief Enum defining the types of statistics to compute for each subblock
 */
typedef enum {
   AUDIOLIB_STAT_MAX = 0,    /**< Maximum value */
   AUDIOLIB_STAT_MIN,        /**< Minimum value */
   AUDIOLIB_STAT_MAX_ABS,    /**< Maximum absolute value */
   AUDIOLIB_STAT_MEAN,       /**< Mean value */
   AUDIOLIB_STAT_RMS,        /**< Root mean square */
   AUDIOLIB_STAT_STDDEV,     /**< Standard deviation */
   AUDIOLIB_STAT_VARIANCE,   /**< Variance */
   AUDIOLIB_STAT_AVG_ENERGY, /**< Average energy */
   AUDIOLIB_STAT_SUM,        /**< Sum of values */
   AUDIOLIB_STAT_SUM_SQUARES /**< Sum of squared values */
} AUDIOLIB_StatisticsType;

/**
 * @brief Build-time mode of the kernel, selected by `streamMode` in @ref AUDIOLIB_subBlockStatistics_InitArgs
 */
typedef enum {
   AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF = 0, /**< One statistic per sub-block of each call; no state (default) */
   AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON  = 1  /**< One running statistic over all calls since init/set; the state
                                                    lives in the handle */
} AUDIOLIB_subBlockStatistics_StreamMode;

/**
 * @brief Structure containing the parameters to initialize the kernel
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE     */
   int8_t   funcStyle;
   uint32_t subBlockSize; /**< Samples per subblock per channel. Must equal `dim_x` when `streamMode` is ON. */
   uint8_t  streamMode;   /**< Build-time mode, see @ref AUDIOLIB_subBlockStatistics_StreamMode.
                               0 (OFF) keeps the per-sub-block behaviour; 1 (ON) keeps a running statistic in the
                               handle across exec calls. Zero-initialise the structure to get OFF. */
} AUDIOLIB_subBlockStatistics_InitArgs;

/**
 * @brief Structure containing the parameters to set the kernel
 */
typedef struct {

   uint8_t flagPerChanStats; /**< Selects channel processing mode: 0 for all-channel statistics (single-channel
                                  output), 1 for per-channel statistics (multi-channel output). */
   uint8_t statisticsType;   /**< Selects the statistic to compute.
                                  Refer to @ref AUDIOLIB_StatisticsType for options. */
   int8_t funcStyle;         /**< Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE*/
} AUDIOLIB_subBlockStatistics_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes. It is the same for both `streamMode` values: the handle always has room
 *                for the running state of stream mode.
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_subBlockStatistics_getHandleSize(AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_subBlockStatistics_exec function is called. This
 *               function takes care of any one-time operations such as setting
 *               up the configuration of required hardware resources such as
 *               the streaming engine.  The results of these
 *               operations are stored in the handle.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of input buffer
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     Application is expected to provide a valid handle.
 */

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_init(AUDIOLIB_kernelHandle                       handle,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsIn,
                                                 AUDIOLIB_bufParams2D_t                     *bufParamsOut,
                                                 const AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_subBlockStatistics_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_subBlockStatistics_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_subBlockStatistics_init is called.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of input buffer
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *               - @ref AUDIOLIB_ERR_NULL_POINTER for a null handle or buffer parameter pointer
 *               - @ref AUDIOLIB_ERR_INVALID_TYPE if the input is not FLOAT32/FLOAT64, or output type differs from input
 *               - @ref AUDIOLIB_ERR_INVALID_VALUE for a `streamMode` other than OFF/ON, or `streamMode` ON with
 *                 `subBlockSize != dim_x`
 *
 *  @par Preconditions (stream mode ON)
 *    - `subBlockSize == dim_x`: each exec merges the whole frame of all channels, so the output is one value
 *      (`dim_x = 1`, `dim_y = 1` of the output).
 *    - `flagPerChanStats = 0` in @ref AUDIOLIB_subBlockStatistics_set (with one channel either value).
 *
 *  @remarks     None
 */
AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_init_checkParams(AUDIOLIB_kernelHandle                       handle,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                             const AUDIOLIB_subBlockStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function sets the kernel parameters for sub-block statistics. With `streamMode` ON it also
 *               resets the running state to the identity values (count 0), so it doubles as the reset call.
 *               With `streamMode` ON, `flagPerChanStats = 1` and more than one channel it returns
 *               @ref AUDIOLIB_ERR_INVALID_VALUE, because stream mode keeps one statistic of all channels.
 *               A `statisticsType` outside @ref AUDIOLIB_StatisticsType also returns @ref AUDIOLIB_ERR_INVALID_VALUE.
 *
 *  @param [in]  handle       : Active handle to the kernel.
 *  @param [in]  pKerSetArgs  : Pointer to the structure containing the parameters to set the kernel.
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 *
 *  @remarks     Ensure that the handle and pKerSetArgs pointer are valid before calling this function.
 */

#ifdef __cplusplus
extern "C" {
#endif
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_set(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_subBlockStatistics_SetArgs *pKerSetArgs);
#ifdef __cplusplus
}
#endif

/**
 *  @brief       This function retrieves the kernel parameters for sub-block statistics.
 *
 *  @param [in]  handle       : Active handle to the kernel.
 *  @param [out] pKerSetArgs  : Pointer to the structure containing the parameters to set the kernel.
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 *
 *  @remarks     Ensure that the handle and pKerSetArgs pointer are valid before calling this function.
 */
AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_get(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_subBlockStatistics_SetArgs *pKerSetArgs);
/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_subBlockStatistics_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_subBlockStatistics_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_subBlockStatistics_init is called.
 *
 *  @param [in]  handle    :  Active handle to the kernel
 *  @param [in]  pIn       :  Pointer to the structure input buffer
 *  @param [out] pOut      :  Pointer to the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     None
 */

AUDIOLIB_STATUS AUDIOLIB_subBlockStatistics_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                             const void *restrict pIn,
                                                             const void *restrict pOut);

/**
 *  @brief        This funtion is called to calculate the arch cycles and
 *                estimate cycles of the loop used in the execution kernel.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  archCycles     :  Arch cycles used in that particular kernel
 *  @param [in]  estCycles      :  Cycles estimated for that particular kenel
 *
 *
 *  @remarks     None
 */
void AUDIOLIB_subBlockStatistics_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_subBlockStatistics_exec
 *
 *  @param [in]  handle     : Active handle to the kernel
 *  @param [in]  pIn        : Pointer to buffer holding the input buffer
 *  @param [out] pOut       : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Assumptions:
 *    - None
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_subBlockStatistics_init
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */

AUDIOLIB_STATUS
AUDIOLIB_subBlockStatistics_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_SUBBLOCKSTATISTICS_IXX_IXX_OXX_H_ */
