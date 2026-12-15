// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_H_
#define AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_smoothedDelayMixer AUDIOLIB_smoothedDelayMixer
 * @brief Kernel that mixes N input channels into M output channels, with a smoothed delay and a
 *        smoothed gain on every input-to-output path
 *
 * @details
 *          - Kernel modelled on the Audio Weaver SmoothedDelayMixer module: every output is a mix of
 *            all inputs, each with its own delay and gain
 *          - The delays and the gains are two separate arrays of N * M values (Audio Weaver packs
 *            them into one interleaved control pin); path p = m * N + i is input i feeding output m
 *          - A delay change never jumps: it is cross-faded, with ONE fade shared by all paths (as
 *            @ref AUDIOLIB_smoothedDelayNChannel); a gain change moves one-pole towards the target
 *          - Kernel supports both linear and circular delay
 *          - Kernel supports at most 16 input and 16 output channels
 *          - Kernel supports both interleaved and de-interleaved data
 *
 * \f[
 * y_m[n] = \sum_{i=0}^{N-1} g_{m,i}[n] \cdot x_{m,i}[n]
 * \f]
 * with the path's delayed input
 * \f[
 * x_{m,i}[n] = x_i[n - D_{m,i}] \qquad \text{(steady)}
 * \f]
 * \f[
 * x_{m,i}[n] = x_i[n - D_{\text{new},m,i}] + w[n] \cdot (x_i[n - D_{\text{old},m,i}] - x_i[n - D_{\text{new},m,i}])
 *    \qquad \text{(fading)}
 * \f]
 * Every input has one delay row, shared by all the outputs it feeds.
 *
 * @image html AUDIOLIB_smoothedDelayMixer.svg "Signal path, delay cross-fade and gain smoothing, and the linear / circular delay buffer"
 *
 * ### Delay cross-fade
 * `smoothingTimeDelay` is a one-pole **time constant** \f$\tau_d\f$ in ms. The old tap's weight starts at 1
 * and is updated before every sample:
 * \f[
 * k_d = 1 - e^{\frac{-1}{f_s \cdot (\tau_d / 1000)}}, \qquad w[n] = w[n-1] \cdot (1 - k_d), \quad w[-1] = 1
 * \f]
 * Fades start and end at frame boundaries, exactly as in @ref AUDIOLIB_smoothedDelayNChannel: a fade
 * started by @ref AUDIOLIB_smoothedDelayMixer_set runs from the next frame and ends at the end of the first
 * frame in which \f$w\f$ has fallen to @ref AUDIOLIB_SMOOTHEDDELAYMIXER_FADE_DONE_THRESHOLD or below. A
 * target set while a fade runs waits for it to end. A smoothing time of 0 applies the new delays at once.
 *
 * ### Gain smoothing
 * `smoothingTimeGain` is a one-pole time constant \f$\tau_g\f$ in ms. Every sample first moves the
 * path's running gain towards its target, then scales the sample:
 * \f[
 * k_g = 1 - e^{\frac{-1}{f_s \cdot (\tau_g / 1000)}}, \qquad g[n] = g[n-1] \cdot (1 - k_g) + G \cdot k_g
 * \f]
 * A smoothing time of 0 gives \f$k_g = 1\f$: the target gain is used from the first sample.
 *
 * ### Delays and gains
 * Delays are integer sample counts in \f$[0, D_{max}]\f$, D_max = InitArgs::maxDelay (at most
 * @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY). After init every path has delay 0 and gain 0, so the output is
 * silent until @ref AUDIOLIB_smoothedDelayMixer_set is called.
 *
 * ### Delay buffer (pDelay)
 * As in @ref AUDIOLIB_smoothedDelayNChannel, the application owns the delay buffer: one row per INPUT
 * channel, described by bufParamsDelay at init and passed to every exec(). It must be cleared to zero
 * before the first exec() and kept between calls (L = row stride in elements):
 * - Linear (@ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR): each row holds the history followed by the frame,
 *   and the history is shifted by one frame at every exec(). L >= maxDelay + numSamples.
 * - Circular (@ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR): each row is a ring of L elements whose write
 *   position advances. L must be a power of two >= max(128, maxDelay + numSamples), and pDelay must be
 *   aligned to stride_y bytes.
 *
 * @note @ref AUDIOLIB_FLOAT32 and @ref AUDIOLIB_FLOAT64 buffers are supported; input, output and delay
 *       buffers share one type. Gains are always float.
 * @note The natural C kernel needs no scratch; @ref AUDIOLIB_smoothedDelayMixer_getScratchSize returns 0.
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/** @brief Maximum number of input channels supported by the smoothedDelayMixer kernel. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS (16)

/** @brief Maximum number of output channels supported by the smoothedDelayMixer kernel. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS (16)

/** @brief Maximum number of input-to-output paths (the length of the delay and gain arrays). */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS                                                                      \
   (AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS * AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS)

