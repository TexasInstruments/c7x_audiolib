// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_smoothedDelayMixer.h"

/*!
 * @brief Size in bytes of the bufPblock array of @ref AUDIOLIB_smoothedDelayMixer_PrivArgs (seven SE
 *        and seven SA templates).
 */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_PBLOCK_SIZE (7 * SE_PARAM_SIZE + 7 * SA_PARAM_SIZE)

/** @brief Number of float32 lanes in one full C7x vector, derived from the device-native vector type. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F32 ((uint32_t) c7x::element_count_of<c7x::make_full_vector<float>::type>::value)

/** @brief Number of float64 lanes in one full C7x vector, derived from the device-native vector type. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F64 ((uint32_t) c7x::element_count_of<c7x::make_full_vector<double>::type>::value)

/** @brief Size in bytes of one full C7x vector. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_VEC_BYTES (AUDIOLIB_SMOOTHEDDELAYMIXER_LANES_F32 * (uint32_t) sizeof(float))

/** @brief Bytes of a per-lane power array: the widest C7x vector (512 bits). A literal, as static analysis
 *         cannot evaluate the template and would see an array of size 0. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_LANE_POW_BYTES (64U)
static_assert(AUDIOLIB_SMOOTHEDDELAYMIXER_VEC_BYTES <= AUDIOLIB_SMOOTHEDDELAYMIXER_LANE_POW_BYTES,
              "a lane power array must hold one full vector");

/** @brief Keeps a path index inside the per-path arrays even under speculative execution (Klocwork
 *         SPECTRE.VARIANT1); init() already bounds it, so the mask never changes a valid index. */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_PATH_MASK ((uint32_t) AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS - 1U)
static_assert((((uint32_t) AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS) & AUDIOLIB_SMOOTHEDDELAYMIXER_PATH_MASK) == 0U,
              "the path mask needs a power-of-two path count");

/** @brief Path index m * inChannels + i, masked to the per-path arrays (see the mask above). */
static inline int32_t AUDIOLIB_smoothedDelayMixer_pathIdx(int32_t m, int32_t inChannels, int32_t i)
{
   return (int32_t) (((uint32_t) ((m * inChannels) + i)) & AUDIOLIB_SMOOTHEDDELAYMIXER_PATH_MASK);
}

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_smoothedDelayMixer_exec (the type of the
 *         natural C execute functions, planar and interleaved).
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_smoothedDelayMixer_exec)(AUDIOLIB_kernelHandle handle,
                                                                void *restrict pIn,
                                                                void *restrict pDelay,
                                                                void *restrict pOut,
                                                                void *restrict pScratch);

