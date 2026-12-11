// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_delayNChannelGain_priv.h"

/*
 * bufPblock slots:
 *   SE0 / SA0  de-interleaved input rows into the delay rows (ICNT0 = samples of the segment, set in exec)
 *   SE1        delayed samples of every channel, one 2D stream (equal delays)
 *   SE2        delayed samples of one channel (delays differ)
 *   SE3        the ramp, read again for every channel
 *        SA1  output rows (de-interleaved: the output buffer; interleaved: the scratch rows)
 *   SE4 / SA2  Linear Delay: move of the history in every delay row
 *   SE5 / SA3  interleaved input into the delay rows, whole tiles of eleCount sample rows
 *   SE6 / SA4  interleaved input into the delay rows, the partial last tile
 *   SE7 / SA5  interleaved output: output rows (scratch) to the output buffer
 */
#define SE_PARAM_BASE (0x0000)
#define SE_SE0_PARAM_OFFSET (SE_PARAM_BASE)
#define SE_SE1_PARAM_OFFSET (SE_SE0_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE2_PARAM_OFFSET (SE_SE1_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE3_PARAM_OFFSET (SE_SE2_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE4_PARAM_OFFSET (SE_SE3_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE5_PARAM_OFFSET (SE_SE4_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE6_PARAM_OFFSET (SE_SE5_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SE7_PARAM_OFFSET (SE_SE6_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA0_PARAM_OFFSET (SE_SE7_PARAM_OFFSET + SE_PARAM_SIZE)
#define SE_SA1_PARAM_OFFSET (SE_SA0_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA2_PARAM_OFFSET (SE_SA1_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA3_PARAM_OFFSET (SE_SA2_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA4_PARAM_OFFSET (SE_SA3_PARAM_OFFSET + SA_PARAM_SIZE)
#define SE_SA5_PARAM_OFFSET (SE_SA4_PARAM_OFFSET + SA_PARAM_SIZE)

