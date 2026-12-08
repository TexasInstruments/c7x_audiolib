// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/**
 *  @file     AUDIOLIB_effectBlend.h
 *  @brief    Public API of AUDIOLIB_effectBlend: smoothed wet/dry mix of two multichannel buffers.
 *  @version  0.1 - Dec 2026 : Initial Version
 */

#ifndef AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_H_
#define AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_effectBlend AUDIOLIB_effectBlend
 * @brief Mixes a dry and a wet multichannel buffer with smoothly varying gains.
 *
 * @details
 * The kernel computes, for every channel \f$c\f$ and sample \f$n\f$,
 * \f[
 *    y_c[n] = G_1[n] \cdot dry_c[n] + G_2[n] \cdot wet_c[n]
 * \f]
 * where both gains are shared by all channels. `mix` = 0 routes only the dry input to the
 * output and `mix` = 1 only the wet input.
 *
 * The target gains follow from `mix` (\f$m\f$) and `mixType`:
 *
 * | mixType                                   | \f$G_{1,target}\f$ | \f$G_{2,target}\f$ |
 * |:------------------------------------------|:------------------:|:------------------:|
 * | 0, AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE | \f$1 - m\f$        | \f$m\f$            |
 * | 1, AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY    | \f$\sqrt{1 - m}\f$ | \f$\sqrt{m}\f$     |
 *
 * Each gain moves toward its target with a one-pole smoother, updated once per sample:
 * \f[
 *    \alpha = e^{\frac{-1}{f_s \cdot (T_{smooth} / 1000)}}, \qquad
 *    G_k[n] = \alpha \cdot G_k[n-1] + (1 - \alpha) \cdot G_{k,target}
 * \f]
 * `smoothingTime` (\f$T_{smooth}\f$, ms) is a time constant. A value of 0 applies the target
 * gains at once. Once both gains are within 1e-6 of their targets they are held at the targets.
 *
 * @image html AUDIOLIB_effectBlend.svg "effectBlend block diagram" width=1000px
 *
 * The running gains are carried across calls and are \f$G_1 = 1\f$, \f$G_2 = 0\f$ (all dry)
 * after init. To start from another mix, call set() with `smoothingTime` 0 before the first exec().
 *
 * @par Memory Requirements
 * | Buffer | dimY                          | dimX                          | Description              |
 * |:-------|:------------------------------|:------------------------------|:-------------------------|
 * | pDry   | channels (planar) / samples (interleaved) | samples / channels | Dry (unprocessed) input  |
 * | pWet   | same as pDry                  | same as pDry                  | Wet (processed) input    |
 * | pOut   | same as pDry                  | same as pDry                  | Mixed output             |
 *
 * @note Supports @ref AUDIOLIB_FLOAT32 and @ref AUDIOLIB_FLOAT64 buffers. All three buffers
 *       must have the same type and shape.
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/**
 * @brief Gain law that maps `mix` to the dry and wet target gains.
 */
typedef enum {
   /** @brief Dry gain 1 - mix, wet gain mix: the gains sum to 1. */
   AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE = 0,
   /** @brief Dry gain sqrt(1 - mix), wet gain sqrt(mix): the squared gains sum to 1. */
   AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY = 1,
   /** @brief Highest valid mixType. Used to range-check @ref AUDIOLIB_effectBlend_set. */
   AUDIOLIB_EFFECTBLEND_MIX_TYPE_MAX = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY
} AUDIOLIB_effectBlend_mixType;

/**
 * @brief Initialization parameters for the effectBlend kernel.
 * @details These parameters are set once when the kernel is initialized.
 */
typedef struct {
   /** @brief The implementation style to use. See @ref AUDIOLIB_FUNCTION_STYLE for options. */
   int8_t funcStyle;
   /** @brief The audio sampling rate in Hz (e.g., 48000). Must be > 0. */
   float samplingRate;
   /** @brief Specifies the data format: 1 for interleaved, 0 for non-interleaved (planar). */
   uint8_t isInterleaved;
} AUDIOLIB_effectBlend_InitArgs;

/**
 * @brief Runtime-settable parameters of the effectBlend kernel.
 * @details Applied with @ref AUDIOLIB_effectBlend_set; the gains move from their running values
 *          toward the new targets.
 */
typedef struct {
   /** @brief Mix level in [0, 1]: 0 is all dry, 1 is all wet. */
   float mix;
   /** @brief Gain law. See @ref AUDIOLIB_effectBlend_mixType. */
   uint8_t mixType;
   /** @brief One-pole smoothing time constant in ms, in [0, 1000]. 0 applies the targets at once. */
   float smoothingTime;
} AUDIOLIB_effectBlend_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal handle.
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested size and provide it
 *                as input to other functions requiring it.
 */
