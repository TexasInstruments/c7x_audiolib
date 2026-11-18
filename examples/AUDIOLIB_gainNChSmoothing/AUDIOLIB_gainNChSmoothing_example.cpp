// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_types.h"
#include "audiolib.h"
#include <cstdio>
#include <malloc.h>
#include <stdint.h>

#define NUM_CHANNELS (2)
#define NUM_SAMPLES (8)
#define NUM_FRAMES (3)

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{
   AUDIOLIB_STATUS                    status = AUDIOLIB_SUCCESS;
   AUDIOLIB_gainNChSmoothing_InitArgs kerInitArgs;
   AUDIOLIB_gainNChSmoothing_SetArgs  kerSetArgs;

   // Planar float buffers: NUM_CHANNELS rows of NUM_SAMPLES samples, 64-byte aligned.
   // Input is all ones, so every printed output sample is the gain applied to it.
   float *in  = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_CHANNELS * NUM_SAMPLES * sizeof(float));
   float *out = (float *) memalign(AUDIOLIB_L2DATA_ALIGNMENT, NUM_CHANNELS * NUM_SAMPLES * sizeof(float));

   for (int32_t i = 0; i < NUM_CHANNELS * NUM_SAMPLES; i++) {
      in[i]  = 1.0f;
      out[i] = 0.0f;
   }

   kerInitArgs.funcStyle     = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.samplingRate  = 8000.0f;
   kerInitArgs.isInterleaved = 0;

   // The handle holds per-channel state read with full-width vector loads: align it
   int32_t               handleSize = AUDIOLIB_gainNChSmoothing_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = memalign(AUDIOLIB_L2DATA_ALIGNMENT, handleSize);

   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut;

   // fill in input and output buffer parameters (planar: dim_x = samples, dim_y = channels)
   bufParamsIn.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn.dim_x     = NUM_SAMPLES;
   bufParamsIn.dim_y     = NUM_CHANNELS;
   bufParamsIn.stride_y  = NUM_SAMPLES * sizeof(float);

   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = NUM_SAMPLES;
   bufParamsOut.dim_y     = NUM_CHANNELS;
   bufParamsOut.stride_y  = NUM_SAMPLES * sizeof(float);

   // init checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_gainNChSmoothing_init_checkParams(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   // init
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_gainNChSmoothing_init(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   // exec checkparams: the same buffers are used for every frame, so check them once
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_gainNChSmoothing_exec_checkParams(handle, in, out);

   // SYMMETRIC: both channels start at unity (set by init) and ramp to their gains over 2 ms
   // (16 samples at 8 kHz, i.e. two frames), constant dB per sample
   float gain[NUM_CHANNELS] = {0.5f, 0.25f};

   kerSetArgs.gain     = gain;
   kerSetArgs.fadeTime = 2.0f;
   kerSetArgs.fadeType = AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SYMMETRIC;

   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_gainNChSmoothing_set(handle, &kerSetArgs);

   if (status == AUDIOLIB_SUCCESS)
      printf("\n SYMMETRIC fade, 2 ms: ch0 1.0 -> 0.5, ch1 1.0 -> 0.25 \n");

   // exec, one frame per call
   for (int32_t frame = 0; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      status = AUDIOLIB_gainNChSmoothing_exec(handle, in, out);

      printf("\n frame %d", frame);
      for (int32_t ch = 0; ch < NUM_CHANNELS; ch++) {
         printf("\n   ch%d: ", ch);
         for (int32_t s = 0; s < NUM_SAMPLES; s++) {
            printf("%9.6f, ", out[ch * NUM_SAMPLES + s]);
         }
      }
      printf("\n");
   }

   // SMOOTH: fade from the running gains and move ch1 to a new gain
   // with a 0.125 ms time constant (one sample); once both channels are within tolerance of their
   // targets they snap onto them and later frames are a plain multiply
   float gainSmooth[NUM_CHANNELS] = {0.5f, 0.75f};

   kerSetArgs.gain     = gainSmooth;
   kerSetArgs.fadeTime = 0.125f;
   kerSetArgs.fadeType = AUDIOLIB_GAINNCHSMOOTHING_FADE_TYPE_SMOOTH;

   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_gainNChSmoothing_set(handle, &kerSetArgs);

   if (status == AUDIOLIB_SUCCESS)
      printf("\n SMOOTH fade, tau 0.125 ms: ch0 stays 0.5, ch1 0.25 -> 0.75 \n");

   // exec, one frame per call
   for (int32_t frame = 0; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      status = AUDIOLIB_gainNChSmoothing_exec(handle, in, out);

      printf("\n frame %d", frame);
      for (int32_t ch = 0; ch < NUM_CHANNELS; ch++) {
         printf("\n   ch%d: ", ch);
         for (int32_t s = 0; s < NUM_SAMPLES; s++) {
            printf("%9.6f, ", out[ch * NUM_SAMPLES + s]);
         }
      }
      printf("\n");
   }

   if (status != AUDIOLIB_SUCCESS)
      printf("\n gainNChSmoothing example failed, status = %d \n", status);

   printf("\n\n");
   free(in);
   free(out);
   free(handle);
   return 0;
}
