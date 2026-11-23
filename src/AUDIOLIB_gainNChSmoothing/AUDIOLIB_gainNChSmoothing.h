// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_H_
#define AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_gainNChSmoothing AUDIOLIB_gainNChSmoothing
 * @brief Applies a separate gain to each channel and fades smoothly to a new gain when
 *        it changes.
 *
 * @details
 * For every channel \f$c\f$:
 * $$ y_c[n] = x_c[n] \cdot G_c[n] $$
 * where \f$G_c[n]\f$ fades from the channel's current gain to its target gain, set by
 * @ref AUDIOLIB_gainNChSmoothing_set.
 *
 * ### fadeType = 0, AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SYMMETRIC
 * `fadeTime` is the fade **duration**. The gain changes by the same number of dB every
 * sample and reaches the target exactly after `fadeTime`:
 * $$ N = \left\lfloor \frac{T_{\text{fade}}}{1000} \cdot f_s \right\rfloor, \qquad
 *    r_c = \left( \frac{G_{\text{target},c}}{G_{0,c}} \right)^{1/N} $$
 * $$ G_c[n] = G_{0,c} \cdot r_c^{\,n}, \quad 0 \le n < N, \qquad
 *    G_c[n] = G_{\text{target},c}, \quad n \ge N $$
 * A channel whose target did not change keeps its running fade.
 *
 * ### fadeType = 1, AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH
 * `fadeTime` is a **time constant** \f$\tau\f$. Every sample the gain moves a fixed
 * fraction of the way to the target:
 * $$ k = 1 - e^{\frac{-1}{f_s \cdot (T_{\text{fade}} / 1000)}} $$
 * $$ G_c[n] = G_c[n-1] \cdot (1 - k) + G_{\text{target},c} \cdot k $$
 * set() works out how many samples the slowest channel needs to come within
 * \f$10^{-8} + 10^{-6} \cdot |G_{\text{target},c}|\f$ of its target. At the end of the frame
 * in which that count runs out, the gains are set to the targets and later frames are a plain
 * multiply. Negative gains are allowed.
 *
 * ### fadeTime = 0
 * Either fade type applies the target from the first sample.
 *
 * A fade longer than one frame continues in the next exec() call.
 *
 * @note Only @ref AUDIOLIB_FLOAT32 buffers are supported.
 * @note Gains are linear, not dB. SYMMETRIC needs gains >= 0 (0 is treated as -200 dB);
 *       SMOOTH accepts any gain.
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/** @brief Maximum number of channels the kernel's per-channel fade state can hold. */
#define AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS (64)

/**
 * @brief The shape of the gain fade. See the group description for the formulas.
 */
typedef enum {
   /** @brief Same dB change every sample; reaches the target exactly at fadeTime. */
   AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SYMMETRIC = 0,
   /** @brief One-pole smoothing; fadeTime is a time constant. Accepts negative gains. */
   AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH = 1,
   /** @brief Highest valid fadeType. Used to range-check @ref AUDIOLIB_gainNChSmoothing_set. */
   AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_MAX = AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH
} AUDIOLIB_gainNChSmoothing_fadeType;

/**
 * @brief Initialization parameters for the gainNChSmoothing kernel.
 * @details These parameters are set once when the kernel is initialized.
 */
typedef struct {
   /** @brief The implementation style to use. See @ref AUDIOLIB_FUNCTION_STYLE for options. */
   int8_t funcStyle;
   /** @brief The audio sampling rate in Hz (e.g., 48000). Must be > 0. */
   float samplingRate;
   /** @brief Specifies the data format: 1 for interleaved, 0 for non-interleaved (planar). */
   uint8_t isInterleaved;
} AUDIOLIB_gainNChSmoothing_InitArgs;

/**
 * @brief Runtime-settable parameters for configuring the gainNChSmoothing kernel.
 * @details Used with @ref AUDIOLIB_gainNChSmoothing_set. The gain arrays are read
 *          during the call and are not referenced afterwards, so the caller may reuse them.
 */
typedef struct {
   /** @brief Per-channel linear target gain, numChannels entries. Each channel fades from its
    *         running gain; to start at a given gain, call set() with it and fadeTime 0. */
   float *gain;
   /** @brief SYMMETRIC: fade duration in ms. SMOOTH: time constant in ms. 0 applies the
    *         target at once. Must be >= 0. */
   float fadeTime;
   /** @brief The type of fade curve to apply. See @ref AUDIOLIB_gainNChSmoothing_fadeType. */
   uint8_t fadeType;
} AUDIOLIB_gainNChSmoothing_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 *  @remarks      The buffer must be allocated with at least AUDIOLIB_L2DATA_ALIGNMENT
 *                (64-byte) alignment: the optimized kernels perform full-width vector
 *                loads from per-channel state held inside it.
 */
