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
#include <cstdio>
#include <cstdlib>
#include <stdint.h>

#define NUM_CHANNELS (2)
#define NUM_SAMPLES (8)
#define NUM_FRAMES (3)

template <typename dataType>
static AUDIOLIB_STATUS runEffectBlend(AUDIOLIB_kernelHandle handle,
                                      uint32_t              dataType_e,
                                      const dataType        dry[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES],
                                      const dataType        wet[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES])
{
   AUDIOLIB_STATUS               status = AUDIOLIB_SUCCESS;
   AUDIOLIB_effectBlend_InitArgs kerInitArgs;
   AUDIOLIB_effectBlend_SetArgs  kerSetArgs;
   AUDIOLIB_bufParams2D_t        bufParams;
   dataType                      frameDry[NUM_CHANNELS * NUM_SAMPLES];
   dataType                      frameWet[NUM_CHANNELS * NUM_SAMPLES];
   dataType                      frameOut[NUM_CHANNELS * NUM_SAMPLES];

   // dry, wet and output share one geometry: non-interleaved, NUM_CHANNELS rows of NUM_SAMPLES
   bufParams.data_type = dataType_e;
   bufParams.dim_x     = NUM_SAMPLES;
   bufParams.dim_y     = NUM_CHANNELS;
   bufParams.stride_y  = NUM_SAMPLES * sizeof(dataType);

   kerInitArgs.funcStyle     = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.samplingRate  = 48000;
   kerInitArgs.isInterleaved = 0;

   kerSetArgs.mix           = 0.5f; // 50 % wet
   kerSetArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY;
   kerSetArgs.smoothingTime = 0.1f; // msec

   // init checkparams
   status = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);

   // init
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);

   // set
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_effectBlend_set(handle, &kerSetArgs);

   for (uint32_t frame = 0; (frame < NUM_FRAMES) && (status == AUDIOLIB_SUCCESS); frame++) {
      for (uint32_t i = 0; i < NUM_CHANNELS * NUM_SAMPLES; i++) {
         frameDry[i] = dry[frame][i];
         frameWet[i] = wet[frame][i];
      }

      // exec checkparams
      status = AUDIOLIB_effectBlend_exec_checkParams(handle, frameDry, frameWet, frameOut);

      // exec
      if (status == AUDIOLIB_SUCCESS)
         status = AUDIOLIB_effectBlend_exec(handle, frameDry, frameWet, frameOut);

      // print output for this frame
      printf("frame %u output : ", frame);
      for (uint32_t i = 0; i < NUM_CHANNELS * NUM_SAMPLES; i++) {
         printf("%10g, ", (double) frameOut[i]);
      }
      printf("\n");
   }

   return status;
}

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{

   // clang-format off

   float dry[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES] = {
      { 0.71649936, -0.13543484,  0.50923542, -0.54119591,  0.19242506, -0.38308575,  0.84567145, -0.95629663,
       -0.99152828,  0.61234567, -0.24567145,  0.05629663,  0.87654321, -0.43210987,  0.32109876, -0.76543210},
      {-0.65432109,  0.54321098, -0.43210987,  0.93210987, -0.82109876,  0.71098765, -0.10987654,  0.49876543,
        0.38765432, -0.97654321,  0.16543210, -0.85432109,  0.74321098, -0.63210987,  0.52109876, -0.21098765},
      { 0.25000000, -0.25000000,  0.50000000, -0.50000000,  0.75000000, -0.75000000,  0.12500000, -0.12500000,
        0.37500000, -0.37500000,  0.62500000, -0.62500000,  0.87500000, -0.87500000,  0.06250000, -0.06250000},
   };

   float wet[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES] = {
      {-0.31000000,  0.42000000, -0.53000000,  0.64000000, -0.75000000,  0.86000000, -0.97000000,  0.08000000,
        0.19000000, -0.20000000,  0.31000000, -0.42000000,  0.53000000, -0.64000000,  0.75000000, -0.86000000},
      { 0.11111111, -0.22222222,  0.33333333, -0.44444444,  0.55555555, -0.66666666,  0.77777777, -0.88888888,
        0.99999999, -0.11111111,  0.22222222, -0.33333333,  0.44444444, -0.55555555,  0.66666666, -0.77777777},
      { 0.90000000, -0.80000000,  0.70000000, -0.60000000,  0.50000000, -0.40000000,  0.30000000, -0.20000000,
        0.10000000, -0.10000000,  0.20000000, -0.30000000,  0.40000000, -0.50000000,  0.60000000, -0.70000000},
   };

   // clang-format on

   double dryD[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES];
   double wetD[NUM_FRAMES][NUM_CHANNELS * NUM_SAMPLES];
   for (uint32_t frame = 0; frame < NUM_FRAMES; frame++) {
      for (uint32_t i = 0; i < NUM_CHANNELS * NUM_SAMPLES; i++) {
         dryD[frame][i] = (double) dry[frame][i];
         wetD[frame][i] = (double) wet[frame][i];
      }
   }

   AUDIOLIB_STATUS               status;
   AUDIOLIB_effectBlend_InitArgs kerInitArgs = {};
   int32_t                       handleSize  = AUDIOLIB_effectBlend_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle         handle      = malloc(handleSize);

   printf("\n FLOAT \n");
   status = runEffectBlend<float>(handle, AUDIOLIB_FLOAT32, dry, wet);

   printf("\n DOUBLE \n");
   if (status == AUDIOLIB_SUCCESS)
      status = runEffectBlend<double>(handle, AUDIOLIB_FLOAT64, dryD, wetD);

   free(handle);
   return (status == AUDIOLIB_SUCCESS) ? 0 : 1;
}