void AUDIOLIB_delayNChannelGain_perfEst(AUDIOLIB_kernelHandle handle,
                                        uint64_t             *archCycles,
                                        uint64_t             *estCycles,
                                        uint64_t              dataType)
{
   const AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (const AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   const uint64_t numSamples  = pKerPrivArgs->numSamples;
   const uint64_t numChannels = pKerPrivArgs->numChannels;
   const bool     isDouble    = (dataType == AUDIOLIB_FLOAT64);
   const uint64_t lanes       = (uint64_t) __C7X_VEC_SIZE_BYTES__ / (isDouble ? 8U : 4U);
   const uint64_t vecPerRow   = AUDIOLIB_ceilingDiv(numSamples, lanes);
   const bool     interleaved = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
   const bool     circular    = (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR);
   /* Mirrors the read variant chosen in AUDIOLIB_delayNChannelGain_init */
   const bool oneLoop    = (pKerPrivArgs->equalDelay != 0U) && (numChannels > 1U);
   uint64_t   loopCycles = 0U;
   uint64_t   overheadCycles;

   // 1. Input frame -> delay rows: interleaved by whole tiles of lanes rows and a partial tile, planar by rows
   if (interleaved) {
      const uint64_t numTiles = numSamples / lanes;
      if (numTiles > 0U) {
         loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES +
                       (numTiles * numChannels * AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR);
      }
      if ((numSamples % lanes) != 0U) {
         loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES +
                       (numChannels * AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR);
      }
   }
   else {
      loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES +
                    (numChannels * vecPerRow * AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR);
   }

   // 2. Delayed samples x ramped gain -> output rows
   if (oneLoop) {
      const uint64_t unroll =
          isDouble ? AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_UNROLL : AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_UNROLL;
      const uint64_t fullIters = numChannels / unroll;
      const uint64_t restChans = numChannels % unroll;
      if (fullIters > 0U) {
         if (isDouble) {
            loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_PIPE_UP_CYCLES +
                          (fullIters * AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_DOUBLE_CYCLES_PER_ITERATION);
         }
         else {
            loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_PIPE_UP_CYCLES +
                          (fullIters * AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_FLOAT_CYCLES_PER_ITERATION);
         }
      }
      if (restChans > 0U) {
         loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_REMAINDER_PIPE_UP_CYCLES +
                       (restChans * AUDIOLIB_DELAYNCHANNELGAIN_PAIRS_REMAINDER_CYCLES_PER_CHANNEL);
      }
      loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_PIPE_UP_CYCLES +
                    (numChannels * vecPerRow * AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_CYCLES_PER_VECTOR);
      overheadCycles = AUDIOLIB_DELAYNCHANNELGAIN_ONE_LOOP_OVERHEAD_CYCLES;
   }
   else {
      if (isDouble) {
         const uint64_t perChannel = AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_DOUBLE_PIPE_UP_CYCLES +
                                     (vecPerRow * AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_DOUBLE_CYCLES_PER_VECTOR);
         loopCycles += numChannels * perChannel;
      }
      else {
         const uint64_t perChannel = AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_FLOAT_PIPE_UP_CYCLES +
                                     (vecPerRow * AUDIOLIB_DELAYNCHANNELGAIN_PER_CHANNEL_FLOAT_CYCLES_PER_VECTOR);
         loopCycles += numChannels * perChannel;
      }
      overheadCycles = numChannels * AUDIOLIB_DELAYNCHANNELGAIN_ROW_OVERHEAD_CYCLES;
   }

   // Interleaved output: output rows -> output buffer by transpose, one vector per sample and block of lanes channels
   if (interleaved) {
      const uint64_t channelBlocks = AUDIOLIB_ceilingDiv(numChannels, lanes);
      loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES +
                    (numSamples * channelBlocks * AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR);
   }

   // Linear Delay: the history move, which does not run for maxDelay 0
   if (pKerPrivArgs->slideVecs > 0) {
      loopCycles += AUDIOLIB_DELAYNCHANNELGAIN_COPY_PIPE_UP_CYCLES +
                    ((uint64_t) pKerPrivArgs->slideVecs * AUDIOLIB_DELAYNCHANNELGAIN_COPY_CYCLES_PER_VECTOR);
   }

   if (interleaved && circular) {
      overheadCycles += AUDIOLIB_DELAYNCHANNELGAIN_INTERLEAVE_CIRCULAR_CALL_OVERHEAD_CYCLES;
   }
   else if (interleaved) {
      overheadCycles += AUDIOLIB_DELAYNCHANNELGAIN_INTERLEAVE_LINEAR_CALL_OVERHEAD_CYCLES;
   }
   else if (circular) {
      overheadCycles += AUDIOLIB_DELAYNCHANNELGAIN_PLANAR_CIRCULAR_CALL_OVERHEAD_CYCLES;
   }
   else {
      overheadCycles += AUDIOLIB_DELAYNCHANNELGAIN_PLANAR_LINEAR_CALL_OVERHEAD_CYCLES;
   }

   *archCycles = loopCycles;
   *estCycles  = loopCycles + overheadCycles;
}

template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_init_ci(AUDIOLIB_kernelHandle                      handle,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                                   const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                                   const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs)
{
   AUDIOLIB_STATUS                      status       = AUDIOLIB_SUCCESS;
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   typedef typename c7x::make_full_vector<dataType>::type vec;
   int32_t                                                eleCount = c7x::element_count_of<vec>::value;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_init_ci \n");

   (void) bufParamsOut; /* sizes were stored in the handle by init() */
   (void) pKerInitArgs;

   int32_t  numSamples          = (int32_t) pKerPrivArgs->numSamples;
   int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   int32_t  maxDelay            = pKerPrivArgs->maxDelay;
   int32_t  strideInElements    = pKerPrivArgs->strideInElements;
   int32_t  strideOutElements   = pKerPrivArgs->strideOutElements;
   int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   int32_t  outLanes            = (numChannels < eleCount) ? numChannels : eleCount;
   int32_t  numOutBlocks        = AUDIOLIB_ceilingDiv(numChannels, eleCount);
   bool     interleaved         = (pKerPrivArgs->interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED);
   uint8_t *pBlock              = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamIn           = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamIn           = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamRead         = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamReadRow      = __gen_SE_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamRamp         = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamOut          = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamSlide        = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamSlide        = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamInterleave   = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamInterleave   = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamInterleaveTail  = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamInterleaveTail  = __gen_SA_TEMPLATE_v1();
   __SE_TEMPLATE_v1 seParamDeinterleave = __gen_SE_TEMPLATE_v1();
   __SA_TEMPLATE_v1 saParamDeinterleave = __gen_SA_TEMPLATE_v1();

   __SE_ELETYPE SE_ELETYPE = c7x::se_eletype<vec>::value;
   __SE_VECLEN  SE_VECLEN  = c7x::se_veclen<vec>::value;
   __SA_VECLEN  SA_VECLEN  = c7x::sa_veclen<vec>::value;

   /**********************************************************************/
   /* Prepare SE/SA template                                             */
   /**********************************************************************/
   seParamIn.ELETYPE           = SE_ELETYPE;
   seParamIn.VECLEN            = SE_VECLEN;
   seParamRead.ELETYPE         = SE_ELETYPE;
   seParamRead.VECLEN          = SE_VECLEN;
   seParamReadRow.ELETYPE      = SE_ELETYPE;
   seParamReadRow.VECLEN       = SE_VECLEN;
   seParamRamp.ELETYPE         = SE_ELETYPE;
   seParamRamp.VECLEN          = SE_VECLEN;
   seParamSlide.ELETYPE        = SE_ELETYPE;
   seParamSlide.VECLEN         = SE_VECLEN;
   seParamInterleave.ELETYPE   = SE_ELETYPE;
   seParamInterleave.VECLEN    = SE_VECLEN;
   seParamInterleaveTail.ELETYPE  = SE_ELETYPE;
   seParamInterleaveTail.VECLEN   = SE_VECLEN;
   seParamDeinterleave.ELETYPE = SE_ELETYPE;
   seParamDeinterleave.VECLEN  = SE_VECLEN;

   saParamIn.VECLEN           = SA_VECLEN;
   saParamOut.VECLEN          = SA_VECLEN;
   saParamSlide.VECLEN        = SA_VECLEN;
   saParamInterleave.VECLEN   = SA_VECLEN;
   saParamInterleaveTail.VECLEN  = SA_VECLEN;
   saParamDeinterleave.VECLEN = SA_VECLEN;

   /* De-interleaved input rows -> delay rows, all channels in one 2D stream. ICNT0 is set per segment in
      exec (circular: the frame is split where it crosses the ring's end). */
   seParamIn.DIMFMT = __SE_DIMFMT_2D;
   seParamIn.ICNT0  = numSamples;
   seParamIn.ICNT1  = numChannels;
   seParamIn.DIM1   = strideInElements;
   saParamIn.DIMFMT = __SA_DIMFMT_2D;
   saParamIn.ICNT0  = numSamples;
   saParamIn.ICNT1  = numChannels;
   saParamIn.DIM1   = strideDelayElements;

   /* Delayed samples: numSamples along every delay row (equal delays, one 2D stream), or along one row.
      Circular: dimension 0 wraps in its own ring, dimension 1 steps linearly from ring to ring. */
   seParamRead.DIMFMT    = __SE_DIMFMT_2D;
   seParamRead.ICNT0     = numSamples;
   seParamRead.ICNT1     = numChannels;
   seParamRead.DIM1      = strideDelayElements;
   seParamReadRow.DIMFMT = __SE_DIMFMT_1D;
   seParamReadRow.ICNT0  = numSamples;

   /* The ramp table, the same row for every channel. */
   seParamRamp.DIMFMT = __SE_DIMFMT_2D;
   seParamRamp.ICNT0  = numSamples;
   seParamRamp.ICNT1  = numChannels;
   seParamRamp.DIM1   = 0;

   /* Output rows: the output buffer, or (interleaved) one scratch row of numSamples per channel. */
   saParamOut.DIMFMT = __SA_DIMFMT_2D;
   saParamOut.ICNT0  = numSamples;
   saParamOut.ICNT1  = numChannels;
   saParamOut.DIM1   = interleaved ? numSamples : strideOutElements;

   /* Linear Delay: in every delay row, samples [numSamples, numSamples + maxDelay) move to [0, maxDelay).
      Not run when maxDelay is 0 or in circular mode (slideVecs 0); ICNT0 must not be 0. */
   seParamSlide.DIMFMT = __SE_DIMFMT_2D;
   seParamSlide.ICNT0  = (maxDelay > 0) ? maxDelay : 1;
   seParamSlide.ICNT1  = numChannels;
   seParamSlide.DIM1   = strideDelayElements;
   saParamSlide.DIMFMT = __SA_DIMFMT_2D;
   saParamSlide.ICNT0  = seParamSlide.ICNT0;
   saParamSlide.ICNT1  = numChannels;
   saParamSlide.DIM1   = strideDelayElements;

   /* The transpose granule is the element size (as delayNChannel). */
   const __SE_TRANSPOSE seTranspose =
       (bufParamsIn->data_type == AUDIOLIB_FLOAT64) ? __SE_TRANSPOSE_64BIT : __SE_TRANSPOSE_32BIT;
   seParamInterleave.TRANSPOSE   = seTranspose;
   seParamInterleaveTail.TRANSPOSE  = seTranspose;
   seParamDeinterleave.TRANSPOSE = seTranspose;

   /* Interleaved input into the delay rows, whole tiles of eleCount sample rows: one vector is one channel
      for eleCount consecutive samples. ICNT2 (tiles) is set per segment in exec. */
   seParamInterleave.DIMFMT = __SE_DIMFMT_3D;
   seParamInterleave.ICNT0  = numChannels;
   seParamInterleave.ICNT1  = eleCount;
   seParamInterleave.DIM1   = strideInElements;
   seParamInterleave.ICNT2  = 1;
   seParamInterleave.DIM2   = eleCount * strideInElements;
   saParamInterleave.DIMFMT = __SA_DIMFMT_3D;
   saParamInterleave.ICNT0  = eleCount;
   saParamInterleave.ICNT1  = numChannels;
   saParamInterleave.DIM1   = strideDelayElements;
   saParamInterleave.ICNT2  = 1;
   saParamInterleave.DIM2   = eleCount;

   /* Interleaved input, the partial last tile of tailRows < eleCount sample rows: one vector per channel;
      ICNT1 / ICNT0 = tailRows is set in exec, so the SA predicate masks the other lanes. */
   seParamInterleaveTail.DIMFMT = __SE_DIMFMT_2D;
   seParamInterleaveTail.ICNT0  = numChannels;
   seParamInterleaveTail.ICNT1  = 1;
   seParamInterleaveTail.DIM1   = strideInElements;
   saParamInterleaveTail.DIMFMT = __SA_DIMFMT_2D;
   saParamInterleaveTail.ICNT0  = 1;
   saParamInterleaveTail.ICNT1  = numChannels;
   saParamInterleaveTail.DIM1   = strideDelayElements;

   /* Output rows -> interleaved output buffer by transpose; DECDIM masks the channels past numChannels of
      the last block of lanes. */
   seParamDeinterleave.DIMFMT        = __SE_DIMFMT_3D;
   seParamDeinterleave.ICNT0         = numSamples;
   seParamDeinterleave.ICNT1         = outLanes;
   seParamDeinterleave.DIM1          = numSamples;
   seParamDeinterleave.ICNT2         = numOutBlocks;
   seParamDeinterleave.DIM2          = eleCount * numSamples;
   saParamDeinterleave.DIMFMT        = __SA_DIMFMT_3D;
   saParamDeinterleave.ICNT0         = outLanes;
   saParamDeinterleave.ICNT1         = numSamples;
   saParamDeinterleave.DIM1          = strideOutElements;
   saParamDeinterleave.ICNT2         = numOutBlocks;
   saParamDeinterleave.DIM2          = eleCount;
   saParamDeinterleave.DECDIM1       = __SA_DECDIM_DIM2;
   saParamDeinterleave.DECDIM1_WIDTH = numChannels;

   // Circular Delay Parameters
   if (pKerPrivArgs->mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) {
      /* Circular block size = 2^(encoding + 9) bytes up to 16 MB, beyond that 2^(CBK0 + CBK1 + 10) bytes.
       * 64-bit and bounded: the ring (stride_y bytes) is at most 2^31 bytes, encoding 22. */
      uint64_t       cbSize       = 512U;
      uint32_t       encCbSize    = 0U;
      const uint64_t totBlockSize = (uint64_t) bufParamsDelay->stride_y;
      while ((totBlockSize > cbSize) && (encCbSize < 31U)) {
         encCbSize++;
         cbSize <<= 1U;
      }
      __SE_AM addressMode = __SE_AM_CIRC_CBK0;
      if (encCbSize <= 15U) {
         seParamRead.CBK0 = encCbSize;
      }
      else {
         seParamRead.CBK0 = 15U;
         seParamRead.CBK1 = encCbSize - 16U;
         addressMode      = __SE_AM_CIRC_CBK1;
      }
      seParamRead.AM0         = addressMode;
      seParamReadRow.CBK0     = seParamRead.CBK0;
      seParamReadRow.CBK1     = seParamRead.CBK1;
      seParamReadRow.AM0      = addressMode;
   }

   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE0_PARAM_OFFSET) = seParamIn;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE1_PARAM_OFFSET) = seParamRead;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE2_PARAM_OFFSET) = seParamReadRow;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE3_PARAM_OFFSET) = seParamRamp;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE4_PARAM_OFFSET) = seParamSlide;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE5_PARAM_OFFSET) = seParamInterleave;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE6_PARAM_OFFSET) = seParamInterleaveTail;
   *(__SE_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SE7_PARAM_OFFSET) = seParamDeinterleave;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA0_PARAM_OFFSET) = saParamIn;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA1_PARAM_OFFSET) = saParamOut;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA2_PARAM_OFFSET) = saParamSlide;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA3_PARAM_OFFSET) = saParamInterleave;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA4_PARAM_OFFSET) = saParamInterleaveTail;
   *(__SA_TEMPLATE_v1 *) ((uint8_t *) pBlock + SE_SA5_PARAM_OFFSET) = saParamDeinterleave;

   return status;
}

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_init_ci<float>(AUDIOLIB_kernelHandle                      handle,
                                          const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                          const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                          const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                          const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_init_ci<double>(AUDIOLIB_kernelHandle                      handle,
                                           const AUDIOLIB_bufParams2D_t              *bufParamsIn,
                                           const AUDIOLIB_bufParams2D_t              *bufParamsDelay,
                                           const AUDIOLIB_bufParams2D_t              *bufParamsOut,
                                           const AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs);

/* Input rows (de-interleaved) -> delay rows at column delayCol, numRows samples of every channel. numRows may be
   0 (the second part of a circular frame that does not cross the ring's end): the loop then does not run, and the
   stream, opened with ICNT0 1, reads one sample of each input row from pInLocal, which must then be the frame start. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_writePlanar_ci(const uint8_t *pBlock,
                                                             dataType      *pInLocal,
                                                             dataType      *pDelayLocal,
                                                             int32_t        numChannels,
                                                             int32_t        numRows,
                                                             int32_t        delayCol)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   __SE_TEMPLATE_v1 seParamIn = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE0_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamIn = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA0_PARAM_OFFSET);
   seParamIn.ICNT0            = numRows + (int32_t) (numRows == 0); // an ICNT of 0 is not allowed
   saParamIn.ICNT0            = seParamIn.ICNT0;
   const int32_t nVecs        = numChannels * AUDIOLIB_ceilingDiv(numRows, eleCount);

   __SE0_OPEN(pInLocal, seParamIn);
   __SA0_OPEN(saParamIn);
   /* ii = 1 cycle per vector for float and double (C7504 and C7524, from the compiled .asm), the floor of one
      vector store per cycle. */
   for (int32_t counter = 0; counter < nVecs; counter++) {
      vec     inVec = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpred = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addr  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[delayCol]);
      __vstore_pred(vpred, addr, inVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();
}

/* Interleaved input -> delay rows at column delayCol, numRows sample rows: whole tiles of eleCount rows by SE
   transpose (one vector per channel), then the partial last tile with the unused lanes masked. numRows may be 0 (as
   writePlanar, pInLocal must then be the frame start); a stream without vectors to read reads one sample row. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_writeInterleave_ci(const uint8_t *pBlock,
                                                                 dataType      *pInLocal,
                                                                 dataType      *pDelayLocal,
                                                                 int32_t        numChannels,
                                                                 int32_t        strideInElements,
                                                                 int32_t        numRows,
                                                                 int32_t        delayCol)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;

   const int32_t numTiles = numRows / eleCount;
   const int32_t tailRows = numRows - (numTiles * eleCount);

   /* Without a whole tile the stream reads one sample row (ICNT1 1, ICNT2 1) and the loop does not run */
   __SE_TEMPLATE_v1 seParamInterleave = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE5_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamInterleave = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA3_PARAM_OFFSET);
   const int32_t    hasTiles          = (int32_t) (numTiles > 0);
   seParamInterleave.ICNT1            = (eleCount * hasTiles) + (1 - hasTiles);
   seParamInterleave.ICNT2            = numTiles + (1 - hasTiles);
   saParamInterleave.ICNT2            = seParamInterleave.ICNT2;
   const int32_t tileVecs             = numTiles * numChannels;

   __SE0_OPEN(pInLocal, seParamInterleave);
   __SA0_OPEN(saParamInterleave);
   /* ii = 1 cycle per vector for float and double (C7504 and C7524, from the compiled .asm), the floor of one
      vector store per cycle. */
   for (int32_t counter = 0; counter < tileVecs; counter++) {
      vec     inVec = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpred = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addr  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[delayCol]);
      __vstore_pred(vpred, addr, inVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();

   __SE_TEMPLATE_v1 seParamInterleaveTail = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE6_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamInterleaveTail = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA4_PARAM_OFFSET);
   const int32_t                    hasTail            = (int32_t) (tailRows > 0);
   seParamInterleaveTail.ICNT1            = tailRows + (1 - hasTail);
   saParamInterleaveTail.ICNT0            = seParamInterleaveTail.ICNT1;
   const int32_t tailVecs              = numChannels * hasTail;

   /* Without a partial tile the stream reads the first sample row instead of the row past the frame */
   __SE0_OPEN(&pInLocal[numTiles * eleCount * strideInElements * hasTail], seParamInterleaveTail);
   __SA0_OPEN(saParamInterleaveTail);
   /* ii = 1 cycle per vector for float and double (C7504 and C7524, from the compiled .asm), the floor of one
      vector store per cycle. */
   for (int32_t counter = 0; counter < tailVecs; counter++) {
      vec     inVec = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpred = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addr  = c7x::strm_agen<0, vec>::get_adv(&pDelayLocal[delayCol + (numTiles * eleCount)]);
      __vstore_pred(vpred, addr, inVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();
}

/* Every channel has the same delay: the delayed samples of all channels are one 2D stream and the ramp is one 2D
   stream repeating the table for every channel, both opened once; per channel only the ramp start and step change. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_readOneLoop_ci(AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs,
                                                             dataType *restrict pRamp,
                                                             dataType *restrict pGainLocal,
                                                             dataType *restrict pGainStartLocal,
                                                             dataType *restrict pDelayLocal,
                                                             dataType *restrict pRows)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   const uint8_t                                         *pBlock   = pKerPrivArgs->bufPblock;

   const int32_t numChannels = (int32_t) pKerPrivArgs->numChannels;
   const int32_t vecPerRow   = AUDIOLIB_ceilingDiv((int32_t) pKerPrivArgs->numSamples, eleCount);
   dataType *restrict pPairs = (dataType *) pKerPrivArgs->rampPairs;

   // The gain ramps from the last frame's gain (start) to this frame's gain: start + step * (n + 1) / N
   /* ii = 11 cycles per 8 channels for float (unrolled 8x), 7 per 4 channels for double (unrolled 4x), and 3 per
      channel in the remainder loop (C7504 and C7524, from the compiled .asm); scalar loads and stores. */
#pragma MUST_ITERATE(1, AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS, )
   for (int32_t ch = 0; ch < numChannels; ch++) {
      const dataType start = pGainStartLocal[ch];
      const dataType step  = pGainLocal[ch] - start;
      pPairs[2 * ch]       = start;
      pPairs[(2 * ch) + 1] = step;
      pGainStartLocal[ch]  = start + step;
   }

   __SE_TEMPLATE_v1 seParamRead = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE1_PARAM_OFFSET);
   __SE_TEMPLATE_v1 seParamRamp = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE3_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamOut  = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA1_PARAM_OFFSET);
   const uint32_t   readCol =
       (uint32_t) (pKerPrivArgs->writeIdx - (int32_t) pKerPrivArgs->delaySize[0]) & pKerPrivArgs->delayMask;

   __SE0_OPEN(&pDelayLocal[readCol], seParamRead);
   __SE1_OPEN(pRamp, seParamRamp);
   __SA1_OPEN(saParamOut);
   /* The two loops are coalesced into one: ii = 2 cycles per vector for float and double (C7504 and C7524, from the
      compiled .asm). It sits on the resource bound: 3 .D operations (two stream reads with the channel's pair load)
      and 4 B-side operations. */
