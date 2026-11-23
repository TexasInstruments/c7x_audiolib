// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_H_
#define AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_frameStatistics AUDIOLIB_frameStatistics
 * @brief Kernel for one statistic across the channels at every sample time of a frame
 *
 * @details
 * The input is a frame of C channels with B samples each, one channel per row. For every sample time t the kernel
 * combines the C values x_c[t] into one output value out[t], so the output is one row of B values. Optionally a
 * second output holds, for the maximum and minimum statistics, the channel the result came from.
 *
 * @image html AUDIOLIB_frameStatistics_columns.svg "One statistic per sample time, down each column" width=1000px
 *
 * @image html AUDIOLIB_frameStatistics_statistics.svg "Every statistic of one sample time" width=1000px
 *
 * ---
 * **Statistics** (selected with @ref AUDIOLIB_frameStatistics_set, C channels)
 *
 * | statisticsType  | out[t]                                         | index[t]                             |
 * |-----------------|------------------------------------------------|--------------------------------------|
 * | 0  MAX          | \f$\max_c x_c[t]\f$                            | first channel holding the maximum    |
 * | 1  MIN          | \f$\min_c x_c[t]\f$                            | first channel holding the minimum    |
 * | 2  MAX_ABS      | \f$\max_c |x_c[t]|\f$                          | first channel holding the maximum    |
 * | 3  MIN_ABS      | \f$\min_c |x_c[t]|\f$                          | first channel holding the minimum    |
 * | 4  MEAN         | \f$\frac{1}{C}\sum_c x_c[t]\f$                 | 0                                    |
 * | 5  RMS          | \f$\sqrt{\frac{1}{C}\sum_c x_c[t]^2}\f$        | 0                                    |
 * | 6  STDDEV       | \f$\sqrt{\mathrm{VARIANCE}}\f$                 | 0                                    |
 * | 7  VARIANCE     | \f$\frac{1}{C}\sum_c (x_c[t] - mean[t])^2\f$   | 0                                    |
 * | 8  AVG_ENERGY   | \f$\frac{1}{C}\sum_c x_c[t]^2\f$               | 0                                    |
 * | 9  SUM          | \f$\sum_c x_c[t]\f$                            | 0                                    |
 * | 10 SUM_SQUARES  | \f$\sum_c x_c[t]^2\f$                          | 0                                    |
 *
 * ---
 * **Notes**
 * - The input is planar: one row of B samples per channel, with a row stride. The output is one row of B values.
 * - Ties go to the lowest channel. NaN inputs are ignored by the maximum and minimum statistics; when every channel
 *   is NaN the result is the start value (-inf for MAX, +inf for MIN and MIN_ABS, 0 for MAX_ABS) with index 0.
 * - The variance is the population variance. It is computed from sums shifted by channel 0
 *   (\f$d_c = x_c - x_0\f$), so it is never negative and it is exactly 0 when all channels are equal. The natural
 *   C reference computes the same variance with the two-pass mean formula; the two differ only by rounding.
 *   1/C is computed exactly in @ref AUDIOLIB_frameStatistics_init.
 * - The kernel is stateless. The statistic can change between calls; until @ref AUDIOLIB_frameStatistics_set is
 *   called it is MAX.
 * - The kernel supports FLOAT32 and FLOAT64 data types; input and output must have the same type. The index output,
 *   when enabled, is int32_t.
 *
 * ---
 * **Implementation Details**
 * - One vector holds consecutive samples of one channel, so the channels combine lane by lane with no horizontal
 *   reduction. One loop iteration handles one tile: one vector of every channel.
 * - Up to 8 channels are combined in one pass straight into the output: streaming engine 0 reads the first 1, 2 or
 *   4 rows and streaming engine 1 the last 1, 2 or 4 rows. When the channel count does not fill the two groups they
 *   overlap (for example rows 0-1 and 1-2 for 3 channels); the rows read twice do not change a maximum or minimum and
 *   are masked out of the sums.
 * - More channels use passes of 8 rows into accumulator rows kept in the handle, then a last pass of rows C-8 to C-1
 *   that writes the output.
 * - The output and index stores use the streaming address generators, so the last tile writes nothing past
 *   out[B - 1].
 *
 * @par Preconditions:
 *   - dim_x >= 1 and dim_y >= 1; stride_y >= dim_x * element size and a multiple of the element size
 *   - the output buffer has dim_x elements; the index buffer (when enabled) has dim_x int32_t elements
 *   - pKerInitArgs->blockSize equals dim_x of the input (it sizes the accumulator rows kept in the handle)
 *   - the output and index buffers do not overlap the input frame or each other (in-place is not supported; this is
 *     not checked)
 *
 * @ingroup AUDIOLIB
 */