/** @brief Old-tap weight at or below which the delay cross-fade ends at the frame end (about -100 dB). */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_FADE_DONE_THRESHOLD (1.0e-5f)

/** @brief Longest delay the kernel accepts, in samples (1 s at 48 kHz). */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY (48000)

/** @brief Smallest circular ring in elements: at least the SE's smallest circular block (512 bytes). */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS (128)

/** @brief InitArgs::mode: linear delay rows, the history shifted by one frame every frame. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR (0U)

/** @brief InitArgs::mode: circular delay rows, power-of-two rings whose position advances. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR (1U)

/**
 * @brief Structure containing the parameters to initialize the kernel
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE; only the natural C style exists yet. */
   int8_t funcStyle;

   /*! @brief  Interleave factor.
    * interleave = 0 for the data in de-interleave format
    * interleave = 1 for the data in interleave format */
   uint32_t interleave;

   /*! @brief Mode to choose the type of Delay
    *  mode = 0 for Linear Delay (@ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR)
    *  mode = 1 for Circular Delay (@ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) */
   uint32_t mode;

   /*! @brief The audio sampling rate in Hz (e.g., 48000), for the smoothing coefficients. Must be > 0. */
   int32_t samplingRate;

   /*! @brief Longest delay any path can take, in samples, 0 to
    *         @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY. Sizes the delay buffer rows. */
   uint32_t maxDelay;
} AUDIOLIB_smoothedDelayMixer_InitArgs;

/**
 * @brief Runtime-settable parameters for configuring the smoothedDelayMixer kernel.
 * @details Used with @ref AUDIOLIB_smoothedDelayMixer_set. Both arrays hold inChannels * outChannels
 *          values, output-major (path m * inChannels + i is input i feeding output m). The arrays are
 *          read during the call and are not referenced afterwards, so the caller may reuse them.
 */
