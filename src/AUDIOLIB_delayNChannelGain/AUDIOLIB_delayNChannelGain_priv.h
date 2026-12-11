// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_delayNChannelGain.h"

/*!
 * @brief Macro to define the size of bufPblock array of
 *        @ref AUDIOLIB_delayNChannelGain_PrivArgs structure.
 */
#define AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_PBLOCK_SIZE (8 * SE_PARAM_SIZE + 6 * SA_PARAM_SIZE)

/** @brief Bytes from the start of the handle to the ramp table: the private arguments rounded up to 64 bytes. */
#define AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET                                                                         \
   ((int32_t) AUDIOLIB_ceilingDiv(sizeof(AUDIOLIB_delayNChannelGain_PrivArgs), 64U) * 64)

/** @brief Largest frame length: the ramp table (one double per sample) and the handle stay below INT32_MAX bytes. */
#define AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_SAMPLES (1U << 26)

/// @name perfEst constants
/// Loop terms are the "Total cycles (est.)" of the compiled .asm (CGT 6.2.1; C7504 and C7524 compile to the same
/// loops). The call and per-channel overheads are a least-squares fit to the Loki warm cycles of the 40 test cases on
/// AM62D, with the read variant init selects. Error against Loki: mean 5.4 %, largest 23.0 % on AM62D; mean 6.3 %,
/// largest 21.7 % on AM275 (both a 1-channel case of about 180 cycles). The circular wrap split (a second, shorter
/// write pass) is in the circular call overheads.
/// @{
#define AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR (1) ///< ii of the write, transpose and slide loops.
#define AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES (1)    ///< Prolog and epilog of each of those loops.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_UNROLL (8)     ///< Channels per iteration of the float pair fill.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_CYCLES_PER_ITERATION (11) ///< Its cycles per iteration.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_PIPE_UP_CYCLES (10)       ///< Its prolog and epilog.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_UNROLL (4) ///< Channels per iteration of the double pair fill.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_CYCLES_PER_ITERATION (7)  ///< Its cycles per iteration.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_PIPE_UP_CYCLES (11)       ///< Its prolog and epilog.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_REMAINDER_CYCLES_PER_CHANNEL (3) ///< ii of the pair fill remainder loop.
#define AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_REMAINDER_PIPE_UP_CYCLES (11)    ///< Its prolog and epilog.
#define AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_CYCLES_PER_VECTOR (2) ///< ii of the one-loop read (float and double).
#define AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_PIPE_UP_CYCLES (21)   ///< Its prolog and epilog.
#define AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_OVERHEAD_CYCLES (55)  ///< Fitted: pair fill call, three stream opens.
#define AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_FLOAT_CYCLES_PER_VECTOR (1)  ///< ii of the per-channel read, float.
#define AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_FLOAT_PIPE_UP_CYCLES (11)    ///< Its prolog and epilog, per channel.
#define AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_DOUBLE_CYCLES_PER_VECTOR (2) ///< ii of the per-channel read, double.
#define AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_DOUBLE_PIPE_UP_CYCLES (10)   ///< Its prolog and epilog, per channel.
#define AUDIOLIB_DELAYNCHANNELGAIN_ROW_OVERHEAD_CYCLES (43) ///< Fitted, per channel of the per-channel read.
#define AUDIOLIB_DELAYNCHANNELGAIN_PLANAR_LINEAR_CALL_OVERHEAD_CYCLES (78)        ///< Fitted (9 cases).
#define AUDIOLIB_DELAYNCHANNELGAIN_PLANAR_CIRCULAR_CALL_OVERHEAD_CYCLES (97)      ///< Fitted (20 cases).
#define AUDIOLIB_DELAYNCHANNELGAIN_INTERLEAVE_LINEAR_CALL_OVERHEAD_CYCLES (137)   ///< Fitted (5 cases).
#define AUDIOLIB_DELAYNCHANNELGAIN_INTERLEAVE_CIRCULAR_CALL_OVERHEAD_CYCLES (180) ///< Fitted (6 cases).
/// @}

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_delayNChannelGain_exec_ci
 *         and @ref AUDIOLIB_delayNChannelGain_exec_cn.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_delayNChannelGain_exec)(AUDIOLIB_kernelHandle handle,
                                                               void *restrict pIn,
                                                               void *restrict pGain,
                                                               void *restrict pGainStart,
                                                               void *restrict pDelay,
                                                               void *restrict pOut,
                                                               void *restrict pScratch);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_delayNChannelGain_init.
 * @details This function determines the configuration for the streaming engine
 *          based on the sizes saved in the handle by @ref AUDIOLIB_delayNChannelGain_init,
 *          and saves it in the bufPBlock array, so that
 *          @ref AUDIOLIB_delayNChannelGain_exec_ci does not lose cycles
 *          to determine the hardware configuration.
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional
 *                                 information of input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional
 *                                 information of delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional
 *                                 information of output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init
 * parameters
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_init_ci(AUDIOLIB_kernelHandle                      handle,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                                   const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

/*!
 *  @brief Main execution functions of the C7x implementation, one per family. The function declarations conform
 *         to the declaration of @ref AUDIOLIB_delayNChannelGain_exec; init picks one.
 * @details Each copies the input into the delay rows, reads the delayed samples of every channel, multiplies them by
 *          the ramped gain and stores them to the output, and moves the linear history:
 *          - planar / interleave: the data format;
 *          - Linear / Circular: the delay mode (only linear rows move their history, only circular rings wrap);
 *          - (no suffix): every channel has the same delay, so the delayed samples of all channels are one 2D
 *            stream and the gain loop runs once over all output vectors;
 *          - PerChannel: the delays differ (or the one-loop channel index would not be exact), so the delayed
 *            samples are read by one stream per channel.
 *  @param [in]     handle      : Active handle to the kernel
 *  @param [in]     pIn         : Pointer to the input buffer
 *  @param [in]     pGain       : Pointer to this frame's gain per channel
 *  @param [in,out] pGainStart  : Pointer to the ramp start gain per channel
 *  @param [in,out] pDelay      : Pointer to the delay buffer
 *  @param [out]    pOut        : Pointer to the output buffer
 *  @param [in]     pScratch    : Pointer to the scratch buffer (interleaved only)
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinear_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                void *restrict pIn,
                                                                void *restrict pGain,
                                                                void *restrict pGainStart,
                                                                void *restrict pDelay,
                                                                void *restrict pOut,
                                                                void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pGain,
                                                                          void *restrict pGainStart,
                                                                          void *restrict pDelay,
                                                                          void *restrict pOut,
                                                                          void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircular_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pGain,
                                                                  void *restrict pGainStart,
                                                                  void *restrict pDelay,
                                                                  void *restrict pOut,
                                                                  void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pGain,
                                                                            void *restrict pGainStart,
                                                                            void *restrict pDelay,
                                                                            void *restrict pOut,
                                                                            void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pGain,
                                                                    void *restrict pGainStart,
                                                                    void *restrict pDelay,
                                                                    void *restrict pOut,
                                                                    void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pGain,
                                                                              void *restrict pGainStart,
                                                                              void *restrict pDelay,
                                                                              void *restrict pOut,
                                                                              void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pGain,
                                                                      void *restrict pGainStart,
                                                                      void *restrict pDelay,
                                                                      void *restrict pOut,
                                                                      void *restrict pScratch);

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pGain,
                                                                                void *restrict pGainStart,
                                                                                void *restrict pDelay,
                                                                                void *restrict pOut,
                                                                                void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_delayNChannelGain_exec.
 *  @param [in]     handle      : Active handle to the kernel
 *  @param [in]     pIn         : Pointer to the input buffer
 *  @param [in]     pGain       : Pointer to this frame's gain per channel
 *  @param [in,out] pGainStart  : Pointer to the ramp start gain per channel
 *  @param [in,out] pDelay      : Pointer to the delay buffer
 *  @param [out]    pOut        : Pointer to the output buffer
 *  @param [in]     pScratch    : Not used
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
extern AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_exec_cn(AUDIOLIB_kernelHandle handle,
                                                          void *restrict pIn,
                                                          void *restrict pGain,
                                                          void *restrict pGainStart,
                                                          void *restrict pDelay,
                                                          void *restrict pOut,
                                                          void *restrict pScratch);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Function pointer to point to the right execution variant between
    *         @ref AUDIOLIB_delayNChannelGain_exec_cn and
    *         @ref AUDIOLIB_delayNChannelGain_exec_ci.                        */
   pFxnAUDIOLIB_delayNChannelGain_exec execute;

   /*! @brief Mode to choose the type of Delay
    *  mode = 0 for Linear Delay
    *  mode = 1 for Circular Delay                                */
   uint32_t mode;
   uint32_t numSamples;  /**< \brief Number of Samples in Input. */
   uint32_t numChannels; /**< \brief Number of Channels. */
   /*! @brief Interleave factor.
    * interleave = 0 for the data in de-interleave format
    * interleave = 1 for the data in interleave format */
   uint32_t interleave;
   uint32_t equalDelay; /**< \brief 1 when every channel has the same delay. */
   uint32_t delaySize[AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS]; /**< \brief Delay Size for each channel. */
   int32_t  maxDelay;                                               /**< \brief Largest delay of any channel, D_max. */

   int32_t strideInElements;    /**< \brief Stride in Input dimension in elements. */
   int32_t strideOutElements;   /**< \brief Stride in Output dimension in elements. */
   int32_t strideDelayElements; /**< \brief Stride in Delay dimension in elements. */

   /*! @brief Columns of a delay row the write may use before it wraps: the ring length L (circular), or
    *         D_max + numSamples (linear, never wraps). */
   int32_t  delayBuffSize;
   uint32_t delayMask;    /**< \brief Column mask: L - 1 (circular), all ones (linear). */
   int32_t  writeIdx;     /**< \brief Column the next frame is written to: the ring position, or D_max (linear). */
   int32_t  slideVecs;    /**< \brief Vectors of the linear history move per frame (0 for maxDelay 0 or circular). */
   int32_t  slideOffset;  /**< \brief Column the history move reads from: numSamples, or 0 when nothing moves. */
   int32_t  scratchBytes; /**< \brief Scratch size in bytes, see getScratchSize(). */
   int32_t  ringBytes;    /**< \brief Delay row stride in bytes; circular: the ring pDelay is aligned to. */
   /*! @brief This frame's ramp start and step of every channel, {start, step} pairs of the data type (doubles
    *         reserve room for both data types), written before the one-loop read so that it loads one pair per
    *         channel. */
   double rampPairs[2 * AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS] __attribute__((aligned(64)));

   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_PBLOCK_SIZE];

} AUDIOLIB_delayNChannelGain_PrivArgs;

#endif /* AUDIOLIB_DELAYNCHANNELGAIN_IXX_IXX_OXX_PRIV_H_ */
