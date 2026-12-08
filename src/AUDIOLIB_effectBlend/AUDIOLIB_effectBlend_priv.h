// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/********************************************************************************
 *  @file     AUDIOLIB_effectBlend_priv.h
 *
 *  @brief    Private parameters and internal functions of AUDIOLIB_effectBlend
 *
 *  @version  0.1 - Dec 2026 : Initial Version
 *
 ********************************************************************************/

#ifndef AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_effectBlend.h"

/*!
 * \file
 * \brief Header file for kernel's internal use. For the kernel's interface,
 * please see @ref AUDIOLIB_effectBlend
 */

/*!
 * @brief Size of the bufPblock array of @ref AUDIOLIB_effectBlend_PrivArgs: dry/wet SE and output SA
 *        templates of the constant-gain and the ramp loops, plus the SA template of the gain ramp.
 */
#define AUDIOLIB_EFFECTBLEND_PBLOCK_SIZE (4 * SE_PARAM_SIZE + 3 * SA_PARAM_SIZE)

/*! @brief bufPblock offset of the constant-gain dry SE template. */
#define AUDIOLIB_EFFECTBLEND_SE_DRY_CONST_OFFSET (0)
/*! @brief bufPblock offset of the constant-gain wet SE template. */
#define AUDIOLIB_EFFECTBLEND_SE_WET_CONST_OFFSET (AUDIOLIB_EFFECTBLEND_SE_DRY_CONST_OFFSET + SE_PARAM_SIZE)
/*! @brief bufPblock offset of the constant-gain output SA template. */
#define AUDIOLIB_EFFECTBLEND_SA_OUT_CONST_OFFSET (AUDIOLIB_EFFECTBLEND_SE_WET_CONST_OFFSET + SE_PARAM_SIZE)
/*! @brief bufPblock offset of the ramp dry SE template. */
#define AUDIOLIB_EFFECTBLEND_SE_DRY_RAMP_OFFSET (AUDIOLIB_EFFECTBLEND_SA_OUT_CONST_OFFSET + SA_PARAM_SIZE)
/*! @brief bufPblock offset of the ramp wet SE template. */
#define AUDIOLIB_EFFECTBLEND_SE_WET_RAMP_OFFSET (AUDIOLIB_EFFECTBLEND_SE_DRY_RAMP_OFFSET + SE_PARAM_SIZE)
/*! @brief bufPblock offset of the ramp output SA template. */
#define AUDIOLIB_EFFECTBLEND_SA_OUT_RAMP_OFFSET (AUDIOLIB_EFFECTBLEND_SE_WET_RAMP_OFFSET + SE_PARAM_SIZE)
/*! @brief bufPblock offset of the SA template that walks the gain ramp buffer. */
#define AUDIOLIB_EFFECTBLEND_SA_GAIN_RAMP_OFFSET (AUDIOLIB_EFFECTBLEND_SA_OUT_RAMP_OFFSET + SA_PARAM_SIZE)

/*! @brief Bytes of the gain ramp buffer: dry gains in the first half, wet gains in the second half. */
#define AUDIOLIB_EFFECTBLEND_GAIN_SCRATCH_BYTES (4096)

/*! @brief Largest vector size in bytes over all supported devices (512-bit). */
#define AUDIOLIB_EFFECTBLEND_MAX_VECTOR_BYTES (64)

/*! @brief Upper bound of smoothingTime in ms. */
#define AUDIOLIB_EFFECTBLEND_MAX_SMOOTHING_TIME_MS (1000.0f)

/*! @brief Lane of a gain quad (dry[n], wet[n], wet[n + 1], dry[n + 1]) holding dry[n]. */
#define AUDIOLIB_EFFECTBLEND_QUAD_DRY0_LANE (0U)
/*! @brief Lane of a gain quad holding dry[n + 1]. Written by the gain ramp, read by the interleaved mix. */
#define AUDIOLIB_EFFECTBLEND_QUAD_DRY1_LANE (3U)

/*! @brief Distance to the target below which a running gain is held at the target. */
#define AUDIOLIB_EFFECTBLEND_GAIN_EPSILON (1e-6)

