// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_smoothedDelayNChannel.h"

/*!
 * @brief Size in bytes of the bufPblock array of @ref AUDIOLIB_smoothedDelayNChannel_PrivArgs (six SE
 *        and six SA templates).
 */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_PBLOCK_SIZE (6 * SE_PARAM_SIZE + 6 * SA_PARAM_SIZE)

/** @brief Number of float32 lanes in one full C7x vector, derived from the device-native vector
 *         type (vector-length agnostic; no device fork). */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_LANES_F32                                                                       \
   ((uint32_t) c7x::element_count_of<c7x::make_full_vector<float>::type>::value)

/** @brief Size in bytes of one full C7x vector. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES (AUDIOLIB_SMOOTHEDDELAYNCHANNEL_LANES_F32 * (uint32_t) sizeof(float))

/** @brief Bytes of the fadeLanePow array: the widest C7x vector (512 bits). A literal, not VEC_BYTES, as
 *         static analysis cannot evaluate the template and would see an array of size 0. */
#define AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_LANE_BYTES (64U)
static_assert(AUDIOLIB_SMOOTHEDDELAYNCHANNEL_VEC_BYTES <= AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_LANE_BYTES,
              "fadeLanePow must hold one full vector");

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_smoothedDelayNChannel_exec (the type of the
 *         natural C and optimized execute functions, planar and interleaved).
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_smoothedDelayNChannel_exec)(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pDelay,
                                                                   void *restrict pOut,
                                                                   void *restrict pScratch);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayNChannel_init.
 *
 * @details This function determines the configuration for the streaming engine
 *          hardware resources based on the function call parameters,
 *          and the configuration is saved in bufPBlock array. In the kernel
 *          call sequence, @ref AUDIOLIB_smoothedDelayNChannel_planar_exec_ci would be
 *          called later independently by the application. When
 *          @ref AUDIOLIB_smoothedDelayNChannel_planar_exec_ci runs, it merely retrieves
 *          the configuration from the bufPBlock and uses it to set up the
 *          hardware resources. This arrangement is so that
 *          @ref AUDIOLIB_smoothedDelayNChannel_planar_exec_ci does not lose cycles
 *          to determine the hardware configuration.
 *
 * @tparam dataType  Sample data type.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional
 *                                 information of non-interleaved input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional
 *                                 information of delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional
 *                                 information of non-interleaved output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init
 * parameters
 *
 *  @retval AUDIOLIB_SUCCESS             Templates stored.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED mode is neither linear nor circular.
 *
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_init_ci(AUDIOLIB_kernelHandle                          handle,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                       const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                       const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel (if data in interleave format).
 *         The function declaration conforms to the declaration of
 *         @ref AUDIOLIB_smoothedDelayNChannel_init.
 *
 * @details Same as @ref AUDIOLIB_smoothedDelayNChannel_init_ci, plus the
 *          templates that deinterleave the input into the delay buffer and
 *          interleave the output staging rows into the output buffer, for
 *          @ref AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci.
 *
 * @tparam dataType  Sample data type.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional
 *                                 information of interleaved input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional
 *                                 information of delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional
 *                                 information of interleaved output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init
 * parameters
 *
 *  @retval AUDIOLIB_SUCCESS               Templates stored.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED   mode is neither linear nor circular.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION the output staging rows do not cover the transposed
 *                                         output read (defensive; not reachable after init).
 *
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayNChannel_interleave_init_ci(AUDIOLIB_kernelHandle                          handle,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsIn,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsDelay,
                                                  const AUDIOLIB_bufParams2D_t                  *bufParamsOut,
                                                  const AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs);

/*!
 *  @brief This function is the main execution function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayNChannel_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the non-interleaved input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer
 *  @param [out] pOut        : Pointer to buffer holding the non-interleaved output buffer
 *  @param [in]  pScratch    : Pointer to buffer holding the scratch buffer (cross-fade weights)
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 */
template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_planar_exec_ci(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pIn,
                                                              void *restrict pDelay,
                                                              void *restrict pOut,
                                                              void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the C7x
 *         implementation of the kernel (if data in interleave format).
 *         The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayNChannel_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the interleaved input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer (non-interleaved)
 *  @param [out] pOut        : Pointer to buffer holding the interleaved output buffer
 *  @param [in]  pScratch    : Pointer to buffer holding the scratch buffer (cross-fade
 *                             weights and output staging rows in de-interleave format)
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 */
template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pDelay,
                                                                  void *restrict pOut,
                                                                  void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel (if data in interleave format).
 *         The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayNChannel_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the interleaved input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer (non-interleaved)
 *  @param [out] pOut        : Pointer to buffer holding the interleaved output buffer
 *  @param [in]  pScratch    : Scratch buffer; not used by the natural C kernel
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType, uint32_t MODE>
extern AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn(AUDIOLIB_kernelHandle handle,
                                                                         void *restrict pIn,
                                                                         void *restrict pDelay,
                                                                         void *restrict pOut,
                                                                         void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayNChannel_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *  @param [in]  pScratch    : Scratch buffer; not used by the natural C kernel
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType, uint32_t MODE>
extern AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_exec_cn(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pIn,
                                                              void *restrict pDelay,
                                                              void *restrict pOut,
                                                              void *restrict pScratch);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Execute function chosen by @ref AUDIOLIB_smoothedDelayNChannel_init for the function
    *         style, data format and mode: AUDIOLIB_smoothedDelayNChannel_exec_cn(),
    *         AUDIOLIB_smoothedDelayNChannel_interleave_exec_cn(),
    *         AUDIOLIB_smoothedDelayNChannel_planar_exec_ci() or
    *         AUDIOLIB_smoothedDelayNChannel_interleave_exec_ci(). */
   pFxnAUDIOLIB_smoothedDelayNChannel_exec execute;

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
   uint32_t delayBuffSize; /**< \brief Length of each delay row in elements (the ring length in circular mode). */
   uint32_t elemSize;      /**< \brief Bytes per sample: 4 for float, 8 for double. */

   int32_t strideInElements;    /**< \brief Stride in Input dimension in elements. */
   int32_t strideOutElements;   /**< \brief Stride in Output dimension in elements. */
   int32_t strideDelayElements; /**< \brief Stride in Delay dimension in elements. */

   /*! @brief Row index of the frame's first sample in every delay row; sample k of the frame
    *         (k in [-maxDelay, numSamples)) of channel ch is at
    *         pDelay[ch * strideDelayElements + ((writeIdx + k) & delayMask)]. Linear: maxDelay,
    *         fixed (the history is shifted to the start of the row at the end of every frame).
    *         Circular: advanced by numSamples every frame. All channels share it. */
   int32_t  writeIdx;
   uint32_t delayMask;   /**< \brief Row index mask: ~0 linear, ring length - 1 circular. */
   int32_t  maxDelay;    /**< \brief Longest delay any channel can take, in samples. */
   int32_t  weightElems; /**< \brief Weight table length: numSamples rounded up to a quad of vectors. */
   int32_t  outRows;     /**< \brief Rows of the output staging buffer (interleaved only), 0 for planar data. */
   uint32_t scratchSize; /**< \brief Bytes of scratch exec() needs, see getScratchSize(). */

   int32_t samplingRate; /**< \brief The audio sampling rate in Hz. */
   double  coeff;        /**< \brief Cross-fade one-pole coefficient, k; 1 switches delays in one sample. */
   double  oldWeight;    /**< \brief Weight of the prevDelay taps at the end of the last frame; 0 when no fade runs.
                              Double so that a float kernel's weight is held exactly. */
   uint8_t fadingDone;   /**< \brief 1 when no cross-fade runs (Audio Weaver fadingDone). */
   uint8_t targetPending; /**< \brief 1 when set() gave a target delay during a fade that differs from currentDelay:
                               the next fade starts when the running one ends. Computed in set(), read by exec. */

   AUDIOLIB_smoothedDelayNChannel_SetArgs setArgs; /**< \brief A copy of the last-set runtime arguments. */

   /** @brief Delay being faded out, per channel. Vector-aligned: the fade end copies it with int32 vectors. */
   int32_t prevDelay[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Delay being faded in, per channel. Vector-aligned: the fade end copies it with int32 vectors. */
   int32_t currentDelay[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Delay from the last set(), per channel. Vector-aligned: the fade end copies it with int32 vectors. */
   int32_t targetDelay[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));

   /*
    * Cross-fade powers, filled by set() in double precision. With c = 1 - k, the shared weight of a
    * fading frame is the closed form weight[t] = weight0 * c^(t+1), evaluated by four independent
    * chains, one per vector of a quad (c^(4L) per quad).
    */
   /** @brief Per lane l: c^(l+1), the weight decay of the first vector, one vector of the kernel's data
    *         type (float or double lanes). Vector-aligned. */
   uint8_t fadeLanePow[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_FADE_LANE_BYTES] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   double  fadeVecStep;  /**< \brief c^L: advances a chain from vector 4q + j to vector 4q + j + 1. */
   double  fadeQuadStep; /**< \brief c^(4L): advances a chain by one quad of vectors. */
   double  fadeFramePow; /**< \brief c^N: the weight decay over a whole frame, for the end-of-frame weight. */

   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_PBLOCK_SIZE]
       __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));

} AUDIOLIB_smoothedDelayNChannel_PrivArgs;

#endif /* AUDIOLIB_SMOOTHEDDELAYNCHANNEL_IXX_IXX_OXX_PRIV_H_ */
