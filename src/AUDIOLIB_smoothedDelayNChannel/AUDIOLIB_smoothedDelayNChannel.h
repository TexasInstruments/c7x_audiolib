// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_H_
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_smoothedDelayNChannel AUDIOLIB_smoothedDelayNChannel
 * @brief Kernel for multichannel delay apply, with delay changes cross-faded instead of jumped
 *
 * @details
 *          - Kernel for applying a separate whole-sample delay on each of multiple channels
 *            (as @ref AUDIOLIB_delayNChannel)
 *          - A delay change never jumps: the kernel cross-fades from the old delay tap to the new
 *            one, with ONE fade shared by all channels (as the Audio Weaver DelayNChanSmoothed module)
 *          - Kernel supports both linear and circular delay
 *          - Kernel supports a maximum of 64 channels
 *          - Kernel supports both interleaved and de-interleaved input
 *
 * \f[
 * y_{ch}[n] = x_{ch}[n - D_{ch}] \qquad \text{(steady)}
 * \f]
 * \f[
 * y_{ch}[n] = x_{ch}[n - D_{\text{new},ch}] + w[n] \cdot (x_{ch}[n - D_{\text{old},ch}] - x_{ch}[n - D_{\text{new},ch}])
 *    \qquad \text{(fading)}
 * \f]
 * A channel whose delay did not change reads the same tap twice, so it passes unchanged.
 *
 * @image html AUDIOLIB_smoothedDelayNChannel.svg "Signal path, cross-fade over frames, and the linear / circular delay buffer"
 *
 * ### Cross-fade
 * `smoothingTime` is a one-pole **time constant** \f$\tau\f$ in ms. The old tap's weight starts at 1
 * and is updated before every sample:
 * \f[
 * k = 1 - e^{\frac{-1}{f_s \cdot (\tau / 1000)}}, \qquad w[n] = w[n-1] \cdot (1 - k), \quad w[-1] = 1
 * \f]
 * Fades start and end at frame boundaries. When no fade runs and any channel's new target differs
 * from its delay, @ref AUDIOLIB_smoothedDelayNChannel_set starts the fade, which runs from the next
 * frame. The fade ends at the end of the first frame in which \f$w\f$ has fallen to
 * @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_DONE_THRESHOLD or below, and every channel is then steady on its new
 * delay. A target set while a fade runs waits: its own fade starts in the frame after the running
 * one ends, so the output never jumps. A smoothing time of 0 gives \f$k = 1\f$: any running fade is
 * dropped and the new delays are used from the first sample of the next frame.
 *
 * ### Delays
 * Delays are integer sample counts, as in @ref AUDIOLIB_delayNChannel, but they are run-time
 * parameters: every channel starts at delay 0 after init, and @ref AUDIOLIB_smoothedDelayNChannel_set
 * sets them (smoothingTime 0 applies them at once, > 0 cross-fades to them). Every delay must lie in \f$[0, D_{max}]\f$, D_max = InitArgs::maxDelay
 * (at most @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY).
 *
 * ### Delay buffer (pDelay)
 * As in @ref AUDIOLIB_delayNChannel, the application owns the delay buffer: one row per channel,
 * described by bufParamsDelay at init and passed to every exec(). It must be cleared to zero
 * before the first exec() and kept between calls. InitArgs::mode selects how the rows are used;
 * the output is the same in both modes, only memory and cycles differ (L = row stride in elements,
 * stride_y / 4):
 * - Linear (@ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR): each row holds the history followed by the
 *   frame (as @ref AUDIOLIB_delayNChannel, the history is the row's first maxDelay elements), and the
 *   history is shifted by one frame at every exec(). L >= maxDelay + numSamples. The shift costs about
 *   numChannels * maxDelay samples of copy per frame, so it suits short delays.
 * - Circular (@ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR): each row is a ring of L elements read through
 *   the streaming engine's circular addressing; the frame is written at the ring position, which
 *   then advances, so nothing is shifted. L must be a power of two >= max(128, maxDelay + numSamples),
 *   and pDelay must be aligned to stride_y bytes (e.g. TI_memalign(stride_y, ...)).
 *
 * @note @ref AUDIOLIB_FLOAT32 and @ref AUDIOLIB_FLOAT64 buffers are supported; input, output and delay
 *       buffers share one type.
 * @note exec() also takes a caller-provided scratch buffer; see
 *       @ref AUDIOLIB_smoothedDelayNChannel_getScratchSize. Its contents need not be preserved
 *       between calls.
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/** @brief Maximum number of channels supported by the smoothedDelayNChannel kernel. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS (64)

/** @brief Old-tap weight at or below which the delay cross-fade ends at the frame end.
 *         1.0e-5 (about -100 dB) is the Audio Weaver SHUTOFF_THRESHOLD; 1.0e-3 (about -60 dB) gives
 *         shorter fades, as @ref AUDIOLIB_SMOOTHEDDELAYMIXER_FADE_DONE_THRESHOLD. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_DONE_THRESHOLD (1.0e-5f)

/** @brief Longest delay the kernel accepts, in samples (1 s at 48 kHz): InitArgs::maxDelay must be
 *         <= this value. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY (48000)

/** @brief Smallest circular ring in elements: at least the SE's smallest circular block (512 bytes). */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_RING_MIN_ELEMS (128)

/** @brief InitArgs::mode: linear delay rows, the history shifted by one frame every frame. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR (0U)
/** @brief InitArgs::mode: circular delay rows, power-of-two rings whose position advances. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR (1U)

/**
 * @brief Structure containing the parameters to initialize the kernel
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE     */
   int8_t funcStyle;
   /*! @brief  Interleave factor.
    * interleave = 0 for the data in de-interleave format
    * interleave = 1 for the data in interleave format */
   uint32_t interleave;
   /*! @brief Mode to choose the type of Delay
    *  mode = 0 for Linear Delay (@ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR)
    *  mode = 1 for Circular Delay (@ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) */
   uint32_t mode;
   /*! @brief The audio sampling rate in Hz (e.g., 48000), for the smoothing coefficient. Must be > 0. */
   int32_t samplingRate;
   /*! @brief Longest delay any channel can take, in samples, 0 to
    *         @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY. Sizes the delay buffer rows. */
   uint32_t maxDelay;
} AUDIOLIB_smoothedDelayNChannel_InitArgs;

