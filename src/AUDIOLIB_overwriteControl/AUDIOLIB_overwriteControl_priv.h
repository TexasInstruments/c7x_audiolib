// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#ifndef AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_PRIV_H_
#define AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_PRIV_H_

#include "../common/AUDIOLIB_utility.h"
#include "AUDIOLIB_overwriteControl.h"

/*!
 * \file
 * \brief Header file for kernel's internal use. For the kernel's interface,
 * please see @ref AUDIOLIB_overwriteControl
 */

/*!
 * @brief Macro to define the size of bufPblock array of
 *        @ref AUDIOLIB_overwriteControl_PrivArgs structure.
 *
 */
#define AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_PBLOCK_SIZE (2 * SE_PARAM_SIZE + 2 * SA_PARAM_SIZE)

/** @brief The per-channel word arrays are padded to a multiple of this many 32-bit words, so a full
 *         vector load at the end of the array stays inside the handle (the widest C7x vector holds 16). */
#define AUDIOLIB_OVERWRITECONTROL_WORD_PAD (16U)
/** @brief Alignment, in bytes, of every region inside the handle */
#define AUDIOLIB_OVERWRITECONTROL_REGION_ALIGN (64U)

/* --- Cycle model of the C7x exec function (C7524, CGT 6.2.1, cycles per exec call) ---
 * Fitted to the warm kernel cycles measured on C75X_0 (AM275) for the 72 functional test cases (float and int32
 * alike, the kernel works on 32-bit words). Every mode runs one vector per cycle in its loop, so
 *   cycles = overhead(mode) + vectors
 * where the overhead is the stream open and close, the pipeline fill and the return. The streamed modes pay a
 * larger overhead on hardware than on Loki (se1 / sa1 fetches of keep and add), which is why the short rows and
 * frames are unrolled with the keep / add words held in registers. A few shapes are off by up to 40 cycles
 * (non-interleaved 33x17, interleaved 33x17). The interleaved streamed mode (MODE_STREAMS) has no hardware fit,
 * its overhead is taken from the interleaved cases measured before the unrolled modes were added. */
/** @brief ii of the _ci loops: one vector per cycle */
#define AUDIOLIB_OVERWRITECONTROL_CYCLES_PER_VECTOR (1)
/** @brief Cycles per call outside the loop, non-interleaved rows unrolled or one loop per row */
#define AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES (78)
/** @brief Cycles per call outside the loop, non-interleaved flat stream (keep by se1, add by sa1) */
#define AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_ROWS_STREAMS (152)
/** @brief Cycles per call outside the loop, interleaved frames unrolled */
#define AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_INTERLEAVE (65)
/** @brief Cycles per call outside the loop, interleaved flat stream (many channels, keep by se1, add by sa1) */
#define AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_STREAMS (150)
/** @brief Cycles per call outside the loop, interleaved layout with the packed flat stream (customImplementation:
 *         only se0 and sa0 opened, the keep and add pattern are in registers) */
#define AUDIOLIB_OVERWRITECONTROL_CALL_OVERHEAD_CYCLES_FLAT (57)

/** @brief Exec variants of the C7x kernel, chosen by init_ci from the buffer geometry (see AUDIOLIB_overwriteControl_ci.cpp) */
#define AUDIOLIB_OVERWRITECONTROL_MODE_STREAMS (0U)     /**< flat loop, keep and add fetched through se1 / sa1 */
#define AUDIOLIB_OVERWRITECONTROL_MODE_PATTERN (1U)     /**< packed interleaved, keep and add pattern in registers */
#define AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_UNROLLED (2U) /**< non-interleaved, vectors of a row unrolled, keep/add per row */
#define AUDIOLIB_OVERWRITECONTROL_MODE_ROWS (3U)        /**< non-interleaved, one loop per row (long rows) */
#define AUDIOLIB_OVERWRITECONTROL_MODE_IL_UNROLLED (4U) /**< interleaved, chunks of one frame unrolled, keep/add in registers */
#define AUDIOLIB_OVERWRITECONTROL_MODE_ROWS_STREAMS (5U) /**< non-interleaved, flat loop, keep through se1 (ELEDUP), add through sa1 */
/** @brief Largest number of vectors per row unrolled in the non-interleaved layout */
#define AUDIOLIB_OVERWRITECONTROL_MAX_ROW_UNROLL (8U)
/** @brief Smallest number of vectors per row for which a non-interleaved row longer than the unroll limit gets its own loop, shorter rows use the flat stream loop */
#define AUDIOLIB_OVERWRITECONTROL_MIN_ROW_LOOP (32U)
/** @brief Largest number of channel chunks (vectors per frame) unrolled in the interleaved layout */
#define AUDIOLIB_OVERWRITECONTROL_MAX_IL_UNROLL (4U)

/*!
 *  @brief This is a function pointer type that conforms to the
 *         declaration of @ref AUDIOLIB_overwriteControl_exec_ci
 *         and @ref AUDIOLIB_overwriteControl_exec_cn.
 */
typedef AUDIOLIB_STATUS (*pFxnAUDIOLIB_overwriteControl_exec)(AUDIOLIB_kernelHandle handle,
                                                               void *restrict pIn,
                                                               void *restrict pOut);

/*!
 * @brief Structure that is reserved for internal use by the kernel
 * @details The per-channel arrays follow this structure in the handle,
 *          see AUDIOLIB_overwriteControl_getRegionOffsets.
 */