int32_t AUDIOLIB_effectBlend_getHandleSize(const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_effectBlend_init. It is called with the same parameters as
 *               @ref AUDIOLIB_effectBlend_init, before it.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsDry  :  Pointer to the dimensional information of the dry input buffer
 *  @param [in]  bufParamsWet  :  Pointer to the dimensional information of the wet input buffer
 *  @param [in]  bufParamsOut  :  Pointer to the dimensional information of the output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init parameters
 *
 *  @retval AUDIOLIB_SUCCESS                 Parameters are valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER        handle, a bufParams or pKerInitArgs is NULL.
 *  @retval AUDIOLIB_ERR_INVALID_TYPE        Data type is not @ref AUDIOLIB_FLOAT32 or
 *                                           @ref AUDIOLIB_FLOAT64, or the three types differ.
 *  @retval AUDIOLIB_ERR_INVALID_VALUE       samplingRate <= 0, or isInterleaved is not 0 or 1.
 *  @retval AUDIOLIB_ERR_INVALID_DIMENSION   dim_x or dim_y is 0, the wet or output shape differs
 *                                           from the dry shape, or a stride_y is smaller than one row.
 */
AUDIOLIB_STATUS AUDIOLIB_effectBlend_init_checkParams(AUDIOLIB_kernelHandle                handle,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsDry,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsWet,
                                                      const AUDIOLIB_bufParams2D_t        *bufParamsOut,
                                                      const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs);

/**
 *  @brief       Initializes the kernel handle. Must be called before @ref AUDIOLIB_effectBlend_exec.
 *
 *  @details     Stores the buffer geometry and selects the exec function. The running gains are
 *               set to all dry (\f$G_1 = 1\f$, \f$G_2 = 0\f$).
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsDry  :  Pointer to the dimensional information of the dry input buffer
 *  @param [in]  bufParamsWet  :  Pointer to the dimensional information of the wet input buffer
 *  @param [in]  bufParamsOut  :  Pointer to the dimensional information of the output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 *
 *  @remarks     Call @ref AUDIOLIB_effectBlend_init_checkParams first.
 */
AUDIOLIB_STATUS AUDIOLIB_effectBlend_init(AUDIOLIB_kernelHandle                handle,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsDry,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsWet,
                                          const AUDIOLIB_bufParams2D_t        *bufParamsOut,
                                          const AUDIOLIB_effectBlend_InitArgs *pKerInitArgs);

/**
 *  @brief       Sets the runtime parameters of the effectBlend kernel.
 *
 *  @details     Computes the target gains for `mix` and `mixType` and the smoothing coefficient
 *               for `smoothingTime`. The gains continue from their running values.
 *
 *  @param [in]  handle       :  Active handle to the kernel, initialized by @ref AUDIOLIB_effectBlend_init
 *  @param [in]  pKerSetArgs  :  Pointer to the runtime parameters
 *
 *  @retval AUDIOLIB_SUCCESS           Parameters accepted and applied.
 *  @retval AUDIOLIB_ERR_NULL_POINTER  handle or pKerSetArgs is NULL.
 *  @retval AUDIOLIB_ERR_INVALID_VALUE mix outside [0, 1], mixType out of range, or smoothingTime
 *                                     outside [0, 1000].
 */
AUDIOLIB_STATUS AUDIOLIB_effectBlend_set(AUDIOLIB_kernelHandle handle, const AUDIOLIB_effectBlend_SetArgs *pKerSetArgs);

/**
 *  @brief       Retrieves the last runtime parameters applied with @ref AUDIOLIB_effectBlend_set.
 *
 *  @param [in]  handle       :  Active handle to the kernel
 *  @param [out] pKerSetArgs  :  Pointer to the structure that receives the parameters
 *
 *  @retval AUDIOLIB_SUCCESS           Parameters copied.
 *  @retval AUDIOLIB_ERR_NULL_POINTER  handle or pKerSetArgs is NULL.
 */
AUDIOLIB_STATUS AUDIOLIB_effectBlend_get(AUDIOLIB_kernelHandle handle, AUDIOLIB_effectBlend_SetArgs *pKerSetArgs);

/**
 *  @brief       Estimates the cycles of the next optimized @ref AUDIOLIB_effectBlend_exec call.
 *  @details     The estimate follows the gain state held in the handle: a constant-gain pass when the gains
 *               have converged, otherwise the gain ramp and mix passes.
 *
 *  @param [in]  handle      : Active handle to the kernel, initialized by @ref AUDIOLIB_effectBlend_init
 *  @param [out] archCycles  : Cycles of the kernel loops, without the fixed per-call overhead
 *  @param [out] estCycles   : Estimated cycles of one call
 */
void AUDIOLIB_effectBlend_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_effectBlend_exec. It is called with the same parameters as
 *               @ref AUDIOLIB_effectBlend_exec, before it.
 *
 *  @param [in]  handle  :  Active handle to the kernel
 *  @param [in]  pDry    :  Pointer to the dry input buffer
 *  @param [in]  pWet    :  Pointer to the wet input buffer
 *  @param [in]  pOut    :  Pointer to the output buffer
 *
 *  @retval AUDIOLIB_SUCCESS          Parameters are valid.
 *  @retval AUDIOLIB_ERR_NULL_POINTER handle, pDry, pWet or pOut is NULL.
 */
AUDIOLIB_STATUS AUDIOLIB_effectBlend_exec_checkParams(AUDIOLIB_kernelHandle handle,
                                                      const void *restrict pDry,
                                                      const void *restrict pWet,
                                                      const void *restrict pOut);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Mixes one frame of the dry and wet inputs with the smoothed gains (see the
 *               @ref AUDIOLIB_effectBlend group description). The running gains are carried to
 *               the next call.
 *
 *  @param [in]  handle  :  Active handle to the kernel
 *  @param [in]  pDry    :  Pointer to the dry input buffer
 *  @param [in]  pWet    :  Pointer to the wet input buffer
 *  @param [out] pOut    :  Pointer to the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the input and output data buffers are expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_effectBlend_init and, to leave the all-dry default,
 *               @ref AUDIOLIB_effectBlend_set.
 */
AUDIOLIB_STATUS
AUDIOLIB_effectBlend_exec(AUDIOLIB_kernelHandle handle, void *restrict pDry, void *restrict pWet, void *restrict pOut);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_EFFECTBLEND_IXX_IXX_OXX_H_ */

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend.h                                    */
/* ======================================================================== */