typedef struct {
   /** @brief Target delay per path in samples, the fade starts from the running delays. Must be <= maxDelay. */
   uint32_t *delay;

   /** @brief Target gain per path, linear, the running gains move to it. Must be finite. */
   float *gain;

   /** @brief Delay cross-fade time constant in ms. A value of 0 applies the delays directly.
    *         Must be >= 0 and finite. */
   float smoothingTimeDelay;

   /** @brief Gain smoothing time constant in ms. A value of 0 applies the gains directly.
    *         Must be >= 0 and finite. */
   float smoothingTimeGain;
} AUDIOLIB_smoothedDelayMixer_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters; not read, as the
 *                                handle has a fixed size (the delay rows are in the caller's pDelay)
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_smoothedDelayMixer_getHandleSize(AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_smoothedDelayMixer_exec function is called. It stores the
 *               configuration in the handle and selects the execute function.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional
 *                                 information of input buffer (inChannels)
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional
 *                                 information of delay buffer (one row per input channel)
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional
 *                                 information of output buffer (outChannels)
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init
 * parameters
 *
 *  @retval AUDIOLIB_SUCCESS               Handle initialized.
 *  @retval AUDIOLIB_ERR_NULL_POINTER      handle or any parameter pointer is NULL.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION more channels than the maximum supported.
 *  @retval AUDIOLIB_ERR_INVALID_TYPE      data type other than @ref AUDIOLIB_FLOAT32 or @ref AUDIOLIB_FLOAT64.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED   funcStyle is not the natural C style.
 *
 *  @remarks     Application is expected to have checked the parameters with
 *               @ref AUDIOLIB_smoothedDelayMixer_init_checkParams. Every path starts at delay 0 and
 *               gain 0 until @ref AUDIOLIB_smoothedDelayMixer_set is called; the application clears pDelay
 *               to zero.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_init(AUDIOLIB_kernelHandle                         handle,
                                                 AUDIOLIB_bufParams2D_t                       *bufParamsIn,
                                                 AUDIOLIB_bufParams2D_t                       *bufParamsDelay,
                                                 AUDIOLIB_bufParams2D_t                       *bufParamsOut,
                                                 const AUDIOLIB_smoothedDelayMixer_InitArgs   *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_smoothedDelayMixer_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_smoothedDelayMixer_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_smoothedDelayMixer_init is called.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional
 *                                 information of input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional
 *                                 information of delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional
 *                                 information of output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init
 * parameters
 *
 *  @retval AUDIOLIB_SUCCESS               Parameters valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER      handle or any parameter pointer is NULL.
 *  @retval AUDIOLIB_ERR_INVALID_TYPE      input neither @ref AUDIOLIB_FLOAT32 nor @ref AUDIOLIB_FLOAT64, or the output or delay
 *                                         type differs from it.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED   mode is neither linear nor circular.
 *  @retval AUDIOLIB_ERR_INVALID_VALUE     interleave above 1, samplingRate not > 0, or
 *                                         maxDelay above @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION no channels or samples, more channels than the maximum
 *                                         supported, input and output with different sample counts,
 *                                         a delay buffer with fewer rows than input channels or a row
 *                                         stride the mode does not accept (see the group description).
 */
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_init_checkParams(AUDIOLIB_kernelHandle                       handle,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                             const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                             const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_smoothedDelayMixer_exec function.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer
 *  @param [in]  pOut        : Pointer to buffer holding the output buffer
 *  @param [in]  pScratch    : Scratch buffer; may be NULL, the kernel does not use it
 *
 *  @retval AUDIOLIB_SUCCESS                     Parameters valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER            handle, pIn, pDelay or pOut is NULL.
 *  @retval AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES circular mode and pDelay not aligned to its row stride.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                             const void *restrict  pIn,
                                                             const void *restrict  pDelay,
                                                             const void *restrict  pOut,
                                                             const void *restrict  pScratch);

/**
 * @brief Sets the runtime parameters for the smoothedDelayMixer kernel.
 *
 * @param [in] handle       A valid handle to the kernel instance.
 * @param [in] pKerSetArgs  Pointer to the structure containing the desired parameters.
 *
 * @details Loads the target delay and gain of every path and the two smoothing coefficients, and
 *          starts the delay fade (or, while one runs, leaves the new delays pending). For the
 *          formulas and the fade timing, see the @ref AUDIOLIB_smoothedDelayMixer group description.
 *
 * @pre @ref AUDIOLIB_smoothedDelayMixer_init must have been called on this handle first.
 *
 * @retval AUDIOLIB_SUCCESS           Parameters accepted and applied.
 * @retval AUDIOLIB_ERR_NULL_POINTER  handle, pKerSetArgs, delay or gain is NULL.
 * @retval AUDIOLIB_ERR_INVALID_VALUE a smoothing time is < 0, infinite or NaN, a gain is infinite or NaN,
 *                                    or a delay is above maxDelay.
 * @retval AUDIOLIB_ERR_INVALID_DIMENSION the handle holds more channels than the maximum supported
 *                                    (not initialized).
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_set(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_smoothedDelayMixer_SetArgs *pKerSetArgs);

/**
 * @brief Gets the runtime parameters last given to @ref AUDIOLIB_smoothedDelayMixer_set.
 *
 * @param [in]  handle       A valid handle to the kernel instance.
 * @param [out] pKerSetArgs  Pointer to the structure receiving the parameters. Its delay and gain
 *                           pointers are those the caller gave to set().
 *
 * @retval AUDIOLIB_SUCCESS          Parameters returned.
 * @retval AUDIOLIB_ERR_NULL_POINTER handle or pKerSetArgs is NULL.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_get(AUDIOLIB_kernelHandle                handle,
                                                AUDIOLIB_smoothedDelayMixer_SetArgs *pKerSetArgs);

/**
 *  @brief       This function returns the size of the scratch buffer exec() needs.
 *
 *  @param [in]  handle  : Active handle to the kernel
 *  @return      Scratch size in bytes (0 for the natural C kernel), or -1 if handle is NULL.
 */
int32_t AUDIOLIB_smoothedDelayMixer_getScratchSize(AUDIOLIB_kernelHandle handle);

/**
 *  @brief       This function is the main execution function of the kernel. It processes one frame.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer (inChannels)
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer (one row per input channel)
 *  @param [out] pOut        : Pointer to buffer holding the output buffer (outChannels)
 *  @param [in]  pScratch    : Scratch buffer; not used by the natural C kernel
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec(AUDIOLIB_kernelHandle handle,
                                                 void *restrict        pIn,
                                                 void *restrict        pDelay,
                                                 void *restrict        pOut,
                                                 void *restrict        pScratch);

/**
 *  @brief        This function is called to calculate the arch cycles and
 *                estimate cycles of the loops used in the execution kernel.
 *                It estimates the frame that the handle's current state selects
 *                (direct Linear read, steady mix or delay fade).
 *
 *  @param [in]  handle        :  Active handle to the kernel, initialized for the optimized kernel
 *  @param [out] archCycles    :  Arch compute cycles obtained from asm
 *  @param [out] estCycles     :  Cycles estimated for that particular kernel
 *  @param [in]  dataType      :  Datatype of the particular test case
 *
 *  @remarks     None
 */
void AUDIOLIB_smoothedDelayMixer_perfEst(AUDIOLIB_kernelHandle handle,
                                         uint64_t             *archCycles,
                                         uint64_t             *estCycles,
                                         uint64_t              dataType);

/**@}*/

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_H_ */
