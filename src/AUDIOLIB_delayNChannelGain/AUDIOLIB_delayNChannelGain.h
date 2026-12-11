// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_H_
#define AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_delayNChannelGain AUDIOLIB_delayNChannelGain
 * @brief Kernel for a multichannel delay followed by a per-channel gain ramped linearly across the frame
 *
 * @details
 *          - Delays each channel by its own whole number of samples (as @ref AUDIOLIB_delayNChannel) and
 *            multiplies the delayed samples by a gain that moves linearly across the frame from the
 *            previous frame's gain to this frame's gain, in one pass
 *          - Kernel supports both linear and circular delay
 *          - Kernel supports a maximum of 64 channels
 *          - Kernel supports both interleaved and de-interleaved input
 *
 * Supported data types (input, output, delay buffer and gains share one type):
 *
 *  | Case | Data   |
 *  | :--: | :----: |
 *  |  1   | float  |
 *  |  2   | double |
 *
 * @par Method
 * For channel ch, frame length N, sample n = 0 .. N - 1, delay \f$D_{ch}\f$, the gain of the previous frame's
 * last sample \f$g_{0,ch}\f$ (pGainStart) and this frame's gain \f$g_{ch}\f$ (pGain):
 * \f[
 * y_{ch}[n] = x_{ch}[n - D_{ch}] \cdot \left( g_{0,ch} + (g_{ch} - g_{0,ch}) \cdot r[n] \right), \qquad
 * r[n] = \frac{n + 1}{N}
 * \f]
 * The ramp reaches \f$g_{ch}\f$ exactly at the last sample (r = 1), so consecutive frames join without a step.
 * exec() then writes \f$g_{0,ch} + (g_{ch} - g_{0,ch})\f$, the gain of the last sample, into pGainStart: it is
 * the start of the next frame's ramp. Equal gains give a constant gain; \f$D_{ch} = 0\f$ gives no delay.
 *
 * @image html AUDIOLIB_delayNChannelGain.svg "Signal path, the delay buffer in both modes, and the gain ramp across frames"
 *
 * ### Delay buffer (pDelay)
 * The application owns the delay buffer: one row per channel, described by bufParamsDelay at init and passed to
 * every exec(). It must be cleared to zero before the first exec() and kept between calls. D_max is the largest
 * InitArgs::delaySize, L the row stride in elements (stride_y / element size). InitArgs::mode selects how the rows
 * are used; the output is the same in both modes, only memory and cycles differ:
 * - Linear (@ref AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR): each row holds the last D_max input samples
 *   followed by room for the frame, and the history moves by one frame at every exec(). L >= D_max + N.
 *   The move costs about numChannels * D_max samples of copy per frame, so it suits short delays.
 * - Circular (@ref AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR): each row is a ring of L elements read through
 *   the streaming engine's circular addressing; the frame is written at the ring position, which then advances,
 *   so nothing is moved. stride_y must be a power of two of at least 512 bytes, L >= D_max + N, and pDelay must
 *   be aligned to stride_y bytes (e.g. TI_memalign(stride_y, ...)).
 *
 * ### Implementation Details
 * The optimized variant is branch free inside every loop. Each frame runs three streamed passes over all channels:
 * the input is copied into the delay rows (one pass, or two when a circular frame crosses the ring's end), the
 * delayed samples are read, multiplied by the ramped gain and stored to the output, and in linear mode the
 * history is moved by one frame. The ramp r[n] is computed once by init (in double, rounded once to the data type)
 * and kept in the handle. Interleaved data is transposed into the delay rows on the way in, and the output rows are
 * transposed back through the scratch buffer.
 *
 * The read pass has two variants, picked once by @ref AUDIOLIB_delayNChannelGain_init with the data type and
 * format:
 * - One loop (every channel has the same delay, more than one channel): the delayed samples of all channels are one
 *   2D stream (in circular mode with circular addressing in dimension 0 only, so each row wraps in its own ring) and
 *   the ramp is a second 2D stream that repeats the table for every channel. A scalar loop first stores each
 *   channel's ramp start and step; the channel and vector loops are then coalesced into one loop of 2 cycles per
 *   vector (float and double).
 * - Per channel (delays that differ, or one channel): the delay stream is opened at each channel's read position;
 *   1 cycle per vector for float, 2 for double, plus about 55 cycles per channel (stream open, loop prolog and
 *   epilog).
 *
 * On Loki (AM62D), a frame of 64 float channels of 16 samples takes 649 cycles in all with the one-loop read and
 * 3455 with the per-channel read. Over the equal-delay test cases with more than 1 channel, the one-loop read is at
 * most 35 cycles (3 %) slower; with 1 channel the per-channel read is 27-33 cycles faster, so init picks it there.
 *
 * @par Preconditions
 * - Every delay must lie in [0, D_max]; the delay buffer rows are sized from D_max (see above).
 * - Input, output, delay buffer, gains and scratch must not overlap.
 * - The ramp state pGainStart must be set (e.g. to the first frame's gain) before the first exec().
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/** @brief Maximum number of channels supported by the delayNChannelGain kernel. */
#define AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS (64)

/** @brief Smallest circular ring in bytes: the streaming engine's smallest circular block. */
#define AUDIOLIB_DELAYNCHANNELGAIN_RING_MIN_BYTES (512)

/** @brief InitArgs::mode: linear delay rows, the history moved by one frame every frame. */
#define AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR (0U)
/** @brief InitArgs::mode: circular delay rows, power-of-two rings whose position advances. */
#define AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR (1U)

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
    *  mode = 0 for Linear Delay (@ref AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR)
    *  mode = 1 for Circular Delay (@ref AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) */
   uint32_t mode;
   /*! @brief Samples per channel in one frame, N. Sizes the ramp table in the handle, so it must equal the
    *         frame length given by bufParamsIn at init. */
   uint32_t numSamples;
   /*! @brief Delay per channel in number of samples. */
   uint32_t delaySize[AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS];
} AUDIOLIB_delayNChannelGain_InitArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters; only numSamples is read
 *  @return       Size of the buffer in bytes, or -1 if pKerInitArgs is NULL
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_delayNChannelGain_getHandleSize(AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_delayNChannelGain_exec function is called. This
 *               function takes care of any one-time operations such as setting
 *               up the configuration of required hardware resources such as
 *               the streaming engine, and computes the ramp. The results of these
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
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION more than @ref AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS channels.
 *  @retval AUDIOLIB_ERR_INVALID_TYPE      data type other than @ref AUDIOLIB_FLOAT32 or @ref AUDIOLIB_FLOAT64.
 *
 *  @remarks     Application is expected to provide a valid handle and to have checked the
 *               parameters with @ref AUDIOLIB_delayNChannelGain_init_checkParams. init restarts the circular
 *               ring position; the application clears pDelay to zero and sets pGainStart.
 */
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_init(AUDIOLIB_kernelHandle                      handle,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsIn,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsDelay,
                                                AUDIOLIB_bufParams2D_t                    *bufParamsOut,
                                                const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_delayNChannelGain_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_delayNChannelGain_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_delayNChannelGain_init is called.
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
 *  @retval AUDIOLIB_ERR_INVALID_TYPE      input neither @ref AUDIOLIB_FLOAT32 nor @ref AUDIOLIB_FLOAT64, or the
 *                                         output or delay type differs from it.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED   mode is neither linear nor circular.
 *  @retval AUDIOLIB_ERR_INVALID_VALUE     interleave above 1.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION no channels or samples, more than
 *                                         @ref AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS channels,
 *                                         InitArgs::numSamples differs from the input's frame length, output
 *                                         dimensions or strides that do not fit, a delay buffer with fewer rows
 *                                         than channels or a row stride the mode does not accept (see the group
 *                                         description), or a scratch size above INT32_MAX bytes.
 */
AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_init_checkParams(AUDIOLIB_kernelHandle                      handle,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                            const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                            const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

/**
 *  @brief        Query of the scratch buffer size that @ref AUDIOLIB_delayNChannelGain_exec needs.
 *  @param [in]   handle  : Handle initialized by @ref AUDIOLIB_delayNChannelGain_init
 *  @return       Size of the scratch buffer in bytes (0 for de-interleaved data), or -1 if handle is NULL.
 *  @remarks      Interleaved data needs numChannels rows of numSamples elements, for the output rows before
 *                they are transposed. The application allocates the buffer with at least
 *                AUDIOLIB_L2DATA_ALIGNMENT (64-byte) alignment.
 */
int32_t AUDIOLIB_delayNChannelGain_getScratchSize(AUDIOLIB_kernelHandle handle);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_delayNChannelGain_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_delayNChannelGain_exec, and this function
 *               must be called before the
 *               @ref AUDIOLIB_delayNChannelGain_exec is called.
 *
 *  @param [in]  handle      :  Active handle to the kernel
 *  @param [in]  pIn         :  Pointer to the input buffer
 *  @param [in]  pGain       :  Pointer to this frame's gain per channel
 *  @param [in]  pGainStart  :  Pointer to the ramp start gain per channel
 *  @param [in]  pDelay      :  Pointer to the delay buffer
 *  @param [in]  pOut        :  Pointer to the output buffer
 *  @param [in]  pScratch    :  Pointer to the scratch buffer; may be NULL when the scratch size is 0
 *
 *  @retval AUDIOLIB_SUCCESS                      Parameters valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER             handle or a needed buffer pointer is NULL.
 *  @retval AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES circular mode: pDelay is not aligned to the delay
 *                                                row stride (stride_y bytes).
 *
 *  @remarks     The handle must have been initialized by @ref AUDIOLIB_delayNChannelGain_init.
 */
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                            const void *restrict pIn,
                                                            const void *restrict pGain,
                                                            const void *restrict pGainStart,
                                                            const void *restrict pDelay,
                                                            const void *restrict pOut,
                                                            const void *restrict pScratch);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_delayNChannelGain
 *
 *  @param [in]     handle      : Active handle to the kernel
 *  @param [in]     pIn         : Pointer to buffer holding the input buffer
 *  @param [in]     pGain       : Pointer to numChannels gains, reached at the frame's last sample
 *  @param [in,out] pGainStart  : Pointer to numChannels ramp start gains; overwritten with the gain of the
 *                                frame's last sample, the next frame's start
 *  @param [in,out] pDelay      : Pointer to buffer holding the delay buffer
 *  @param [out]    pOut        : Pointer to buffer holding the output buffer
 *  @param [in]     pScratch    : Pointer to a scratch buffer of
 *                                @ref AUDIOLIB_delayNChannelGain_getScratchSize bytes
 *
 * @par Memory Requirements
 *   (M = channels, N = samples per channel, L = delay row stride, see the group description)
 * | Buffer     | dimY | dimX | Comments |
 * | :--        | :--: | :--: | :-----|
 * | pIn        | M    | N    | 2D Input Buffer (N x M when interleaved) |
 * | pGain      | 1    | M    | Gain per channel at the frame's last sample |
 * | pGainStart | 1    | M    | Ramp start per channel, kept between calls |
 * | pDelay     | M    | L    | 2D per-channel Delay Buffer, cleared to zero before the first exec() |
 * | pOut       | M    | N    | 2D Output Buffer (N x M when interleaved) |
 * | pScratch   | -    | -    | getScratchSize() bytes: interleaved only, the output rows (M x N) before the transpose |
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Assumptions:
 *    - pIn, pGain, pGainStart, pDelay, pOut and pScratch do not overlap
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_delayNChannelGain_init.
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */
AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_exec(AUDIOLIB_kernelHandle handle,
                                void *restrict pIn,
                                void *restrict pGain,
                                void *restrict pGainStart,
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
void AUDIOLIB_delayNChannelGain_perfEst(AUDIOLIB_kernelHandle handle,
                                        uint64_t             *archCycles,
                                        uint64_t             *estCycles,
                                        uint64_t              dataType);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_H_ */
