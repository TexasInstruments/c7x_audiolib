// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_pulseGenerator.h"

#define SE_PARAM_BASE (0x0000)
#define SE_SA0_PARAM_OFFSET (SE_PARAM_BASE)

/*!
 * @brief Macro to define the size of bufPblock array of
 *        @ref AUDIOLIB_pulseGenerator_PrivArgs structure.
 *
 */
#define AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_PBLOCK_SIZE (SA_PARAM_SIZE)

/// @brief Number of output vectors per exec_ci loop iteration.
#define AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION (2)

/// @brief Number of 32-bit lanes in one C7x vector.
#define AUDIOLIB_PULSEGENERATOR_LANES_U32                                                                              \
   ((uint32_t) c7x::element_count_of<c7x::make_full_vector<uint32_t>::type>::value)

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_pulseGenerator_exec_ci
 *         and @ref AUDIOLIB_pulseGenerator_exec_cn.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_pulseGenerator_exec)(AUDIOLIB_kernelHandle handle, void *restrict pOut);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_pulseGenerator_init.
 *
 * @details This function determines the configuration for the streaming engine
 *          hardware resources based on the function call parameters,
 *          and the configuration is saved in bufPBlock array. In the kernel
 *          call sequence, @ref AUDIOLIB_pulseGenerator_exec_ci would be
 *          called later independently by the application. When
 *          @ref AUDIOLIB_pulseGenerator_exec_ci runs, it merely retrieves
 *          the configuration from the bufPBlock and uses it to set up the
 *          hardware resources. This arrangement is so that
 *          @ref AUDIOLIB_pulseGenerator_exec_ci does not lose cycles
 *          to determine the hardware configuration.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of ouput buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_init_ci(AUDIOLIB_kernelHandle                   handle,
                                                const AUDIOLIB_bufParams1D_t           *bufParamsOut,
                                                const AUDIOLIB_pulseGenerator_InitArgs *pKerInitArgs);

/*!
 *  @brief This function computes the C7x parameters from the set parameters
 *         and the current count. It is called by @ref AUDIOLIB_pulseGenerator_set
 *         and @ref AUDIOLIB_pulseGenerator_init_ci.
 *
 * @details Everything @ref AUDIOLIB_pulseGenerator_exec_ci needs is computed
 *          here, so the exec function has no branches.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  pKerSetArgs   :  Pointer to the structure holding set parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_set_ci(AUDIOLIB_kernelHandle                  handle,
                                               const AUDIOLIB_pulseGenerator_SetArgs *pKerSetArgs);

/*!
 *  @brief This function is the main execution function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_pulseGenerator_exec.
 *
 * @details Each vector lane holds the period count of one output sample.
 *          Each loop iteration steps one count vector and stores
 *          @ref AUDIOLIB_PULSEGENERATOR_VECTORS_PER_ITERATION output vectors
 *          through SA0, each compared against its own count range.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pOut);

/*!
 *  @brief This function is the main execution function for the natural
 *         C implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_pulseGenerator_exec.
 *
 * @details
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 *
 */
template <typename dataType>
extern AUDIOLIB_STATUS AUDIOLIB_pulseGenerator_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pOut);

/**
 * @brief Structure that is reserved for internal use by the kernel
 */
typedef struct {
   /*! @brief Function pointer to point to the right execution variant between
    * @ref AUDIOLIB_pulseGenerator_exec_cn and
    * @ref AUDIOLIB_pulseGenerator_exec_ci variants.              */
   pFxnAUDIOLIB_pulseGenerator_exec execute;

   uint32_t                         nVecs;         /**< \brief Number of exec_ci loop iterations for the given buffer */
   uint32_t                         numSamples;    /**< \brief Width of buffer in X dimension in elements */
   AUDIOLIB_pulseGenerator_InitArgs initArgs;      /**< \brief Structure holding initialization parameters */
   AUDIOLIB_pulseGenerator_SetArgs  setArgs;       /**< \brief Structure to hold the set parameters */
   int32_t                          periodSamples; /**< \brief Total period of the pulse in samples */
   int32_t                          onTimeSamples; /**< \brief Duration of the 1.0 portion of the pulse in samples */
   int32_t                          count;         /**< \brief Sample counter within the current period */
   uint32_t                         iterationStep; /**< \brief Count step per exec_ci loop iteration */
   uint32_t                         iterationWrap; /**< \brief iterationStep - period (= iterationStep if isOn = 0) */
   uint32_t                         frameStep;     /**< \brief Count step per exec_ci call */
   uint32_t                         frameWrap;     /**< \brief frameStep - period (= frameStep if isOn = 0) */
   uint32_t                         onLimit;       /**< \brief On-time capped at the period */
   float                            firstOut;      /**< \brief Output of sample 0 of the next exec_ci call */
   uint32_t                         rangeStart;    /**< \brief Start of the second vector's count range */
   uint32_t                         rangeWidth;    /**< \brief Width of the second vector's count range */
   float                            inRangeOut;    /**< \brief Second vector's output inside its range (1.0 or 0.0) */
   /** \brief Starting count of each lane for the next exec_ci call */
   uint32_t startCount[AUDIOLIB_PULSEGENERATOR_LANES_U32];
   /** \brief bufPblock array to store the SA template */
   uint8_t bufPblock[AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_PBLOCK_SIZE];
} AUDIOLIB_pulseGenerator_PrivArgs;

#endif /* AUDIOLIB_PULSEGENERATOR_IXX_IXX_OXX_PRIV_H_ */
