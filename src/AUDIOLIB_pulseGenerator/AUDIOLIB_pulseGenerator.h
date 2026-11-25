// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_H_
#define AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_H_

#include "../common/AUDIOLIB_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup AUDIOLIB_pulseGenerator AUDIOLIB_pulseGenerator
 * @brief Kernel for generating a periodic rectangular pulse.
 *
 * @details
 * This kernel generates an output signal \f$y[n]\f$ that is 1.0 for the first
 * \f$N_{on}\f$ samples of every period of \f$N_{p}\f$ samples, and 0.0 for the
 * rest of the period:
 * \f[ y[n] = \begin{cases} 1.0 & c[n] < N_{on} \\ 0.0 & \text{otherwise} \end{cases} \f]
 *
 * The sample counter \f$c[n]\f$ starts at 0, is incremented for every output
 * sample and wraps to 0 at the end of the period. It is carried across calls.
 * \f[ c[n+1] = (c[n] + 1) \bmod N_{p} \f]
 *
 * The period and on-time are given in milliseconds and are rounded to the
 * nearest sample using the sampling rate \f$f_s\f$:
 * \f[ N_{p} = \max\left(\left\lfloor \frac{\text{period} \cdot f_s}{1000} + 0.5 \right\rfloor, 1\right) \f]
 * \f[ N_{on} = \left\lfloor \frac{\text{onTime} \cdot f_s}{1000} + 0.5 \right\rfloor \f]
 *
 * If `onTime` is greater than or equal to `period`, the output is always 1.0.
 *
 * When `isOn` is set to 0, the generator completes the current period and then
 * outputs 0.0 with the counter held at 0. When `isOn` is set back to 1, a new
 * period starts with the next output sample.
 *
 * @image html AUDIOLIB_pulseGenerator.svg "Pulse generator"
 *
 * @ingroup  AUDIOLIB
 */
/**@{*/

/**
 * @brief Initialization parameters for the Pulse Generator kernel.
 * @details These parameters are set once when the kernel is initialized.
 */
typedef struct {
   /** @brief Variant of the function refer to @ref AUDIOLIB_FUNCTION_STYLE     */
   int8_t  funcStyle;
   int32_t samplingRate; /**< @brief The audio sampling rate in Hz (e.g., 48000). */
} AUDIOLIB_pulseGenerator_InitArgs;

/**
 * @brief Runtime-settable parameters for configuring the Pulse Generator.
 * @details This structure is used with @ref AUDIOLIB_pulseGenerator_set
 * to control the generator's behavior dynamically.
 */
typedef struct {
   float   period; /**< @brief Total period of the pulse (in milliseconds). */
   float   onTime; /**< @brief Duration of the 1.0 portion of the pulse (in milliseconds). */
   int32_t isOn;   /**< @brief 1 to enable the pulse, 0 to stop it after the current period. */
} AUDIOLIB_pulseGenerator_SetArgs;

/**
 *  @brief        This is a query function to calculate the size of internal
 *                handle
 *  @param [in]   pKerInitArgs  : Pointer to structure holding init parameters
 *  @return       Size of the buffer in bytes
 *  @remarks      Application is expected to allocate buffer of the requested
 *                size and provide it as input to other functions requiring it.
 */
int32_t AUDIOLIB_pulseGenerator_getHandleSize(AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs);

/**
 *  @brief       This function should be called before the
 *               @ref AUDIOLIB_pulseGenerator_exec function is called. This
 *               function takes care of any one-time operations such as setting
 *               up the configuration of required hardware resources such as
 *               the streaming engine. It also resets the sample counter.
 *               The results of these operations are stored in the handle.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     Application is expected to provide a valid handle.
 */

AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init(AUDIOLIB_kernelHandle                   handle,
                                             AUDIOLIB_bufParams1D_t                 *bufParamsOut,
                                             const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs);

/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_pulseGenerator_init function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_pulseGenerator_init, and this function
 *               must be called before the
 *               @ref AUDIOLIB_pulseGenerator_init is called.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 *  AUDIOLIB_STATUS. @ref AUDIOLIB_ERR_INVALID_VALUE is returned if
 *  `samplingRate` is not positive.
 *
 *  @remarks     None
 */

AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init_checkParams(AUDIOLIB_kernelHandle                   handle,
                                                         const AUDIOLIB_bufParams1D_t           *bufParamsOut,
                                                         const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs);
/**
 * @brief       Sets the runtime parameters for the Pulse Generator.
 *
 * @param [in]  handle      : Active handle to the kernel.
 * @param [in]  pKerSetArgs : Pointer to the structure containing pulse
 * parameters.
 *
 * @details     This function converts the period and on-time to samples, using
 * the sampling rate given to @ref AUDIOLIB_pulseGenerator_init. It
 * does not reset the sample counter, so it can be called between calls to
 * @ref AUDIOLIB_pulseGenerator_exec. For the formulas, see the
 * @ref AUDIOLIB_pulseGenerator group description.
 *
 * @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS. @ref AUDIOLIB_ERR_INVALID_VALUE is returned, and the
 * parameters are left unchanged, if `period` or `onTime` is negative or NaN,
 * if either converts to INT32_MAX samples or more (including infinity), or if
 * `isOn` is not 0 or 1.
 *
 * @remarks     None
 */
AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_set(AUDIOLIB_kernelHandle handle, AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs);

/**
 * @brief       Retrieves the current runtime parameters from the Pulse
 * Generator kernel.
 *
 * @param [in]  handle      : Active handle to the kernel.
 * @param [out] pKerSetArgs : Pointer to a structure where the current
 * pulse parameters will be stored.
 *
 * @details     This function copies the internal state of the kernel's
 * settings into the provided `pKerSetArgs` structure.
 *
 * @return      Status value indicating success. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 * @remarks     None
 */
AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_get(AUDIOLIB_kernelHandle handle, AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs);
/**
 *  @brief       This function checks the validity of the parameters passed to
 *               @ref AUDIOLIB_pulseGenerator_exec function. This function
 *               is called with the same parameters as the
 *               @ref AUDIOLIB_pulseGenerator_exec, and this function
 *               must be called before the
 *               @ref AUDIOLIB_pulseGenerator_exec is called.
 *
 *  @param [in]  handle    :  Active handle to the kernel
 *  @param [out] pOut      :  Pointer to the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @remarks     None
 */

AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_exec_checkParams(AUDIOLIB_kernelHandle handle, const void *restrict pOut);

/**
 *  @brief       This function is the main kernel compute function.
 *
 *  @details     Please refer to details under
 *               @ref AUDIOLIB_pulseGenerator
 *
 *  @param [in]  handle     : Active handle to the kernel
 *  @param [out] pOut       : Pointer to buffer holding the output buffer
 *
 * * @par Memory Requirements
 * | Buffer | dimY | dimX |  Comments     |
 * | :----: | :--: | :--: | :--------:    |
 * | pOut   | 1    | M    | Output Buffer |
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 *  @par Assumptions:
 *    - None
 *
 *  @par Performance Considerations:
 *    For best performance,
 *    - the output data buffer is expected to be in L2 memory
 *    - the buffer pointers are assumed to be 64-byte aligned
 *
 *  @remarks     Before calling this function, application is expected to call
 *               @ref AUDIOLIB_pulseGenerator_init and
 *               @ref AUDIOLIB_pulseGenerator_set.
 *               This ensures resource configuration and error checks are done
 *               only once for several invocations of this function.
 */

AUDIOLIB_STATUS
AUDIOLIB_pulseGenerator_exec(AUDIOLIB_kernelHandle handle, void *restrict pOut);

/**
 *  @brief        This funtion is called to calculate the arch cycles and
 *                estimate cycles of the loop used in the execution kernel.
 *
 *  @param [in]  handle         :  Active handle to the kernel
 *  @param [in]  archCycles     :  Arch cycles used in that purticluar kernel
 *  @param [in]  estCycles      :  Cycles estimated for that purticular kenel
 *
 *  @remarks     None
 */
void AUDIOLIB_pulseGenerator_perfEst(AUDIOLIB_kernelHandle handle, uint64_t *archCycles, uint64_t *estCycles);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_H_ */