/*!
 *  @brief Function pointer type of every exec variant. It matches @ref AUDIOLIB_effectBlend_exec.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_effectBlend_exec)(AUDIOLIB_kernelHandle handle,
                                                         void *restrict pDry,
                                                         void *restrict pWet,
                                                         void *restrict pOut);

/*!
 * @brief Execute function for the natural C implementation of the kernel.
 *
 * @tparam dataType     Sample data type (float or double).
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pDry    Pointer to the dry input buffer
 * @param [in]  pWet    Pointer to the wet input buffer
 * @param [out] pOut    Pointer to the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_cn(AUDIOLIB_kernelHandle handle,
                                             void *restrict pDry,
                                             void *restrict pWet,
                                             void *restrict pOut);

/*!
 * @brief Init function for the optimized implementation: derives the loop geometry and stores the
 *        SE/SA templates in bufPblock.
 *
 * @tparam dataType     Sample data type (float or double).
 * @param [in]  handle  Active handle to the kernel; the buffer geometry must already be stored in it
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType> AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_ci(AUDIOLIB_kernelHandle handle);

/*!
 * @brief Execute function for the optimized implementation of the kernel.
 * @details Converged gains run one constant-gain loop. Otherwise the frame is processed in chunks
 *          that fit the gain buffer: a ramp loop writes the dry and wet gains of the chunk, then a
 *          mix loop applies them.
 *
 * @tparam dataType     Sample data type (float or double).
 * @param [in]  handle  Active handle to the kernel
 * @param [in]  pDry    Pointer to the dry input buffer
 * @param [in]  pWet    Pointer to the wet input buffer
 * @param [out] pOut    Pointer to the output buffer
 *
 * @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_ci(AUDIOLIB_kernelHandle handle,
                                             void *restrict pDry,
                                             void *restrict pWet,
                                             void *restrict pOut);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Gain ramp buffer of the optimized path. First member, so it inherits the handle alignment. */
   uint8_t gainScratch[AUDIOLIB_EFFECTBLEND_GAIN_SCRATCH_BYTES];
   /*! @brief Exec variant selected by @ref AUDIOLIB_effectBlend_init. */
   pFxnAUDIOLIB_effectBlend_exec execute;
   /*! @brief The implementation style to use. See @ref AUDIOLIB_FUNCTION_STYLE for options. */
   int8_t funcStyle;
   /*! @brief Element data type of all three buffers. */
   uint32_t dataType;
   /*! @brief The audio sampling rate in Hz. */
   float samplingRate;
   /*! @brief Data format: 1 for interleaved, 0 for non-interleaved (planar). */
   uint8_t isInterleaved;
   /*! @brief Elements along the fastest-varying axis (bufParams dim_x).
    *         Planar: samples per channel. Interleaved: channels per sample frame. */
   uint32_t numCols;
   /*! @brief Number of rows (bufParams dim_y). Planar: channels. Interleaved: samples. */
   uint32_t numRows;
   /*! @brief Stride between consecutive rows of the dry buffer, in elements. */
   uint32_t strideDryElements;
   /*! @brief Stride between consecutive rows of the wet buffer, in elements. */
   uint32_t strideWetElements;
   /*! @brief Stride between consecutive rows of the output buffer, in elements. */
   uint32_t strideOutElements;
   /*! @brief Last runtime parameters applied by @ref AUDIOLIB_effectBlend_set. */
   AUDIOLIB_effectBlend_SetArgs setArgs;
   /*! @brief Running dry gain, carried across exec calls. */
   double currentGainDry;
   /*! @brief Running wet gain, carried across exec calls. */
   double currentGainWet;
   /*! @brief Dry gain the smoother moves toward. */
   double targetGainDry;
   /*! @brief Wet gain the smoother moves toward. */
   double targetGainWet;
   /*! @brief One-pole smoothing coefficient alpha; 0 when smoothingTime is 0. */
   double smoothingCoefficient;
   /*! @brief Dry decay of each ramp vector lane, stored as dataType. Planar: alpha^(j + 1) for lane j.
    *         Interleaved: alpha^(j / 2 + 1) at the dry lanes of each gain quad, 0 at the wet lanes. */
   uint8_t lanePowersDry[AUDIOLIB_EFFECTBLEND_MAX_VECTOR_BYTES];
   /*! @brief Wet decay of each ramp vector lane, stored as dataType; the interleaved dry lanes hold 0. */
   uint8_t lanePowersWet[AUDIOLIB_EFFECTBLEND_MAX_VECTOR_BYTES];
   /*! @brief Interleaved: target gain of each lane of a gain quad vector, stored as dataType. */
   uint8_t rampTargets[AUDIOLIB_EFFECTBLEND_MAX_VECTOR_BYTES];
   /*! @brief alpha^(samples per ramp vector): L planar, L / 2 interleaved (L = lanes per vector). */
   double vectorFactor;
   /*! @brief alpha^(2L): decay advanced by one ramp-loop iteration (two vectors). */
   double ramp2Factor;
   /*! @brief alpha^chunkSamples: decay from one chunk to the next. */
   double chunkFactor;
   /*! @brief alpha^numSamples: decay over one frame. */
   double frameFactor;
   /*! @brief Channels of the frame. */
   uint32_t numChannels;
   /*! @brief Samples per channel of the frame. */
   uint32_t numSamples;
   /*! @brief Samples per chunk; a multiple of 2L except when the frame has a single chunk. */
   uint32_t chunkSamples;
   /*! @brief Chunks per frame. */
   uint32_t numChunks;
   /*! @brief Iterations of the constant-gain loop (output vectors of one frame). */
   uint32_t constIters;
   /*! @brief Planar: channel pairs per mix pass. Interleaved: vector blocks per sample row. */
   uint32_t numGroups;
   /*! @brief SE/SA templates of the optimized path; the natural C path does not use them. */
   uint8_t bufPblock[AUDIOLIB_EFFECTBLEND_PBLOCK_SIZE];
} AUDIOLIB_effectBlend_PrivArgs;

#endif /* AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_PRIV_H_ */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend_priv.h                               */
/* ======================================================================== */