/**@{*/

/**
 * @brief Statistic computed at every sample time
 */
typedef enum {
   AUDIOLIB_FRAMESTATISTICS_MAX         = 0, /**< Maximum over the channels */
   AUDIOLIB_FRAMESTATISTICS_MIN         = 1, /**< Minimum over the channels */
   AUDIOLIB_FRAMESTATISTICS_MAX_ABS     = 2, /**< Maximum absolute value */
   AUDIOLIB_FRAMESTATISTICS_MIN_ABS     = 3, /**< Minimum absolute value */
   AUDIOLIB_FRAMESTATISTICS_MEAN        = 4, /**< Mean */
   AUDIOLIB_FRAMESTATISTICS_RMS         = 5, /**< Root mean square */
   AUDIOLIB_FRAMESTATISTICS_STDDEV      = 6, /**< Population standard deviation */
   AUDIOLIB_FRAMESTATISTICS_VARIANCE    = 7, /**< Population variance */
   AUDIOLIB_FRAMESTATISTICS_AVG_ENERGY  = 8, /**< Mean of the squares */
   AUDIOLIB_FRAMESTATISTICS_SUM         = 9, /**< Sum */
   AUDIOLIB_FRAMESTATISTICS_SUM_SQUARES = 10 /**< Sum of the squares */
} AUDIOLIB_frameStatistics_type;

/**
 * @brief Structure containing the parameters to initialize the kernel
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE     */
   int8_t   funcStyle;
   uint32_t outputIndex; /**< 1: @ref AUDIOLIB_frameStatistics_exec also writes the int32_t index output; 0: no index */
   uint32_t blockSize;   /**< Samples per channel (dim_x of the input); sizes the accumulator rows in the handle */

} AUDIOLIB_frameStatistics_InitArgs;

/**
 * @brief Structure containing the parameters to set the kernel
 */