int32_t AUDIOLIB_gainNChSmoothing_getHandleSize(AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_gainNChSmoothing_exec function is called. This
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
 *  @remarks     Application is expected to provide a valid handle. All channels start
 *               at unity gain with no fade in progress.
 */
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_init(AUDIOLIB_kernelHandle                     handle,
                                               AUDIOLIB_bufParams2D_t                   *bufParamsIn,
                                               AUDIOLIB_bufParams2D_t                   *bufParamsOut,
                                               const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_gainNChSmoothing_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_gainNChSmoothing_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_gainNChSmoothing_init is called.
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
AUDIOLIB_gainNChSmoothing_init_checkParams(AUDIOLIB_kernelHandle                     handle,
                                           const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                           const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                           const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs);

/**
 * @brief Sets the runtime parameters for the gainNChSmoothing kernel.
 *
 * @param [in] handle       A valid handle to the kernel instance.
 * @param [in] pKerSetArgs  Pointer to the structure containing the desired parameters.
 *
 * @details Computes each channel's target gain and the fade coefficients for the selected
 *          fade type. For the formulas, see the @ref AUDIOLIB_gainNChSmoothing group
 *          description.
 *
 * @pre @ref AUDIOLIB_gainNChSmoothing_init must have been called on this handle first;
 *      this function reads the sampling rate and channel count established there.
 *
 * @retval AUDIOLIB_SUCCESS           Parameters accepted and applied.
 * @retval AUDIOLIB_ERR_NULL_POINTER  handle, pKerSetArgs or gain is NULL.
 * @retval AUDIOLIB_ERR_INVALID_VALUE fadeType out of range, fadeTime < 0, the fade is longer
 *                                    than INT32_MAX samples, or (SYMMETRIC) a gain < 0.
 */
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_set(AUDIOLIB_kernelHandle              handle,
                                              AUDIOLIB_gainNChSmoothing_SetArgs *pKerSetArgs);

/**
 * @brief Retrieves the last-set runtime parameters from the gainNChSmoothing kernel.
 *
 * @param [in]  handle       A valid handle to the kernel instance.
 * @param [out] pKerSetArgs  Pointer to a structure where the parameters will be stored. The
 *                           gain pointers are the ones last passed to set().
 * @return Status code indicating success or failure. See @ref AUDIOLIB_STATUS.
 */
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_get(AUDIOLIB_kernelHandle              handle,
                                              AUDIOLIB_gainNChSmoothing_SetArgs *pKerSetArgs);

/**
 *  @brief Estimates the performance of the gainNChSmoothing kernel.
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [out] archCycles  : Pointer to store the estimated architecture cycles
 *  @param [out] estCycles   : Pointer to store the estimated cycles for execution
 *  @details This function provides an estimation of the performance characteristics
 *           of the gainNChSmoothing kernel
 */
void AUDIOLIB_gainNChSmoothing_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_gainNChSmoothing_exec function.
 *
 *  @param [in]  handle    :  Active handle to the kernel
 *  @param [in]  pIn       :  Pointer to the input buffer
 *  @param [out] pOut      :  Pointer to the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     None
 * */
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                           const void *restrict pIn,
                                                           const void *restrict pOut);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_gainNChSmoothing
 *
 *  @param [in]  handle     : Active handle to the kernel
 *  @param [in]  pIn        : Pointer to buffer holding the input buffer
 *  @param [out] pOut       : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Memory Requirements
 *
 *      Non-interleave data
 *
 *     | Buffer         | dimY | dimX | Comments |
 *     | :--            | :--: | :--: | :-----|
 *     | pIn            | M    | N    | M channels of N samples |
 *     | pOut           | M    | N    | M channels of N samples |
 *
 *      Interleave data
 *
 *     | Buffer         | dimY | dimX | Comments |
 *     | :--            | :--: | :--: | :-----|
 *     | pIn            | M    | N    | M samples of N channels |
 *     | pOut           | M    | N    | M samples of N channels |
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_gainNChSmoothing_init and
 *               @ref AUDIOLIB_gainNChSmoothing_set.
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothing_exec(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_H_ */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_gainNChSmoothing.h                               */
/* ======================================================================== */