#pragma COALESCE_LOOP
#pragma MUST_ITERATE(1, AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS, )
   for (int32_t ch = 0; ch < numChannels; ch++) {
      const vec vStart = vec(pPairs[2 * ch]);
      const vec vStep  = vec(pPairs[(2 * ch) + 1]);

#pragma MUST_ITERATE(1, , )
      for (int32_t v = 0; v < vecPerRow; v++) {
         vec     delayVec = c7x::strm_eng<0, vec>::get_adv();
         vec     rampVec  = c7x::strm_eng<1, vec>::get_adv();
         vec     outVec   = delayVec * (vStart + (vStep * rampVec));
         __vpred vpred    = c7x::strm_agen<1, vec>::get_vpred();
         vec    *addr     = c7x::strm_agen<1, vec>::get_adv(pRows);
         __vstore_pred(vpred, addr, outVec);
      }
   }
   __SE0_CLOSE();
   __SE1_CLOSE();
   __SA1_CLOSE();
}

/* The delays differ: the delayed samples of each channel are read by their own stream, opened at the channel's
   read position, so the vector loop runs once per channel. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_readPerChannel_ci(AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs,
                                                                dataType *restrict pRamp,
                                                                dataType *restrict pGainLocal,
                                                                dataType *restrict pGainStartLocal,
                                                                dataType *restrict pDelayLocal,
                                                                dataType *restrict pRows)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   const uint8_t                                         *pBlock   = pKerPrivArgs->bufPblock;

   const int32_t  numChannels         = (int32_t) pKerPrivArgs->numChannels;
   const int32_t  vecPerRow           = AUDIOLIB_ceilingDiv((int32_t) pKerPrivArgs->numSamples, eleCount);
   const int32_t  strideDelayElements = pKerPrivArgs->strideDelayElements;
   const int32_t  writeIdx            = pKerPrivArgs->writeIdx;
   const uint32_t delayMask           = pKerPrivArgs->delayMask;

   __SE_TEMPLATE_v1 seParamReadRow = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE2_PARAM_OFFSET);
   __SE_TEMPLATE_v1 seParamRamp    = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE3_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamOut     = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA1_PARAM_OFFSET);

   __SE1_OPEN(pRamp, seParamRamp);
   __SA1_OPEN(saParamOut);
#pragma MUST_ITERATE(1, AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS, )
   for (int32_t ch = 0; ch < numChannels; ch++) {
      const uint32_t readCol = (uint32_t) (writeIdx - (int32_t) pKerPrivArgs->delaySize[ch]) & delayMask;
      __SE0_OPEN(&pDelayLocal[(ch * strideDelayElements) + (int32_t) readCol], seParamReadRow);

      // The gain ramps from the last frame's gain (start) to this frame's gain: start + step * (n + 1) / N
      const dataType start = pGainStartLocal[ch];
      const dataType step  = pGainLocal[ch] - start;
      pGainStartLocal[ch]  = start + step;
      const vec vStart     = vec(start);
      const vec vStep      = vec(step);

      /* ii = 1 cycle per vector for float, 2 for double (C7504 and C7524, from the compiled .asm). Double sits on
         the resource bound: both double multiplies go to the .N unit. */
