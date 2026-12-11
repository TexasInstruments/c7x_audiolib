// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_types.h"
#include "audiolib.h"
#include <cstdio>
#include <cstdlib>
#include <stdint.h>

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{

   // Setup input and output buffers for single-precision datatypes
   // 2 channels x 8 samples per channel (planar), two frames
   float in0[2][16] = {{1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
                       {9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f,
                        2.0f}};

   float out[16] = {0.};

   // delay buffer: one row of 16 samples per channel (at least the largest delay + 8), cleared to zero
   float delay[32] = {0.};

   // channel 0 fades from 1 to 0.5, channel 1 fades in from 0 to 1; pGainStart holds the ramp start per channel
   float gain[2]      = {0.5f, 1.0f};
   float gainStart[2] = {1.0f, 0.0f};

   // handles and struct for call to kernel
   AUDIOLIB_STATUS                         status;
   AUDIOLIB_delayNChannelGain_InitArgs     kerInitArgs;

   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.interleave   = 0;
   kerInitArgs.mode         = AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR;
   kerInitArgs.numSamples   = 8;
   kerInitArgs.delaySize[0] = 2;
   kerInitArgs.delaySize[1] = 3;

   int32_t               handleSize = AUDIOLIB_delayNChannelGain_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_bufParams2D_t bufParamsIn;
   AUDIOLIB_bufParams2D_t bufParamsDelay;
   AUDIOLIB_bufParams2D_t bufParamsOut;

   // fill in input, delay and output buffer parameters
   bufParamsIn.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn.dim_x     = 8;
   bufParamsIn.dim_y     = 2;
   bufParamsIn.stride_y  = 8 * sizeof(float);

   bufParamsDelay.data_type = AUDIOLIB_FLOAT32;
   bufParamsDelay.dim_x     = 16;
   bufParamsDelay.dim_y     = 2;
   bufParamsDelay.stride_y  = 16 * sizeof(float);

   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = 8;
   bufParamsOut.dim_y     = 2;
   bufParamsOut.stride_y  = 8 * sizeof(float);

   status = AUDIOLIB_SUCCESS;

   // init checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_delayNChannelGain_init_checkParams(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                           &kerInitArgs);

   // init
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_delayNChannelGain_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut, &kerInitArgs);

   // planar data needs no scratch buffer (getScratchSize() returns 0), so pScratch is NULL
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_delayNChannelGain_exec_checkParams(handle, in0[0], gain, gainStart, delay, out, NULL);

   printf("\n FLOAT \n");

   for (size_t frame = 0; (frame < 2) && (status == AUDIOLIB_SUCCESS); frame++) {
      // exec: channel 0 delayed by 2 samples, channel 1 by 3, each times its gain ramp; the second frame keeps the
      // same gains, so it starts where the first frame's ramp ended and the gain stays constant
      status = AUDIOLIB_delayNChannelGain_exec(handle, in0[frame], gain, gainStart, delay, out, NULL);

      // print results
      for (size_t channel = 0; (channel < 2) && (status == AUDIOLIB_SUCCESS); channel++) {
         printf("\n frame %zu, channel %zu:", frame, channel);
         for (size_t sample = 0; sample < 8; sample++) {
            printf(" %6g", out[channel * 8 + sample]);
         }
         printf("   (next ramp start %g)", gainStart[channel]);
      }
      printf("\n");
   }

   printf("\n\n");
   free(handle);

   return 0;
}
