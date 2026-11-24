// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_types.h"
#include "audiolib.h"
#include <cstdio>
#include <stdint.h>

/******************************************************************************/
/*                                                                            */
/* main                                                                       */
/*                                                                            */
/******************************************************************************/

int main(void)
{

   // Setup input and output buffers for single-precision datatypes
   // 3 channels x 8 samples per channel (planar)
   float in0[] = {1.0f, -1.0f, 2.0f, -2.0f, 3.0f,  -3.0f, 4.0f,  -4.0f, 0.5f, 0.5f, 0.5f, 0.5f,
                  0.5f, 0.5f,  0.5f, 0.5f,  -2.0f, 2.0f,  -1.0f, 1.0f,  0.0f, 0.0f, 5.0f, 5.0f};

   float   out[8]   = {0.};
   int32_t index[8] = {0};

   // handles and struct for call to kernel
   AUDIOLIB_STATUS                   status;
   AUDIOLIB_frameStatistics_InitArgs kerInitArgs;
   AUDIOLIB_frameStatistics_SetArgs  kerSetArgs;

   kerInitArgs.funcStyle     = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.outputIndex   = 1;
   kerInitArgs.blockSize     = 8;
   kerSetArgs.statisticsType = AUDIOLIB_FRAMESTATISTICS_MAX;

   int32_t               handleSize = AUDIOLIB_frameStatistics_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_bufParams2D_t bufParamsIn;
   AUDIOLIB_bufParams1D_t bufParamsOut;

   // fill in input and output buffer parameters
   bufParamsIn.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn.dim_x     = 8;
   bufParamsIn.dim_y     = 3;
   bufParamsIn.stride_y  = 8 * sizeof(float);

   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = 8;

   status = AUDIOLIB_SUCCESS;

   // init checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_frameStatistics_init_checkParams(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   // init
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_frameStatistics_init(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_frameStatistics_set(handle, &kerSetArgs);

   // exec checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_frameStatistics_exec_checkParams(handle, in0, out, index);

   printf("\n FLOAT \n");

   // exec: the maximum over the 3 channels at every sample time and the channel it came from
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_frameStatistics_exec(handle, in0, out, index);

   // print results
   for (size_t sample = 0; (sample < 8) && (status == AUDIOLIB_SUCCESS); sample++) {
      printf("\n sample %zu: max = %10g, channel = %d", sample, out[sample], index[sample]);
   }

   printf("\n\n");
   free(handle);

   return 0;
}
