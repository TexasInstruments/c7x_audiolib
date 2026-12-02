// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_H_
#define AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_overwriteControl AUDIOLIB_overwriteControl
 * @brief Multichannel copy kernel that can overwrite any channel with a constant value
 *
 * @details
 * The kernel copies the input to the output channel by channel. For every channel \f$c\f$ a flag
 * \f$o_c\f$ selects whether the output channel is replaced by a constant \f$v_c\f$:
 *
 *   \f[
 *     Y[c][n] = \begin{cases} v_c & o_c \neq 0 \\ X[c][n] & o_c = 0 \end{cases}
 *     \qquad 0 \leq c < C,\; 0 \leq n < N
 *   \f]
 *
 * Where:
 *   - \f$ C \f$ = number of channels
 *   - \f$ N \f$ = number of samples per channel
 *   - \f$ o_c \f$ = `overwrite[c]`, any non-zero value overwrites the channel
 *   - \f$ v_c \f$ = `value[c]`, always supplied as float32
 *
 * It is the AudioWeaver OverwriteControl module (classID 1372). The kernel is stateless: it keeps
 * no history and does no smoothing, so a change made with @ref AUDIOLIB_overwriteControl_set is
 * heard from the next @ref AUDIOLIB_overwriteControl_exec call. After
 * @ref AUDIOLIB_overwriteControl_init no channel is overwritten, so the kernel is a plain copy
 * until the first set().
 *
 * ---
 * **Data types**
 *
 * The data type of the input and output buffer must be the same. `value` is converted once, in
 * @ref AUDIOLIB_overwriteControl_set, to the type of the buffers; exec never converts.
 *
 * | Buffer type          | `value[c]` is written as                                                 |
 * | :--                  | :--                                                                      |
 * | AUDIOLIB_FLOAT32     | `value[c]` unchanged                                                     |
 * | AUDIOLIB_INT32       | `value[c]` rounded half to even to an integer, saturated, NaN/Inf is 0   |
 *
 * ---
 * **Non-Interleaved Layout** (`isInterleave = 0`)
 *
 *   One row per channel: `dim_y` = channels, `dim_x` = samples per channel.
 *
 * **Interleaved Layout** (`isInterleave = 1`)
 *
 *   One row per sample frame: `dim_x` = channels, `dim_y` = samples per channel. The same
 *   convention as @ref AUDIOLIB_gainNCh.
 *
 * @ingroup  AUDIOLIB
 */

/**@{*/

/**
 * @brief Structure containing the parameters to initialize the kernel
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE     */
   int8_t funcStyle;
   /** @brief Flag indicating interleaved (1) or non-interleaved (0) buffer layout */
   uint8_t isInterleave;
   /** @brief Number of channels. Must equal the channel count of the buffers given to init; it sizes
    *         the per-channel storage in the handle. */
   uint32_t numChannels;
} AUDIOLIB_overwriteControl_InitArgs;

/**
 * @brief Runtime-settable parameters of the kernel, used with @ref AUDIOLIB_overwriteControl_set
 * @details Both arrays hold `numChannels` elements. The kernel copies what it needs, so the arrays
 *          may be reused or freed after set() returns.
 */
typedef struct {
   /** @brief Per-channel flag: non-zero overwrites the output of that channel with `value`. */
   const int32_t *overwrite;
   /** @brief Per-channel value written to the overwritten channels, always float32. */
   const float *value;
} AUDIOLIB_overwriteControl_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 *                The size depends on `numChannels`.
 */
int32_t AUDIOLIB_overwriteControl_getHandleSize(AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_overwriteControl_exec function is called. This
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
AUDIOLIB_STATUS AUDIOLIB_overwriteControl_init(AUDIOLIB_kernelHandle                     handle,
                                                AUDIOLIB_bufParams2D_t                   *bufParamsIn,
                                                AUDIOLIB_bufParams2D_t                   *bufParamsOut,
                                                const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_overwriteControl_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_overwriteControl_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_overwriteControl_init is called.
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
 *  @remarks     None
 */
AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_init_checkParams(AUDIOLIB_kernelHandle                     handle,
                                            const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                            const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                            const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs);

/**
 *  @brief       Sets the overwrite flags and values.
 *
 *  @details     Validates the arguments, converts `value` to the data type of the buffers (see
 *               @ref AUDIOLIB_overwriteControl) and stores the result in the handle. Takes effect
 *               from the next exec call.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pKerSetArgs : Pointer to the structure holding the overwrite flags and values
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 *
 *  @par Assumptions:
 *    - set() and exec() are called from the same thread, never concurrently.
 *
 *  @remarks     Call after @ref AUDIOLIB_overwriteControl_init.
 */
AUDIOLIB_STATUS AUDIOLIB_overwriteControl_set(AUDIOLIB_kernelHandle                      handle,
                                               const AUDIOLIB_overwriteControl_SetArgs *pKerSetArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_overwriteControl_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_overwriteControl_exec, and this function
 *               must be called before the
 *               @ref AUDIOLIB_overwriteControl_exec is called.
 *
 *  @param [in]  handle    :  Active handle to the kernel buffer
 *  @param [in]  pIn       :  Pointer to buffer holding the input buffer
 *  @param [out] pOut      :  Pointer to the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     None
 */
AUDIOLIB_STATUS AUDIOLIB_overwriteControl_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                            const void *restrict pIn,
                                                            const void *restrict pOut);

/**
 *  @brief       This function is the main kernel compute function.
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
 *  @par Memory Requirements
 *    (M = channels, N = samples per channel)
 *
 *    De-Interleave case
 *
 *    | Buffer   | dimY | dimX | Comments |
 *    | :--      | :--: | :--: | :-----|
 *    | pIn      | M    | N    | 2D Input Buffer |
 *    | pOut     | M    | N    | 2D Output Buffer|
 *
 *    Interleave case
 *
 *    | Buffer   | dimY | dimX | Comments |
 *    | :--      | :--: | :--: | :-----|
 *    | pIn      | N    | M    | 2D Input Buffer |
 *    | pOut     | N    | M    | 2D Output Buffer|
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_overwriteControl_init and, to overwrite any channel,
 *               @ref AUDIOLIB_overwriteControl_set. This ensures resource configuration and error
 *               checks are done only once for several invocations of this function.
 */
AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/**
 *  @brief        This funtion is called to calculate the arch cycles and
 *                estimate cycles of the loop used in the execution kernel.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [out] archCycles     :  Arch compute cycles obtained from asm
 *  @param [out] estCycles      :  Cycles estimated for that particular kernel
 *
 *  @remarks     None
 */
void AUDIOLIB_overwriteControl_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_H_ */