typedef struct {
   /*! @brief Function pointer to point to the right execution variant between
    *         @ref AUDIOLIB_overwriteControl_exec_cn and
    *         @ref AUDIOLIB_overwriteControl_exec_ci.                        */
   pFxnAUDIOLIB_overwriteControl_exec execute;

   uint32_t nVecs;        /**< \brief Vectors processed per exec call, set by init_ci */
   uint8_t  isInterleave; /**< \brief 1: interleaved layout, 0: non-interleaved */
   uint8_t  dataType;     /**< \brief Buffer data type, AUDIOLIB_FLOAT32 or AUDIOLIB_INT32 */
   uint8_t  funcStyle;    /**< \brief AUDIOLIB_FUNCTION_STYLE the kernel was initialized with */
   uint32_t numChannels;  /**< \brief Number of channels */
   uint32_t dim_x;        /**< \brief Width of buffer in X dimension in elements. */
   uint32_t dim_y;        /**< \brief Height of buffer in Y dimension in elements. */
   uint32_t strideIn;     /**< \brief Stride in Y dimension in elements of input data. */
   uint32_t strideOut;    /**< \brief Stride in Y dimension in elements of output data. */
   /*! @brief Per-channel keep and add words inside the handle, set once by init so exec does not recompute the
    *         handle layout. They point into the handle, so the handle must not be moved after init. */
   uint32_t *keepWords;
   uint32_t *addWords;
   /*! @brief Interleaved buffers with few channels: when one vector holds a whole number of frames and the buffers
    *         are packed, the buffer is one contiguous stream and every vector sees the same channel pattern. The
    *         pattern, one vector of keep words and one of add words, is built by set() in keepPat and addPat, so
    *         exec has no per-chunk loop. 0 for every other configuration. */
   uint8_t   customImplementation;
   uint8_t   mode;        /**< \brief exec variant, AUDIOLIB_OVERWRITECONTROL_MODE_*, set by init_ci */
   uint8_t   nUnroll;     /**< \brief vectors per row / per frame unrolled by the unrolled modes */
   uint32_t  nElePerVec;  /**< \brief 32-bit words in one vector */
   uint32_t *keepPat;     /**< \brief keep[c % dim_x] repeated over one vector, valid if customImplementation */
   uint32_t *addPat;      /**< \brief add[c % dim_x] repeated over one vector, valid if customImplementation */

   /*! @brief bufPblock array to store SE/SA template */
   uint8_t bufPblock[AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_PBLOCK_SIZE];

} AUDIOLIB_overwriteControl_PrivArgs;

/*!
 * @brief Byte offsets, from the start of the handle, of the regions that follow the private structure
 */
typedef struct {
   uint32_t keep;     /**< \brief keep[c]: 0xFFFFFFFF passes the input word, 0 drops it */
   uint32_t add;      /**< \brief add[c]: the converted value if overwritten, else 0 */
   uint32_t keepPat;  /**< \brief one vector of keep words repeated per frame (customImplementation) */
   uint32_t addPat;   /**< \brief one vector of add words repeated per frame (customImplementation) */
   uint32_t totalSize; /**< \brief Total handle size in bytes */
} AUDIOLIB_overwriteControl_regions_t;

/**
 * @brief Computes the layout of the handle; shared by getHandleSize, init and set
 * @param [in]  numChannels : number of channels
 * @param [out] pRegions    : the offsets
 */
extern void AUDIOLIB_overwriteControl_getRegionOffsets(uint32_t numChannels, AUDIOLIB_overwriteControl_regions_t *pRegions);

/*!
 *  @brief This function is the initialization function for the C7x
 *         implementation of the kernel. The function declaration conforms
 *         to the declaration of @ref AUDIOLIB_overwriteControl_init.
 *
 * @details This function determines the configuration for the streaming engine
 *          and the stream address generators based on the function call parameters,
 *          and the configuration is saved in bufPBlock array. @ref AUDIOLIB_overwriteControl_exec_ci
 *          merely retrieves the configuration from bufPBlock and uses it to set up the hardware
 *          resources, so it does not lose cycles to determine the hardware configuration.
 *
 *  @param [in]  handle        :  Active handle to the kernel
 *  @param [in]  bufParamsIn   :  Pointer to the structure containing dimensional
 *                                information of input buffer
 *  @param [out] bufParamsOut  :  Pointer to the structure containing dimensional
 *                                information of output buffer
 *  @param [in]  pKerInitArgs  :  Pointer to the structure holding init
 * parameters
 *
 *  @return      Status value indicating success or failure. Refer to @ref
 * AUDIOLIB_STATUS.
 */
extern AUDIOLIB_STATUS AUDIOLIB_overwriteControl_init_ci(AUDIOLIB_kernelHandle                     handle,
                                                          const AUDIOLIB_bufParams2D_t             *bufParamsIn,
                                                          const AUDIOLIB_bufParams2D_t             *bufParamsOut,
                                                          const AUDIOLIB_overwriteControl_InitArgs *pKerInitArgs);

/*!
 *  @brief C7x exec, both layouts. Per vector of the input it computes (in & keep) | add, where keep and add
 *         are the per-channel words of the handle streamed alongside the input.
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
extern AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec_ci(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

/*!
 *  @brief Natural C exec, both layouts
 *
 *  @param [in]  handle      : Active handle to the kernel
 *  @param [in]  pIn         : Pointer to buffer holding the input buffer
 *  @param [out] pOut        : Pointer to buffer holding the output buffer
 *
 *  @return      Status value indicating success or failure. Refer to @ref AUDIOLIB_STATUS.
 */
extern AUDIOLIB_STATUS
AUDIOLIB_overwriteControl_exec_cn(AUDIOLIB_kernelHandle handle, void *restrict pIn, void *restrict pOut);

#endif /* AUDIOLIB_OVERWRITECONTROL_IXX_IXX_OXX_PRIV_H_ */