/**
 * @brief Runtime-settable parameters for configuring the smoothedDelayNChannel kernel.
 * @details Used with @ref AUDIOLIB_smoothedDelayNChannel_set. Every array holds numChannels values.
 *          The arrays are read during the call and are not referenced afterwards, so the caller
 *          may reuse them.
 */
typedef struct {
   /** @brief Target delay per channel in samples, the fade starts from the running delays. Must be <= maxDelay. */
   uint32_t *delay;
   /** @brief Delay cross-fade time constant in ms. A value of 0 disables smoothing and applies
    *         delay directly. Must be >= 0 and finite. */
   float smoothingTime;
} AUDIOLIB_smoothedDelayNChannel_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters; not read, as the
 *                                handle has a fixed size (the delay rows are in the caller's pDelay)
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_smoothedDelayNChannel_getHandleSize(AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_smoothedDelayNChannel_exec function is called. This
 *               function takes care of any one-time operations such as setting
 *               up the configuration of required hardware resources such as
 *               the streaming engine.  The results of these
 *               operations are stored in the handle.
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
 *  @retval AUDIOLIB_SUCCESS               Handle initialized.
 *  @retval AUDIOLIB_ERR_NULL_POINTER      handle or any parameter pointer is NULL.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION more than @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS
 *                                         channels, or a scratch size above INT32_MAX bytes.
 *  @retval AUDIOLIB_ERR_INVALID_TYPE      data type other than @ref AUDIOLIB_FLOAT32 or @ref AUDIOLIB_FLOAT64.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED   optimized style only: mode is neither linear nor circular.
 *
 *  @remarks     Application is expected to provide a valid handle and to have checked the
 *               parameters with @ref AUDIOLIB_smoothedDelayNChannel_init_checkParams. Every channel starts at
 *               delay 0 until @ref AUDIOLIB_smoothedDelayNChannel_set is called; the application
 *               clears pDelay to zero.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_init(AUDIOLIB_kernelHandle                          handle,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsIn,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsDelay,
                                                    AUDIOLIB_bufParams2D_t                        *bufParamsOut,
                                                    const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_smoothedDelayNChannel_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_smoothedDelayNChannel_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_smoothedDelayNChannel_init is called.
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
 *                                         maxDelay above @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION no channels or samples, more than
 *                                         @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS channels,
 *                                         output dimensions differ from the input, a delay buffer
 *                                         with fewer rows than channels or a row stride the mode does
 *                                         not accept (see the group description), or a scratch size
 *                                         above INT32_MAX bytes.
 */
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_init_checkParams(AUDIOLIB_kernelHandle                          handle,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/**
 * @brief Sets the runtime parameters for the smoothedDelayNChannel kernel.
 *
 * @param [in] handle       A valid handle to the kernel instance.
 * @param [in] pKerSetArgs  Pointer to the structure containing the desired parameters.
 *
 * @details Loads the target delay of every channel and the cross-fade coefficient, and starts the
 *          fade (or, while one runs, leaves the new targets pending). For the formulas and the
 *          fade timing, see the @ref AUDIOLIB_smoothedDelayNChannel group description.
 *
 * @pre @ref AUDIOLIB_smoothedDelayNChannel_init must have been called on this handle first;
 *      this function reads the sampling rate, channel count and maxDelay established there.
 *
 * @retval AUDIOLIB_SUCCESS           Parameters accepted and applied.
 * @retval AUDIOLIB_ERR_NULL_POINTER  handle, pKerSetArgs or delay is NULL.
 * @retval AUDIOLIB_ERR_INVALID_VALUE smoothingTime is < 0, infinite or NaN, or a delay is above maxDelay.
 * @retval AUDIOLIB_ERR_INVALID_DIMENSION the handle holds more than
 *                                    @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS channels
 *                                    (not initialized).
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_set(AUDIOLIB_kernelHandle                   handle,
                                                   AUDIOLIB_smoothedDelayNChannel_SetArgs *pKerSetArgs);

/**
 * @brief Retrieves the last-set runtime parameters from the smoothedDelayNChannel kernel.
 *
 * @param [in]  handle       A valid handle to the kernel instance.
 * @param [out] pKerSetArgs  Pointer to a structure where the parameters will be stored. The
 *                           array pointers are the ones last passed to set().
 * @retval AUDIOLIB_SUCCESS          Parameters copied.
 * @retval AUDIOLIB_ERR_NULL_POINTER handle or pKerSetArgs is NULL.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_get(AUDIOLIB_kernelHandle                   handle,
                                                   AUDIOLIB_smoothedDelayNChannel_SetArgs *pKerSetArgs);

/**
 *  @brief        Query of the scratch buffer size that @ref AUDIOLIB_smoothedDelayNChannel_exec needs.
 *  @param [in]   handle  : Handle initialized by @ref AUDIOLIB_smoothedDelayNChannel_init
 *  @return       Size of the scratch buffer in bytes, or -1 if handle is NULL.
 *  @remarks      The size depends on the frame length, and for interleaved data on the channel
 *                count, given to init; it is the same for both function styles. The application
 *                allocates the buffer with at least AUDIOLIB_L2DATA_ALIGNMENT (64-byte) alignment.
 */
int32_t AUDIOLIB_smoothedDelayNChannel_getScratchSize(AUDIOLIB_kernelHandle handle);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_smoothedDelayNChannel_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_smoothedDelayNChannel_exec, and this function
 *               must be called before the
 *               @ref AUDIOLIB_smoothedDelayNChannel_exec is called.
 *
 *  @param [in]  handle      :  Active handle to the kernel
 *  @param [in]  pIn         :  Pointer to the input buffer
 *  @param [in]  pDelay      :  Pointer to the delay buffer
 *  @param [in]  pOut        :  Pointer to the output buffer
 *  @param [in]  pScratch    :  Pointer to the scratch buffer
 *
 *  @retval AUDIOLIB_SUCCESS                      Parameters valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER             handle or any buffer pointer is NULL.
 *  @retval AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES circular mode: pDelay is not aligned to the delay
 *                                                row stride (stride_y bytes).
 *
 *  @remarks     The handle must have been initialized by @ref AUDIOLIB_smoothedDelayNChannel_init.
 */
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                                const void *restrict pIn,
                                                                const void *restrict pDelay,
                                                                const void *restrict pOut,
                                                                const void *restrict pScratch);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_smoothedDelayNChannel
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *  @param [in]  pScratch    : Pointer to a scratch buffer of
 *                             @ref AUDIOLIB_smoothedDelayNChannel_getScratchSize bytes
 *
 * @par Memory Requirements
 *   (M = channels, N = samples per channel, L = delay row stride, see the group description)
 * | Buffer   | dimY | dimX | Comments |
 * | :--      | :--: | :--: | :-----|
 * | pIn      | M    | N    | 2D Input Buffer (N x M when interleaved) |
 * | pDelay   | M    | L    | 2D per-channel Delay Buffer, cleared to zero before the first exec() |
 * | pOut     | M    | N    | 2D Output Buffer (N x M when interleaved) |
 * | pScratch | -    | -    | getScratchSize() bytes: the cross-fade weight table (numSamples rounded up to 4 vectors) and, interleaved, the de-interleaved output staging rows (numSamples x numChannels rounded up to whole vectors) |
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Assumptions:
 *    - pIn, pDelay, pOut and pScratch do not overlap
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_smoothedDelayNChannel_init.
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_exec(AUDIOLIB_kernelHandle handle,
                                    void *restrict pIn,
                                    void *restrict pDelay,
                                    void *restrict pOut,
                                    void *restrict pScratch);

/**
 *  @brief        This function is called to calculate the arch cycles and
 *                estimate cycles of the loop used in the execution kernel.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [out] archCycles    :  Arch compute cycles obtained from asm
 *  @param [out] estCycles     :  Cycles estimated for that particular kernel
 *  @param [in]  dataType      :  Datatype of the particular test case
 *
 *
 *  @remarks     None
 */
void AUDIOLIB_smoothedDelayNChannel_perfEst(AUDIOLIB_kernelHandle handle,
                                            uint64_t             *archCycles,
                                            uint64_t             *estCycles,
                                            uint64_t              dataType);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_H_ */
