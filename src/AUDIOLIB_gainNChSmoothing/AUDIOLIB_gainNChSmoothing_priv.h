// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_PRIV_H_
#define AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_gainNChSmoothing.h"

/*!
 * \file
 * \brief Header file for kernel's internal use. For the kernel's interface,
 * please see @ref AUDIOLIB_gainNChSmoothing
 */

/*!
 * @brief Macro to define the size of bufPblock array of
 *        @ref AUDIOLIB_gainNChSmoothing_PrivArgs structure.
 *
 */
#define AUDIOLIB_GAINNCHSMOOTHING_PBLOCK_SIZE (4 * SE_PARAM_SIZE + 3 * SA_PARAM_SIZE)

/// Offset of the fade input template (SE0).
#define AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET (0x0000)
/// Offset of the fade output template (SA0).
#define AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_OFFSET + SE_PARAM_SIZE)
/// Offset of the bypass input template (SE0).
#define AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_DATA_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_OFFSET + SA_PARAM_SIZE)
/// Offset of the bypass output template (SA0).
#define AUDIOLIB_GAINNCHSMOOTHING_SA_BYP_DATA_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_DATA_OFFSET + SE_PARAM_SIZE)
/// Offset of the bypass gain template (SE1).
#define AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_GAIN_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SA_BYP_DATA_OFFSET + SA_PARAM_SIZE)
/// Planar only: fade input template for the second half of the channels (SE1).
#define AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_B_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SE_BYP_GAIN_OFFSET + SE_PARAM_SIZE)
/// Planar only: fade output template for the second half of the channels (SA1).
#define AUDIOLIB_GAINNCHSMOOTHING_SA_FADE_B_OFFSET (AUDIOLIB_GAINNCHSMOOTHING_SE_FADE_B_OFFSET + SE_PARAM_SIZE)

/// Number of rows processed per interleaved fade iteration.
#define AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS (4)

/// @brief Relative tolerance for treating two gains as equal.
#define AUDIOLIB_GAINNCHSMOOTHING_GAIN_RTOL (1e-6f)

/// @brief Absolute tolerance for treating two gains as equal.
#define AUDIOLIB_GAINNCHSMOOTHING_GAIN_ATOL (1e-8f)

/// @brief Smallest gain used in the SYMMETRIC ratio, so a gain of 0 works (-200 dB).
#define AUDIOLIB_GAINNCHSMOOTHING_GAIN_FLOOR (1e-10f)

/// @brief Number of float lanes in one C7x vector.
#define AUDIOLIB_GAINNCHSMOOTHING_LANES_F32                                                                            \
   ((uint32_t) c7x::element_count_of<c7x::make_full_vector<float>::type>::value)

/*!
 * @brief Index into AUDIOLIB_gainNChSmoothing_PrivArgs::execute.
 * @details Values 0 and 1, so the convergence test can be used directly as the index.
 */
typedef enum {
   AUDIOLIB_GAINNCHSMOOTHING_EXEC_RAMP      = 0, ///< At least one channel is still fading.
   AUDIOLIB_GAINNCHSMOOTHING_EXEC_CONVERGED = 1, ///< Every channel is on its target.
   AUDIOLIB_GAINNCHSMOOTHING_NUM_EXEC_VARIANTS   ///< Table size.
} AUDIOLIB_GAINNCHSMOOTHING_execVariant;

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_gainNChSmoothing_exec.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_gainNChSmoothing_exec)(AUDIOLIB_kernelHandle handle,
                                                              void *restrict pIn,
                                                              void *restrict pOut);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_gainNChSmoothing_init.
 *
 * @details Builds the SE/SA templates for the buffer layout and stores them in bufPblock,
 *          works out the loop counts (numOuter, numInner, bypassIters), fills laneOffset and
 *          sets laneTarget to unity gain.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_init_ci(AUDIOLIB_kernelHandle                     handle,
                                                  const AUDIOLIB_gainNChSmoothing_InitArgs *pKerInitArgs);

/*!
 * @brief C7x part of @ref AUDIOLIB_gainNChSmoothing_set: fills the gain tables and picks
 *        the fade and bypass kernels.
 *
 * @param [in]  handle         Active handle to the kernel
 * @param [in]  fadeType       @ref AUDIOLIB_gainNChSmoothing_fadeType.
 * @param [out] pRampFxn       Kernel for execute[RAMP].
 * @param [out] pConvergedFxn  Kernel for execute[CONVERGED].
 *
 * @tparam dataType Sample data type.
 *
 * @return Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_gainNChSmoothing_set_ci(AUDIOLIB_kernelHandle               handle,
                                                 uint8_t                             fadeType,
                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pRampFxn,
                                                 pFxnAUDIOLIB_gainNChSmoothing_exec *pConvergedFxn);

/*!
 * @brief SYMMETRIC fade for interleaved buffers, C7x implementation.
 * @details Each vector lane is one channel. Four rows are processed per iteration.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSymmetric_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief SMOOTH fade for interleaved buffers, C7x implementation.
 * @details Each vector lane is one channel. Four rows are processed per iteration.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingLaneSmooth_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief SYMMETRIC fade for planar buffers, C7x implementation.
 * @details Two channels at a time: the first half on SE0/SA0, the second half on SE1/SA1.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSymmetric_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief SMOOTH fade for planar buffers, C7x implementation.
 * @details Two channels at a time: the first half on SE0/SA0, the second half on SE1/SA1.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingPlanarSmooth_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief Bypass for both layouts: multiplies every channel by its target gain. Used once
 *        every channel has reached its target.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingBypass_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief Execute function for the NATC implementation of the SYMMETRIC fade.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingSymmetric_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief Execute function for the NATC implementation of the SMOOTH fade.
 *
 * @tparam dataType     Sample data type.
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pIn     Pointer to buffer holding the input buffer
 * @param [out] pOut    Pointer to buffer holding the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS
AUDIOLIB_gainNChSmoothingSmooth_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 * @details The per-channel arrays are vector-aligned so the C7x code can load full vectors.
 */
