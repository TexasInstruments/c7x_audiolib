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

/* 2 channels, planar (one row per channel), 16 samples per frame, linear delay rows. Delays are in
   samples; the sampling rate only sets the smoothing coefficient (smoothing time in ms). */
static const uint32_t NUM_CHANNELS     = 2U;
static const uint32_t NUM_SAMPLES      = 16U;
static const uint32_t NUM_FRAMES       = 2U; /* per set() */
static const uint32_t SAMPLES_PER_LINE = 8U;
static const int32_t  SAMPLING_RATE    = 1000; /* 1 sample = 1 ms */
static const uint32_t MAX_DELAY        = 10U;     /* samples */

/* Linear mode: each delay row holds maxDelay samples of history followed by the frame. (Circular
   mode: a power-of-two ring of at least 128 elements, pDelay aligned to the row stride.) */
static const uint32_t DELAY_ROW_LEN = MAX_DELAY + NUM_SAMPLES;

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   AUDIOLIB_smoothedDelayNChannel_InitArgs kerInitArgs;
   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.interleave   = AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
   kerInitArgs.mode         = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR; /* or _CIRCULAR: same output */
   kerInitArgs.samplingRate = SAMPLING_RATE;
   kerInitArgs.maxDelay     = MAX_DELAY;

   AUDIOLIB_bufParams2D_t bufParamsIn;
   bufParamsIn.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn.dim_x     = NUM_SAMPLES;
   bufParamsIn.dim_y     = NUM_CHANNELS;
   bufParamsIn.stride_y  = (int32_t) (NUM_SAMPLES * sizeof(float));

   AUDIOLIB_bufParams2D_t bufParamsOut = bufParamsIn;

   AUDIOLIB_bufParams2D_t bufParamsDelay;
   bufParamsDelay.data_type = AUDIOLIB_FLOAT32;
   bufParamsDelay.dim_x     = DELAY_ROW_LEN;
   bufParamsDelay.dim_y     = NUM_CHANNELS;
   bufParamsDelay.stride_y  = (int32_t) (DELAY_ROW_LEN * sizeof(float));

   /* Buffers: input, output, the delay rows (owned by the application, cleared to zero once and kept
      between exec() calls), the handle and, after init, the scratch. All 64-byte aligned. */
   float *in     = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_CHANNELS * NUM_SAMPLES * sizeof(float));
   float *out    = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_CHANNELS * NUM_SAMPLES * sizeof(float));
   float *pDelay = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_CHANNELS * DELAY_ROW_LEN * sizeof(float));

   const int32_t         handleSize = AUDIOLIB_smoothedDelayNChannel_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = (handleSize > 0) ? memalign(AUDIOLIB_L2DATA_ALIGNMENT, (size_t) handleSize) : NULL;
   void                 *pScratch   = NULL;

   if ((in == NULL) || (out == NULL) || (pDelay == NULL) || (handle == NULL)) {
      status = AUDIOLIB_ERR_NULL_POINTER;
   }
   else {
      (void) memset(pDelay, 0, NUM_CHANNELS * DELAY_ROW_LEN * sizeof(float));
   }

   /* init checkparams */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_init_checkParams(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                               &kerInitArgs);
   }

   /* init: every channel starts at delay 0 */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut, &kerInitArgs);
   }

   /* Scratch for exec(), sized at init (planar: the cross-fade weight table). */
   if (status == AUDIOLIB_SUCCESS) {
      const int32_t scratchSize = AUDIOLIB_smoothedDelayNChannel_getScratchSize(handle);
      pScratch = (scratchSize > 0) ? memalign(AUDIOLIB_L2DATA_ALIGNMENT, (size_t) scratchSize) : NULL;
      if (pScratch == NULL) {
         status = AUDIOLIB_ERR_NULL_POINTER;
      }
   }

   /* exec checkparams: the same buffers are used for every frame, so check them once */
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_exec_checkParams(handle, in, pDelay, out, pScratch);
   }

   /* Input: a ramp x[t] = t on both channels, continued across all frames, so the output shows the
      delay as an offset, y[t] = t - D (0 while the delay line is still empty). */
   uint32_t t = 0U;

   AUDIOLIB_smoothedDelayNChannel_SetArgs kerSetArgs;

   /* Initial delays: ch0 2, ch1 5. smoothingTime 0 applies them at once (no fade): the running delays
      start here instead of at 0 from init. */
   uint32_t initialDelay[NUM_CHANNELS] = {2U, 5U};

   kerSetArgs.delay         = initialDelay;
   kerSetArgs.smoothingTime = 0.0f;

   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
   }

   /* Target delays, set right after (before the first frame): ch0 glides from 2 to 4 with a 2 ms time
      constant instead of jumping; all channels share one fade, and ch1, whose delay does not change,
      passes unchanged. */
   uint32_t targetDelay[NUM_CHANNELS] = {4U, 5U};

   kerSetArgs.delay         = targetDelay;
   kerSetArgs.smoothingTime = 2.0f; /* ms */

   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
   }

   if (status == AUDIOLIB_SUCCESS) {
      (void) printf("\n Initial delay ch0 2, ch1 5 -> target ch0 4, ch1 5, smoothing 2 ms \n");
   }

   /* exec, one frame per call */
   for (uint32_t frame = 0U; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      for (uint32_t ch = 0U; ch < NUM_CHANNELS; ch++) {
         for (uint32_t s = 0U; s < NUM_SAMPLES; s++) {
            in[(ch * NUM_SAMPLES) + s] = (float) (t + s);
         }
      }

      status = AUDIOLIB_smoothedDelayNChannel_exec(handle, in, pDelay, out, pScratch);

      (void) printf("\n frame %" PRIu32 " (t = %" PRIu32 " .. %" PRIu32 ")", frame, t, (t + NUM_SAMPLES) - 1U);
      for (uint32_t ch = 0U; ch < NUM_CHANNELS; ch++) {
         (void) printf("\n   ch%" PRIu32 ":", ch);
         for (uint32_t s = 0U; s < NUM_SAMPLES; s++) {
            if ((s != 0U) && ((s % SAMPLES_PER_LINE) == 0U)) {
               (void) printf("\n        ");
            }
            (void) printf(" %6.2f", (double) out[(ch * NUM_SAMPLES) + s]);
         }
      }
      (void) printf("\n");
      t += NUM_SAMPLES;
   }

   /* New target while running: ch1 glides from 5 to 3 (the running delays are the start point, so no
      smoothingTime 0 set() is needed here); ch0 stays at 4. */
   uint32_t newTargetDelay[NUM_CHANNELS] = {4U, 3U};

   kerSetArgs.delay         = newTargetDelay;
   kerSetArgs.smoothingTime = 2.0f; /* ms */

   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
   }

   if (status == AUDIOLIB_SUCCESS) {
      (void) printf("\n New target, smoothing 2 ms: ch0 stays 4, ch1 5 -> 3 \n");
   }

   /* exec, one frame per call */
   for (uint32_t frame = 0U; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      for (uint32_t ch = 0U; ch < NUM_CHANNELS; ch++) {
         for (uint32_t s = 0U; s < NUM_SAMPLES; s++) {
            in[(ch * NUM_SAMPLES) + s] = (float) (t + s);
         }
      }

      status = AUDIOLIB_smoothedDelayNChannel_exec(handle, in, pDelay, out, pScratch);

      (void) printf("\n frame %" PRIu32 " (t = %" PRIu32 " .. %" PRIu32 ")", frame, t, (t + NUM_SAMPLES) - 1U);
      for (uint32_t ch = 0U; ch < NUM_CHANNELS; ch++) {
         (void) printf("\n   ch%" PRIu32 ":", ch);
         for (uint32_t s = 0U; s < NUM_SAMPLES; s++) {
            if ((s != 0U) && ((s % SAMPLES_PER_LINE) == 0U)) {
               (void) printf("\n        ");
            }
            (void) printf(" %6.2f", (double) out[(ch * NUM_SAMPLES) + s]);
         }
      }
      (void) printf("\n");
      t += NUM_SAMPLES;
   }

   /* Expected:
        initial -> target, frame 0: ch0 from t - 2 towards t - 4: (t - 4) + 2 w, w = exp(-t / 2) falling
                                    from 1 (taps before t = 0 read the zeroed history, so the start is
                                    0 0 0 0.14 0.16 1.10 2.06 3.04 4.02 ... 11.00)
                                    ch1 t - 5 (its delay did not change)
                           frame 1: ch0 t - 4 (fade over)        ch1 t - 5
        new target,        frame 0: ch0 t - 4 (unchanged)
                                    ch1 from t - 5 towards t - 3 without a step: 27.79 29.26 30.55 31.73
                                    ... 44.00 (an instant switch would jump from 26 at t = 31 to 29 at
                                    t = 32: an audible click)
                           frame 1: ch0 t - 4                    ch1 t - 3 (fade over) */
   (void) printf("Status: %" PRId32 "\n", (int32_t) status);

   free(pScratch);
   free(handle);
   free(pDelay);
   free(out);
   free(in);

   return (status == AUDIOLIB_SUCCESS) ? 0 : 1;
}