#pragma MUST_ITERATE(1, , )
      for (int32_t v = 0; v < vecPerRow; v++) {
         vec     delayVec = c7x::strm_eng<0, vec>::get_adv();
         vec     rampVec  = c7x::strm_eng<1, vec>::get_adv();
         vec     outVec   = delayVec * (vStart + (vStep * rampVec));
         __vpred vpred    = c7x::strm_agen<1, vec>::get_vpred();
         vec    *addr     = c7x::strm_agen<1, vec>::get_adv(pRows);
         __vstore_pred(vpred, addr, outVec);
      }
      __SE0_CLOSE();
   }
   __SE1_CLOSE();
   __SA1_CLOSE();
}

/* Interleaved output: the output rows in the scratch -> the output buffer, by SE transpose. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_transposeOut_ci(const AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs,
                                                              dataType *restrict pRows,
                                                              dataType *restrict pOutLocal)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const int32_t                                          eleCount = c7x::element_count_of<vec>::value;
   const uint8_t                                         *pBlock   = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamDeinterleave = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE7_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamDeinterleave = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA5_PARAM_OFFSET);
   const int32_t    nVecs =
       (int32_t) pKerPrivArgs->numSamples * AUDIOLIB_ceilingDiv((int32_t) pKerPrivArgs->numChannels, eleCount);

   __SE0_OPEN(pRows, seParamDeinterleave);
   __SA0_OPEN(saParamDeinterleave);
   /* ii = 1 cycle per vector for float and double (C7504 and C7524, from the compiled .asm), the floor of one
      vector store per cycle. */