/*!
 *  @brief This function is the initialization function for the C7x implementation of the kernel
 *         (de-interleaved data). It stores the SE/SA templates in bufPblock, so that exec does not
 *         spend cycles on the hardware configuration.
 *
 * @tparam dataType  Sample data type.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional information of the input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional information of the delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional information of the output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init parameters
 *
 *  @retval AUDIOLIB_SUCCESS             Templates stored.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED mode is neither linear nor circular.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_init_ci(AUDIOLIB_kernelHandle                       handle,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                                    const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                                    const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

/*!
 *  @brief This function is the initialization function for the C7x implementation of the kernel
 *         (interleaved data). It stores the SE/SA templates in bufPblock, so that exec does not
 *         spend cycles on the hardware configuration.
 *
 * @details Same as @ref AUDIOLIB_smoothedDelayMixer_init_ci, plus the templates that de-interleave the
 *          input into the delay rows and interleave the output staging rows into the output buffer,
 *          for @ref AUDIOLIB_smoothedDelayMixer_interleave_exec_ci.
 *
 * @tparam dataType  Sample data type.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  bufParamsIn    :  Pointer to the structure containing dimensional information of the input buffer
 *  @param [in]  bufParamsDelay :  Pointer to the structure containing dimensional information of the delay buffer
 *  @param [in]  bufParamsOut   :  Pointer to the structure containing dimensional information of the output buffer
 *  @param [in]  pKerInitArgs   :  Pointer to the structure holding init parameters
 *
 *  @retval AUDIOLIB_SUCCESS             Templates stored.
 *  @retval AUDIOLIB_ERR_NOT_IMPLEMENTED mode is neither linear nor circular.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_smoothedDelayMixer_interleave_init_ci(AUDIOLIB_kernelHandle                       handle,
                                               const AUDIOLIB_bufParams2D_t               *bufParamsIn,
                                               const AUDIOLIB_bufParams2D_t               *bufParamsDelay,
                                               const AUDIOLIB_bufParams2D_t               *bufParamsOut,
                                               const AUDIOLIB_smoothedDelayMixer_InitArgs *pKerInitArgs);

/*!
 *  @brief This function is the main execution function for the C7x implementation of the kernel
 *         (de-interleaved data). The function declaration conforms to the declaration of
 *         @ref AUDIOLIB_smoothedDelayMixer_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *  @param [in]  pScratch    : Scratch buffer of @ref AUDIOLIB_smoothedDelayMixer_getScratchSize bytes
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_planar_exec_ci(AUDIOLIB_kernelHandle handle,
                                                           void *restrict pIn,
                                                           void *restrict pDelay,
                                                           void *restrict pOut,
                                                           void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the C7x implementation of the kernel
 *         (interleaved data). The function declaration conforms to the declaration of
 *         @ref AUDIOLIB_smoothedDelayMixer_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the interleaved input buffer
 *  @param [in]  pDelay      : Pointer to buffer holding the delay buffer (non-interleaved)
 *  @param [out] pOut        : Pointer to buffer holding the interleaved output buffer
 *  @param [in]  pScratch    : Scratch buffer of @ref AUDIOLIB_smoothedDelayMixer_getScratchSize bytes
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType, uint32_t MODE>
AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_exec_ci(AUDIOLIB_kernelHandle handle,
                                                               void *restrict pIn,
                                                               void *restrict pDelay,
                                                               void *restrict pOut,
                                                               void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel (if data in interleave format).
 *         The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayMixer_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR.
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
extern AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_interleave_exec_cn(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pDelay,
                                                                      void *restrict pOut,
                                                                      void *restrict pScratch);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_smoothedDelayMixer_exec.
 *
 * @tparam dataType  Sample data type.
 * @tparam MODE      Delay mode, @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR or
 *                   @ref AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR.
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
extern AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_exec_cn(AUDIOLIB_kernelHandle handle,
                                                           void *restrict pIn,
                                                           void *restrict pDelay,
                                                           void *restrict pOut,
                                                           void *restrict pScratch);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Execute function chosen by @ref AUDIOLIB_smoothedDelayMixer_init for the function style,
    *         data format, data type and mode: AUDIOLIB_smoothedDelayMixer_exec_cn(),
    *         AUDIOLIB_smoothedDelayMixer_interleave_exec_cn(), AUDIOLIB_smoothedDelayMixer_planar_exec_ci()
    *         or AUDIOLIB_smoothedDelayMixer_interleave_exec_ci(). */
   pFxnAUDIOLIB_smoothedDelayMixer_exec execute;

   /*! @brief Mode to choose the type of Delay
    *  mode = 0 for Linear Delay
    *  mode = 1 for Circular Delay                                */
   uint32_t mode;

   uint32_t numSamples;   /**< \brief Number of Samples in Input. */
   uint32_t inChannels;   /**< \brief Number of Input Channels, N. */
   uint32_t outChannels;  /**< \brief Number of Output Channels, M. */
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
    *         (k in [-maxDelay, numSamples)) of input channel ch is at
    *         pDelay[ch * strideDelayElements + ((writeIdx + k) & delayMask)]. Linear: maxDelay,
    *         fixed (the history is shifted to the start of the row at the end of every frame).
    *         Circular: advanced by numSamples every frame. All channels share it. */
   int32_t  writeIdx;
   uint32_t delayMask; /**< \brief Row index mask: ~0 linear, ring length - 1 circular. */
   int32_t  maxDelay;  /**< \brief Longest delay any path can take, in samples. */

   int32_t  weightElems; /**< \brief Fade weight table length: numSamples rounded up to a quad of vectors. */
   int32_t  tapElems;    /**< \brief Scratch tap row length: numSamples rounded up to a vector. */
   int32_t  outRows;     /**< \brief Rows of the output staging buffer (interleaved only), 0 for planar data. */
   uint32_t scratchSize; /**< \brief Bytes of scratch exec() needs, see getScratchSize(); 0 for natural C. */

   int32_t samplingRate; /**< \brief The audio sampling rate in Hz. */
   double  coeffDelay;   /**< \brief Delay cross-fade one-pole coefficient, k_d; 1 switches delays in one sample. */
   double  coeffGain;    /**< \brief Gain one-pole coefficient, k_g; 1 switches gains in one sample. */
   double  oldWeight;    /**< \brief Weight of the prevDelay taps at the end of the last frame; 0 when no fade runs.
                              Double so that a float kernel's weight is held exactly. */
   uint8_t fadingDone;    /**< \brief 1 when no cross-fade runs (Audio Weaver fadingDone). */
   uint8_t targetPending; /**< \brief 1 when set() gave a target delay during a fade that differs from currentDelay:
                               the next fade starts when the running one ends. Computed in set(), read by exec. */

   AUDIOLIB_smoothedDelayMixer_SetArgs setArgs; /**< \brief A copy of the last-set runtime arguments. */

   /** @brief Delay being faded out, per path (m * inChannels + i). Vector-aligned: the fade end copies it with
    *         int32 vectors. */
   int32_t prevDelay[AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Delay being faded in, per path. Vector-aligned. */
   int32_t currentDelay[AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Delay from the last set(), per path. Vector-aligned. */
   int32_t targetDelay[AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Running gain, per path. Double so that a float kernel's gain is held exactly. */
   double currentGain[AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS];
   /** @brief Gain from the last set(), per path. */
   double targetGain[AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_PATHS];

   /*
    * Closed-form powers for the optimized kernel, filled by set() in double precision. With c = 1 - k, a
    * frame's delay fade weight is w[t] = w0 * c_d^(t+1) and a path's gain is g[t] = G + (g0 - G) * c_g^(t+1),
    * both evaluated by four independent chains, one per vector of a quad (c^(4L) per quad).
    */
   /** @brief Per lane l: c_d^(l+1), one vector of the kernel's data type. Vector-aligned. */
   uint8_t fadeLanePow[AUDIOLIB_SMOOTHEDDELAYMIXER_LANE_POW_BYTES] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   double  fadeVecStep;  /**< \brief c_d^L: from vector 4q + j to vector 4q + j + 1. */
   double  fadeQuadStep; /**< \brief c_d^(4L): one quad of vectors. */
   double  fadeFramePow; /**< \brief c_d^N: the weight decay over a whole frame. */
   /** @brief Per lane l: c_g^(l+1), one vector of the kernel's data type. Vector-aligned. */
   uint8_t gainLanePow[AUDIOLIB_SMOOTHEDDELAYMIXER_LANE_POW_BYTES] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   double  gainVecStep;  /**< \brief c_g^L. */
   double  gainQuadStep; /**< \brief c_g^(4L). */
   double  gainFramePow; /**< \brief c_g^N: the gain decay over a whole frame. */

   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_PBLOCK_SIZE] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));

} AUDIOLIB_smoothedDelayMixer_PrivArgs;

/** @brief Relative and absolute tolerance under which a ramping gain counts as arrived (as gainNChTrimSmoothing). */
#define AUDIOLIB_SMOOTHEDDELAYMIXER_GAIN_RTOL (1.0e-6)
#define AUDIOLIB_SMOOTHEDDELAYMIXER_GAIN_ATOL (1.0e-8)

/** @brief The gain at a frame end: snapped to the target once within tolerance, so the path turns steady. */
static inline double AUDIOLIB_smoothedDelayMixer_gainSettle(double gain, double target)
{
   const double diff = (gain > target) ? (gain - target) : (target - gain);
   const double mag  = (target < 0.0) ? -target : target;
   return (diff <= (AUDIOLIB_SMOOTHEDDELAYMIXER_GAIN_ATOL + (AUDIOLIB_SMOOTHEDDELAYMIXER_GAIN_RTOL * mag))) ? target : gain;
}

#endif /* AUDIOLIB_SMOOTHEDDELAYMIXER_IXX_IXX_OXX_PRIV_H_ */