typedef struct {
   uint32_t statisticsType; /**< Statistic to compute, @ref AUDIOLIB_frameStatistics_type (0 to 10) */

} AUDIOLIB_frameStatistics_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_frameStatistics_getHandleSize(AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_frameStatistics_exec function is called. This
 *               function takes care of any one-time operations such as setting
 *               up the configuration of required hardware resources such as
 *               the streaming engine. It selects the MAX statistic. The results
 *               of these operations are stored in the handle.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of src buffer (dim_x samples per channel,
 *                                dim_y channels, stride_y bytes)
 *  @param [in]  bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer (dim_x = dim_x of the input)
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     Application is expected to provide a valid handle.
 */
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_init(AUDIOLIB_kernelHandle                    handle,
                                              const AUDIOLIB_bufParams2D_t            *bufParamsIn,
                                              const AUDIOLIB_bufParams1D_t            *bufParamsOut,
                                              const AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_frameStatistics_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_frameStatistics_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_frameStatistics_init is called.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of src buffer
 *  @param [in]  bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      AUDIOLIB_SUCCESS, AUDIOLIB_ERR_NULL_POINTER (a NULL argument), AUDIOLIB_ERR_INVALID_TYPE (an input
 *               type other than FLOAT32 or FLOAT64, or an output type that differs from it),
 *               AUDIOLIB_ERR_INVALID_DIMENSION (dim_x or dim_y 0, a stride that does not hold a row or is not a whole
 *               number of elements, an output length or a blockSize that differs from dim_x) or
 *               AUDIOLIB_ERR_INVALID_VALUE (outputIndex not 0 or 1).
 *
 *  @remarks     None
 */
AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_init_checkParams(AUDIOLIB_kernelHandle                    handle,
                                          const AUDIOLIB_bufParams2D_t            *bufParamsIn,
                                          const AUDIOLIB_bufParams1D_t            *bufParamsOut,
                                          const AUDIOLIB_frameStatistics_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_frameStatistics_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_frameStatistics_exec, and this function
 *               must be called before the
 *               @ref AUDIOLIB_frameStatistics_exec is called.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the src buffer
 *  @param [in]  pOut        : Pointer to buffer holding the output buffer
 *  @param [in]  pIndex      : Pointer to buffer holding the index output (only checked when outputIndex is 1)
 *
 *  @return      AUDIOLIB_SUCCESS or AUDIOLIB_ERR_NULL_POINTER.
 *
 *  @remarks     None
 * */
AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                          const void *restrict pIn,
                                          const void *restrict pOut,
                                          const void *restrict pIndex);

/**
 * @brief Selects the statistic of the frameStatistics kernel.
 *
 * @param [in] handle       A valid handle to the kernel instance.
 * @param [in] pKerSetArgs  Pointer to the structure containing the statistic.
 *
 * @details The statistic can be changed between any two calls of @ref AUDIOLIB_frameStatistics_exec.
 *
 * @return AUDIOLIB_SUCCESS, AUDIOLIB_ERR_NULL_POINTER or AUDIOLIB_ERR_INVALID_VALUE (statisticsType above 10; the
 *         previous statistic is kept).
 */
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_set(AUDIOLIB_kernelHandle             handle,
                                             AUDIOLIB_frameStatistics_SetArgs *pKerSetArgs);

/**
 * @brief Retrieves the current statistic of the frameStatistics kernel.
 *
 * @param [in]  handle       A valid handle to the kernel instance.
 * @param [out] pKerSetArgs  Pointer to a structure where the current statistic will be stored.
 * @return Status code indicating success or failure. See @ref AUDIOLIB_STATUS.
 */
AUDIOLIB_STATUS AUDIOLIB_frameStatistics_get(AUDIOLIB_kernelHandle             handle,
                                             AUDIOLIB_frameStatistics_SetArgs *pKerSetArgs);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_frameStatistics
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the src buffer (dim_y rows of dim_x samples)
 *  @param [out] pOut        : Pointer to buffer holding the output buffer (dim_x values)
 *  @param [out] pIndex      : Pointer to buffer holding the int32_t index output (dim_x values); may be NULL when
 *                             outputIndex is 0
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
 *  @par Memory Requirements:
 *
 *    | Buffer | Size                                              |
 *    |--------|---------------------------------------------------|
 *    | handle | @ref AUDIOLIB_frameStatistics_getHandleSize bytes |
 *    | pIn    | dim_y * stride_y bytes                            |
 *    | pOut   | dim_x * element size                              |
 *    | pIndex | dim_x * 4 bytes (when outputIndex is 1)           |
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_frameStatistics_init and
 *               @ref AUDIOLIB_frameStatistics_exec_checkParams.
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */
AUDIOLIB_STATUS
AUDIOLIB_frameStatistics_exec(AUDIOLIB_kernelHandle handle,
                              void *restrict pIn,
                              void *restrict pOut,
                              void *restrict pIndex);

/**
 *  @brief Estimates the performance of the frameStatistics kernel.
 *
 *  @param [in]  handle           : Active handle to the kernel (after init and set)
 *  @param [out] archCycles       : Pointer to store the estimated cycles of the loops
 *  @param [out] estCycles        : Pointer to store the estimated cycles for execution
 *  @param [in]  data_type        : Data type of the processing input
 *
 *  @details This function provides an estimation of the performance characteristics
 *           of the frameStatistics kernel
 * */
void AUDIOLIB_frameStatistics_perfEst(AUDIOLIB_kernelHandle handle,
                                      uint64_t             *archCycles,
                                      uint64_t             *estCycles,
                                      uint32_t              data_type);
/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_FRAMESTATISTICS_IXX_IXX_OXX_H_ */