typedef struct {
   /*! @brief Exec functions: [RAMP] while fading, [CONVERGED] once every channel is on its target. */
   pFxnAUDIOLIB_gainNChSmoothing_exec execute[AUDIOLIB_GAINNCHSMOOTHING_NUM_EXEC_VARIANTS];
   /** @brief Fade samples left on the slowest channel; 0 once every channel is on its target.
    *         SMOOTH: samples until the gap is within tolerance, worked out in set(). */
   uint32_t maxRemainingFadeSamples;
   /** @brief Number of channels in the buffer. */
   uint32_t numChannels;

   /** @brief Number of samples per channel in one frame. */
   uint32_t numSamples;
   /** @brief Stride between consecutive rows in the input buffer, in elements. */
   uint32_t strideInElements;
   /** @brief Stride between consecutive rows in the output buffer, in elements. */
   uint32_t strideOutElements;
   /** @brief The implementation style to use. See @ref AUDIOLIB_FUNCTION_STYLE for options. */
   int8_t funcStyle;
   /** @brief The audio sampling rate in Hz (e.g., 48000). */
   float samplingRate;
   /** @brief Specifies the data format: 1 for interleaved, 0 for non-interleaved (planar). */
   uint8_t isInterleaved;
   /** @brief A copy of the last-set runtime arguments. */
   AUDIOLIB_gainNChSmoothing_SetArgs setArgs;
   /** @brief SMOOTH: coefficient exp(-1 / (fs * tau)); the distance to the target shrinks by it every sample. */
   float smoothingCoeff;
   /** @brief Optimized only: outer loop count (interleaved: channel blocks, planar: channel pairs). */
   uint32_t numOuter;
   /** @brief Optimized only: inner fade loop count. */
   uint32_t numInner;
   /** @brief Optimized only: number of vectors in the bypass loop. */
   uint32_t bypassIters;
   /** @brief Per-channel running gain, carried from one exec() to the next. */
   float currentGain[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Per-channel gain the fade moves toward, from SetArgs::gain. */
   float targetGain[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief SYMMETRIC: per-channel gain ratio applied every sample. */
   float gainStep[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief SYMMETRIC: per-channel samples left in the fade; 0 once on the target. */
   int32_t remainingFadeSamples[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS]
       __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /* Optimized only: powers of the per-sample factor (gainStep or smoothingCoeff), filled by set_ci. */
   /** @brief Per channel: factor over one frame. */
   float framePow[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Interleaved: starting factor of each of the four row chains. */
   float rowPow[AUDIOLIB_GAINNCHSMOOTHING_ROW_CHAINS][AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS]
       __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Interleaved: factor over four rows. */
   float rowAdv[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Planar: factor for each lane of a vector. */
   float lanePow[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS][AUDIOLIB_GAINNCHSMOOTHING_LANES_F32]
       __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Planar: factor over one vector. */
   float blockPow[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS];
   /** @brief Target gains as vectors: interleaved, one per channel (fade and bypass kernels);
    *         planar, each channel's gain repeated L times (bypass kernel's SE1 stream). */
   float laneTarget[AUDIOLIB_GAINNCHSMOOTHING_MAX_NUM_CHANNELS * AUDIOLIB_GAINNCHSMOOTHING_LANES_F32]
       __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief Planar: lane index 0..L-1, used for the SYMMETRIC fade count. */
   int32_t laneOffset[AUDIOLIB_GAINNCHSMOOTHING_LANES_F32] __attribute__((aligned(AUDIOLIB_L2DATA_ALIGNMENT)));
   /** @brief A raw buffer to store pre-calculated SE/SA hardware templates. */
   uint8_t bufPblock[AUDIOLIB_GAINNCHSMOOTHING_PBLOCK_SIZE];
} AUDIOLIB_gainNChSmoothing_PrivArgs;

#endif /* AUDIOLIB_GAINNCHSMOOTHING_IXX_OXX_PRIV_H_ */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_gainNChSmoothing_priv.h                          */
/* ======================================================================== */