#pragma MUST_ITERATE(1, , )
   for (int32_t counter = 0; counter < nVecs; counter++) {
      vec     inVec = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpred = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addr  = c7x::strm_agen<0, vec>::get_adv(pOutLocal);
      __vstore_pred(vpred, addr, inVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();
}

/* Linear Delay: in every delay row the newest maxDelay samples move to the start, the next frame's history. With
   maxDelay 0 nothing moves: slideVecs is 0, and the stream, opened at the row start (slideOffset 0) with ICNT 1,
   reads one sample. */
template <typename dataType>
static inline void AUDIOLIB_delayNChannelGain_slide_ci(const AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs,
                                                       dataType *restrict pDelayLocal)
{
   typedef typename c7x::make_full_vector<dataType>::type vec;
   const uint8_t                                         *pBlock = pKerPrivArgs->bufPblock;

   __SE_TEMPLATE_v1 seParamSlide = *(__SE_TEMPLATE_v1 *) (pBlock + SE_SE4_PARAM_OFFSET);
   __SA_TEMPLATE_v1 saParamSlide = *(__SA_TEMPLATE_v1 *) (pBlock + SE_SA2_PARAM_OFFSET);
   const int32_t    slideVecs    = pKerPrivArgs->slideVecs;

   __SE0_OPEN(&pDelayLocal[pKerPrivArgs->slideOffset], seParamSlide);
   __SA0_OPEN(saParamSlide);
   /* ii = 1 cycle per vector for float and double (C7504 and C7524, from the compiled .asm), the floor of one
      vector store per cycle. */
   for (int32_t counter = 0; counter < slideVecs; counter++) {
      vec     delayVec = c7x::strm_eng<0, vec>::get_adv();
      __vpred vpred    = c7x::strm_agen<0, vec>::get_vpred();
      vec    *addr     = c7x::strm_agen<0, vec>::get_adv(pDelayLocal);
      __vstore_pred(vpred, addr, delayVec);
   }
   __SE0_CLOSE();
   __SA0_CLOSE();
}

/* De-interleaved data, linear delay rows, every channel with the same delay. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinear_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                void *restrict pIn,
                                                                void *restrict pGain,
                                                                void *restrict pGainStart,
                                                                void *restrict pDelay,
                                                                void *restrict pOut,
                                                                void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_planarLinear_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pOut;
   (void) pScratch;

   // Linear rows never wrap: the frame goes to column maxDelay
   const int32_t firstRows = (int32_t) pKerPrivArgs->numSamples;

   // 1. Input frame -> delay rows
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, pInLocal, pDelayLocal, numChannels, firstRows,
                                                       pKerPrivArgs->writeIdx);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readOneLoop_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain, (dataType *) pGainStart,
                                                       pDelayLocal, pRows);

   // Linear Delay: the newest maxDelay samples become the next frame's history
   AUDIOLIB_delayNChannelGain_slide_ci<dataType>(pKerPrivArgs, pDelayLocal);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinear_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pGain,
                                                                                void *restrict pGainStart,
                                                                                void *restrict pDelay,
                                                                                void *restrict pOut,
                                                                                void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinear_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                 void *restrict pIn,
                                                                                 void *restrict pGain,
                                                                                 void *restrict pGainStart,
                                                                                 void *restrict pDelay,
                                                                                 void *restrict pOut,
                                                                                 void *restrict pScratch);

/* De-interleaved data, linear delay rows, delays that differ between channels. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                          void *restrict pIn,
                                                                          void *restrict pGain,
                                                                          void *restrict pGainStart,
                                                                          void *restrict pDelay,
                                                                          void *restrict pOut,
                                                                          void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pOut;
   (void) pScratch;

   // Linear rows never wrap: the frame goes to column maxDelay
   const int32_t firstRows = (int32_t) pKerPrivArgs->numSamples;

   // 1. Input frame -> delay rows
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, pInLocal, pDelayLocal, numChannels, firstRows,
                                                       pKerPrivArgs->writeIdx);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readPerChannel_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain,
                                                          (dataType *) pGainStart, pDelayLocal, pRows);

   // Linear Delay: the newest maxDelay samples become the next frame's history
   AUDIOLIB_delayNChannelGain_slide_ci<dataType>(pKerPrivArgs, pDelayLocal);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                          void *restrict pIn,
                                                                                          void *restrict pGain,
                                                                                          void *restrict pGainStart,
                                                                                          void *restrict pDelay,
                                                                                          void *restrict pOut,
                                                                                          void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarLinearPerChannel_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                           void *restrict pIn,
                                                                                           void *restrict pGain,
                                                                                           void *restrict pGainStart,
                                                                                           void *restrict pDelay,
                                                                                           void *restrict pOut,
                                                                                           void *restrict pScratch);

/* De-interleaved data, circular delay rings, every channel with the same delay. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircular_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                  void *restrict pIn,
                                                                  void *restrict pGain,
                                                                  void *restrict pGainStart,
                                                                  void *restrict pDelay,
                                                                  void *restrict pOut,
                                                                  void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_planarCircular_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pOut;
   (void) pScratch;

   // The frame goes from the ring position on, split where it crosses the end of the ring:
   // secondRows = max(writeIdx + numSamples - delayBuffSize, 0), without a branch
   const int32_t overflow   = pKerPrivArgs->writeIdx + (int32_t) pKerPrivArgs->numSamples - pKerPrivArgs->delayBuffSize;
   const int32_t secondRows = overflow & ~(overflow >> 31);
   const int32_t firstRows  = (int32_t) pKerPrivArgs->numSamples - secondRows;
   const int32_t hasSecond  = (int32_t) (secondRows > 0);

   // 1. Input frame -> delay rows; the second part runs only when the frame crosses the ring's end
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, pInLocal, pDelayLocal, numChannels, firstRows,
                                                       pKerPrivArgs->writeIdx);
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, &pInLocal[firstRows * hasSecond], pDelayLocal,
                                                       numChannels, secondRows, 0);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readOneLoop_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain, (dataType *) pGainStart,
                                                       pDelayLocal, pRows);

   // Circular Delay: the write position moves on by one frame
   pKerPrivArgs->writeIdx =
       (int32_t) (((uint32_t) pKerPrivArgs->writeIdx + pKerPrivArgs->numSamples) & pKerPrivArgs->delayMask);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircular_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                  void *restrict pIn,
                                                                                  void *restrict pGain,
                                                                                  void *restrict pGainStart,
                                                                                  void *restrict pDelay,
                                                                                  void *restrict pOut,
                                                                                  void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircular_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                   void *restrict pIn,
                                                                                   void *restrict pGain,
                                                                                   void *restrict pGainStart,
                                                                                   void *restrict pDelay,
                                                                                   void *restrict pOut,
                                                                                   void *restrict pScratch);

/* De-interleaved data, circular delay rings, delays that differ between channels. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                            void *restrict pIn,
                                                                            void *restrict pGain,
                                                                            void *restrict pGainStart,
                                                                            void *restrict pDelay,
                                                                            void *restrict pOut,
                                                                            void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pOut;
   (void) pScratch;

   // The frame goes from the ring position on, split where it crosses the end of the ring:
   // secondRows = max(writeIdx + numSamples - delayBuffSize, 0), without a branch
   const int32_t overflow   = pKerPrivArgs->writeIdx + (int32_t) pKerPrivArgs->numSamples - pKerPrivArgs->delayBuffSize;
   const int32_t secondRows = overflow & ~(overflow >> 31);
   const int32_t firstRows  = (int32_t) pKerPrivArgs->numSamples - secondRows;
   const int32_t hasSecond  = (int32_t) (secondRows > 0);

   // 1. Input frame -> delay rows; the second part runs only when the frame crosses the ring's end
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, pInLocal, pDelayLocal, numChannels, firstRows,
                                                       pKerPrivArgs->writeIdx);
   AUDIOLIB_delayNChannelGain_writePlanar_ci<dataType>(pBlock, &pInLocal[firstRows * hasSecond], pDelayLocal,
                                                       numChannels, secondRows, 0);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readPerChannel_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain,
                                                          (dataType *) pGainStart, pDelayLocal, pRows);

   // Circular Delay: the write position moves on by one frame
   pKerPrivArgs->writeIdx =
       (int32_t) (((uint32_t) pKerPrivArgs->writeIdx + pKerPrivArgs->numSamples) & pKerPrivArgs->delayMask);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                   void *restrict pIn,
                                                                   void *restrict pGain,
                                                                   void *restrict pGainStart,
                                                                   void *restrict pDelay,
                                                                   void *restrict pOut,
                                                                   void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_planarCircularPerChannel_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pGain,
                                                                    void *restrict pGainStart,
                                                                    void *restrict pDelay,
                                                                    void *restrict pOut,
                                                                    void *restrict pScratch);

/* Interleaved data, linear delay rows, every channel with the same delay. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                    void *restrict pIn,
                                                                    void *restrict pGain,
                                                                    void *restrict pGainStart,
                                                                    void *restrict pDelay,
                                                                    void *restrict pOut,
                                                                    void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pScratch;

   // Linear rows never wrap: the frame goes to column maxDelay
   const int32_t firstRows = (int32_t) pKerPrivArgs->numSamples;

   // 1. Input frame -> delay rows
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, pInLocal, pDelayLocal, numChannels, pKerPrivArgs->strideInElements, firstRows, pKerPrivArgs->writeIdx);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readOneLoop_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain, (dataType *) pGainStart,
                                                       pDelayLocal, pRows);

   // 3. Output rows -> interleaved output
   AUDIOLIB_delayNChannelGain_transposeOut_ci<dataType>(pKerPrivArgs, pRows, (dataType *) pOut);

   // Linear Delay: the newest maxDelay samples become the next frame's history
   AUDIOLIB_delayNChannelGain_slide_ci<dataType>(pKerPrivArgs, pDelayLocal);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                    void *restrict pIn,
                                                                                    void *restrict pGain,
                                                                                    void *restrict pGainStart,
                                                                                    void *restrict pDelay,
                                                                                    void *restrict pOut,
                                                                                    void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinear_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                     void *restrict pIn,
                                                                                     void *restrict pGain,
                                                                                     void *restrict pGainStart,
                                                                                     void *restrict pDelay,
                                                                                     void *restrict pOut,
                                                                                     void *restrict pScratch);

/* Interleaved data, linear delay rows, delays that differ between channels. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                              void *restrict pIn,
                                                                              void *restrict pGain,
                                                                              void *restrict pGainStart,
                                                                              void *restrict pDelay,
                                                                              void *restrict pOut,
                                                                              void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pScratch;

   // Linear rows never wrap: the frame goes to column maxDelay
   const int32_t firstRows = (int32_t) pKerPrivArgs->numSamples;

   // 1. Input frame -> delay rows
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, pInLocal, pDelayLocal, numChannels, pKerPrivArgs->strideInElements, firstRows, pKerPrivArgs->writeIdx);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readPerChannel_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain,
                                                          (dataType *) pGainStart, pDelayLocal, pRows);

   // 3. Output rows -> interleaved output
   AUDIOLIB_delayNChannelGain_transposeOut_ci<dataType>(pKerPrivArgs, pRows, (dataType *) pOut);

   // Linear Delay: the newest maxDelay samples become the next frame's history
   AUDIOLIB_delayNChannelGain_slide_ci<dataType>(pKerPrivArgs, pDelayLocal);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                     void *restrict pIn,
                                                                     void *restrict pGain,
                                                                     void *restrict pGainStart,
                                                                     void *restrict pDelay,
                                                                     void *restrict pOut,
                                                                     void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_interleaveLinearPerChannel_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pGain,
                                                                      void *restrict pGainStart,
                                                                      void *restrict pDelay,
                                                                      void *restrict pOut,
                                                                      void *restrict pScratch);

/* Interleaved data, circular delay rings, every channel with the same delay. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                      void *restrict pIn,
                                                                      void *restrict pGain,
                                                                      void *restrict pGainStart,
                                                                      void *restrict pDelay,
                                                                      void *restrict pOut,
                                                                      void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pScratch;

   // The frame goes from the ring position on, split where it crosses the end of the ring:
   // secondRows = max(writeIdx + numSamples - delayBuffSize, 0), without a branch
   const int32_t overflow   = pKerPrivArgs->writeIdx + (int32_t) pKerPrivArgs->numSamples - pKerPrivArgs->delayBuffSize;
   const int32_t secondRows = overflow & ~(overflow >> 31);
   const int32_t firstRows  = (int32_t) pKerPrivArgs->numSamples - secondRows;
   const int32_t hasSecond  = (int32_t) (secondRows > 0);

   // 1. Input frame -> delay rows; the second part runs only when the frame crosses the ring's end
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, pInLocal, pDelayLocal, numChannels, pKerPrivArgs->strideInElements, firstRows, pKerPrivArgs->writeIdx);
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, &pInLocal[firstRows * pKerPrivArgs->strideInElements * hasSecond], pDelayLocal, numChannels,
       pKerPrivArgs->strideInElements, secondRows, 0);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readOneLoop_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain, (dataType *) pGainStart,
                                                       pDelayLocal, pRows);

   // 3. Output rows -> interleaved output
   AUDIOLIB_delayNChannelGain_transposeOut_ci<dataType>(pKerPrivArgs, pRows, (dataType *) pOut);

   // Circular Delay: the write position moves on by one frame
   pKerPrivArgs->writeIdx =
       (int32_t) (((uint32_t) pKerPrivArgs->writeIdx + pKerPrivArgs->numSamples) & pKerPrivArgs->delayMask);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                                      void *restrict pIn,
                                                                                      void *restrict pGain,
                                                                                      void *restrict pGainStart,
                                                                                      void *restrict pDelay,
                                                                                      void *restrict pOut,
                                                                                      void *restrict pScratch);

template AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircular_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                                       void *restrict pIn,
                                                                                       void *restrict pGain,
                                                                                       void *restrict pGainStart,
                                                                                       void *restrict pDelay,
                                                                                       void *restrict pOut,
                                                                                       void *restrict pScratch);

/* Interleaved data, circular delay rings, delays that differ between channels. */
template <typename dataType>
AUDIOLIB_STATUS AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci(AUDIOLIB_kernelHandle handle,
                                                                                void *restrict pIn,
                                                                                void *restrict pGain,
                                                                                void *restrict pGainStart,
                                                                                void *restrict pDelay,
                                                                                void *restrict pOut,
                                                                                void *restrict pScratch)
{
   AUDIOLIB_delayNChannelGain_PrivArgs *pKerPrivArgs = (AUDIOLIB_delayNChannelGain_PrivArgs *) handle;

   AUDIOLIB_DEBUGPRINTFN(0, "Enter AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci \n");

   const uint8_t *pBlock          = pKerPrivArgs->bufPblock;
   const int32_t  numChannels     = (int32_t) pKerPrivArgs->numChannels;
   dataType *restrict pInLocal    = (dataType *) pIn;
   dataType *restrict pDelayLocal = (dataType *) pDelay;
   dataType *restrict pRamp       = (dataType *) ((uint8_t *) handle + AUDIOLIB_DELAYNCHANNELGAIN_RAMP_OFFSET);
   dataType *restrict pRows       = (dataType *) pScratch;

   // The frame goes from the ring position on, split where it crosses the end of the ring:
   // secondRows = max(writeIdx + numSamples - delayBuffSize, 0), without a branch
   const int32_t overflow   = pKerPrivArgs->writeIdx + (int32_t) pKerPrivArgs->numSamples - pKerPrivArgs->delayBuffSize;
   const int32_t secondRows = overflow & ~(overflow >> 31);
   const int32_t firstRows  = (int32_t) pKerPrivArgs->numSamples - secondRows;
   const int32_t hasSecond  = (int32_t) (secondRows > 0);

   // 1. Input frame -> delay rows; the second part runs only when the frame crosses the ring's end
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, pInLocal, pDelayLocal, numChannels, pKerPrivArgs->strideInElements, firstRows, pKerPrivArgs->writeIdx);
   AUDIOLIB_delayNChannelGain_writeInterleave_ci<dataType>(
       pBlock, &pInLocal[firstRows * pKerPrivArgs->strideInElements * hasSecond], pDelayLocal, numChannels,
       pKerPrivArgs->strideInElements, secondRows, 0);

   // 2. Delayed samples x ramped gain -> output rows
   AUDIOLIB_delayNChannelGain_readPerChannel_ci<dataType>(pKerPrivArgs, pRamp, (dataType *) pGain,
                                                          (dataType *) pGainStart, pDelayLocal, pRows);

   // 3. Output rows -> interleaved output
   AUDIOLIB_delayNChannelGain_transposeOut_ci<dataType>(pKerPrivArgs, pRows, (dataType *) pOut);

   // Circular Delay: the write position moves on by one frame
   pKerPrivArgs->writeIdx =
       (int32_t) (((uint32_t) pKerPrivArgs->writeIdx + pKerPrivArgs->numSamples) & pKerPrivArgs->delayMask);

   return AUDIOLIB_SUCCESS;
}

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci<float>(AUDIOLIB_kernelHandle handle,
                                                                       void *restrict pIn,
                                                                       void *restrict pGain,
                                                                       void *restrict pGainStart,
                                                                       void *restrict pDelay,
                                                                       void *restrict pOut,
                                                                       void *restrict pScratch);

template AUDIOLIB_STATUS
AUDIOLIB_delayNChannelGain_interleaveCircularPerChannel_exec_ci<double>(AUDIOLIB_kernelHandle handle,
                                                                        void *restrict pIn,
                                                                        void *restrict pGain,
                                                                        void *restrict pGainStart,
                                                                        void *restrict pDelay,
                                                                        void *restrict pOut,
                                                                        void *restrict pScratch);
