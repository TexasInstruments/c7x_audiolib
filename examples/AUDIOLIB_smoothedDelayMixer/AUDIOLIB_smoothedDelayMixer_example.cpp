// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

/******************************************************************************/
/*                                                                            */
/* Includes                                                                   */
/*                                                                            */
/******************************************************************************/

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_types.h"
#include "audiolib.h"
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <malloc.h>

/******************************************************************************/
/*                                                                            */
/* Defines & Constants                                                        */
/*                                                                            */
/******************************************************************************/

/* 2 inputs mixed into 2 outputs, planar (one row per channel), 16 samples per frame, linear delay rows.
   Delays are in samples; the sampling rate only sets the smoothing coefficients (smoothing times in ms). */
static const uint32_t NUM_IN_CHANNELS  = 2U;
static const uint32_t NUM_OUT_CHANNELS = 2U;
static const uint32_t NUM_PATHS        = NUM_IN_CHANNELS * NUM_OUT_CHANNELS;
static const uint32_t NUM_SAMPLES      = 16U;
static const uint32_t NUM_FRAMES       = 2U;
static const uint32_t SAMPLES_PER_LINE = 8U;
static const int32_t  SAMPLING_RATE    = 1000; /* 1 sample = 1 ms */
static const uint32_t MAX_DELAY        = 10U;  /* samples */

/* Linear mode: each delay row (one per INPUT channel) holds maxDelay samples of history followed by the
   frame. (Circular mode: a power-of-two ring of at least 128 elements, pDelay aligned to the row stride.) */
static const uint32_t DELAY_ROW_LEN = MAX_DELAY + NUM_SAMPLES;

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_smoothedDelayMixer_InitArgs kerInitArgs;
   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.interleave   = AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
   kerInitArgs.mode         = AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR; /* or _CIRCULAR: same output */
   kerInitArgs.samplingRate = SAMPLING_RATE;
   kerInitArgs.maxDelay     = MAX_DELAY;

   AUDIOLIB_bufParams2D_t bufParamsIn;
   bufParamsIn.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn.dim_x     = NUM_SAMPLES;
   bufParamsIn.dim_y     = NUM_IN_CHANNELS;
   bufParamsIn.stride_y  = (int32_t) (NUM_SAMPLES * sizeof(float));

   AUDIOLIB_bufParams2D_t bufParamsOut;
   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = NUM_SAMPLES;
   bufParamsOut.dim_y     = NUM_OUT_CHANNELS;
   bufParamsOut.stride_y  = (int32_t) (NUM_SAMPLES * sizeof(float));

   AUDIOLIB_bufParams2D_t bufParamsDelay;
   bufParamsDelay.data_type = AUDIOLIB_FLOAT32;
   bufParamsDelay.dim_x     = DELAY_ROW_LEN;
   bufParamsDelay.dim_y     = NUM_IN_CHANNELS;
   bufParamsDelay.stride_y  = (int32_t) (DELAY_ROW_LEN * sizeof(float));

   /* Buffers: input, output, the delay rows (owned by the application, cleared to zero once and kept
      between exec() calls), the handle and, after init, the scratch. All 64-byte aligned. */
   float *in     = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_IN_CHANNELS * NUM_SAMPLES * sizeof(float));
   float *out    = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_OUT_CHANNELS * NUM_SAMPLES * sizeof(float));
   float *pDelay = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_IN_CHANNELS * DELAY_ROW_LEN * sizeof(float));

   const int32_t         handleSize = AUDIOLIB_smoothedDelayMixer_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = (handleSize > 0) ? memalign(AUDIOLIB_L2DATA_ALIGNMENT, (size_t) handleSize) : NULL;
   void                 *pScratch   = NULL;

   if ((in == NULL) || (out == NULL) || (pDelay == NULL) || (handle == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      (void) memset(pDelay, 0, NUM_IN_CHANNELS * DELAY_ROW_LEN * sizeof(float));
   }

   /* init checkparams */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayMixer_init_checkParams(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                            &kerInitArgs);
   }

   /* init: every path starts at delay 0 and gain 0 (silent until set()) */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayMixer_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut, &kerInitArgs);
   }

   /* Scratch for exec(), sized at init. */
   if (status == AUDIOLIB_SUCCESS) {
      const int32_t scratchSize = AUDIOLIB_smoothedDelayMixer_getScratchSize(handle);
      pScratch = (scratchSize > 0) ? memalign(AUDIOLIB_L2DATA_ALIGNMENT, (size_t) scratchSize) : NULL;
      if (pScratch == NULL) {
         status = AUDIOLIB_ERR_NULL_POINTER;
      }
   }

   /* exec checkparams: the same buffers are used for every frame, so check them once */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayMixer_exec_checkParams(handle, in, pDelay, out, pScratch);
   }

   /* Gains and delays per path, output-major: path p = out * NUM_IN_CHANNELS + in.
        out0 = 1.0  * in0[n - 2] + 0.5 * in1[n - 5]
        out1 = 0.25 * in0[n]     + 1.0 * in1[n - 9]
      Smoothing times of 0 apply them at once, so the output is exact. */
   float    gain[NUM_PATHS]  = {1.0f, 0.5f, 0.25f, 1.0f};
   uint32_t delay[NUM_PATHS] = {2U, 5U, 0U, 9U}; /* samples */

   AUDIOLIB_smoothedDelayMixer_SetArgs kerSetArgs;
   kerSetArgs.delay              = delay;
   kerSetArgs.gain               = gain;
   kerSetArgs.smoothingTimeDelay = 0.0f;
   kerSetArgs.smoothingTimeGain  = 0.0f;

   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs);
   }

   /* Frame 0: an impulse of 1 on input 0 at sample 0 and of 2 on input 1 at sample 10. Frame 1:
      silence, so only what the delay lines carried over from frame 0 comes out. */
   for (uint32_t frame = 0U; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      for (uint32_t i = 0U; i < NUM_IN_CHANNELS * NUM_SAMPLES; i++) {
         in[i] = 0.0f;
      }
      if (frame == 0U) {
         in[(0U * NUM_SAMPLES) + 0U]  = 1.0f;
         in[(1U * NUM_SAMPLES) + 10U] = 2.0f;
      }

      status = AUDIOLIB_smoothedDelayMixer_exec(handle, in, pDelay, out, pScratch);

      if (status == AUDIOLIB_SUCCESS) {
         (void) printf("Frame %" PRIu32 ":\n", frame);
         for (uint32_t ch = 0U; ch < NUM_OUT_CHANNELS; ch++) {
            (void) printf("  out%" PRIu32 ":", ch);
            for (uint32_t s = 0U; s < NUM_SAMPLES; s++) {
               if ((s != 0U) && ((s % SAMPLES_PER_LINE) == 0U)) {
                  (void) printf("\n       ");
               }
               (void) printf(" %5.2f", (double) out[(ch * NUM_SAMPLES) + s]);
            }
            (void) printf("\n");
         }
      }
   }

   /* Expected, every other sample 0:
        frame 0, out0: 1.00 at sample 2  (in0 delayed 2)
                       1.00 at sample 15 (0.5 * in1, delayed 5 from sample 10)
        frame 0, out1: 0.25 at sample 0  (0.25 * in0, no delay)
        frame 1, out1: 2.00 at sample 3  (in1 delayed 9 from sample 10 = sample 19, from the delay line) */
   (void) printf("Status: %" PRId32 "\n", (int32_t) status);

   free(pScratch);
   free(handle);
   free(pDelay);
   free(out);
   free(in);

   return (status == AUDIOLIB_SUCCESS) ? 0 : 1;
}
