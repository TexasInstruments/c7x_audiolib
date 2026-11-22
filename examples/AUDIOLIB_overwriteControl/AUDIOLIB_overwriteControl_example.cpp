// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_types.h"
#include "audiolib.h"
#include <cstdio>
#include <stdint.h>
#include <stdlib.h>

#define CHANNELS (3)
#define SAMPLES (4)

/* Runs the kernel on one buffer type and prints the output, one channel per line (non-interleaved layout) */
static AUDIOLIB_STATUS runCase(const char *title, uint32_t dataType, void *pIn, void *pOut)
{
   AUDIOLIB_STATUS status;

   // channel 0 and channel 2 are overwritten, channel 1 is copied
   int32_t overwrite[CHANNELS] = {1, 0, 1};
   float   value[CHANNELS]     = {0.5f, 0.0f, -0.25f};

   AUDIOLIB_overwriteControl_InitArgs kerInitArgs;
   AUDIOLIB_overwriteControl_SetArgs  kerSetArgs;
   AUDIOLIB_bufParams2D_t              bufParamsIn, bufParamsOut;

   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.isInterleave = 0;
   kerInitArgs.numChannels  = CHANNELS;

   // one row per channel
   bufParamsIn.data_type = dataType;
   bufParamsIn.dim_x     = SAMPLES;
   bufParamsIn.dim_y     = CHANNELS;
   bufParamsIn.stride_y  = SAMPLES * AUDIOLIB_sizeof(dataType);
   bufParamsOut          = bufParamsIn;

   kerSetArgs.overwrite = overwrite;
   kerSetArgs.value     = value;

   // the handle size depends on the number of channels
   int32_t               handleSize = AUDIOLIB_overwriteControl_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   status = AUDIOLIB_SUCCESS;

   // init checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   // init
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_overwriteControl_init(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

   // set the overwrite flags and values; they can be changed again between exec calls
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);

   // exec checkparams
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_overwriteControl_exec_checkParams(handle, pIn, pOut);

   // exec
   if (status == AUDIOLIB_SUCCESS)
      status = AUDIOLIB_overwriteControl_exec(handle, pIn, pOut);

   printf("\n %s \n", title);
   for (size_t c = 0; c < CHANNELS; c++) {
      printf("\n");
      for (size_t n = 0; n < SAMPLES; n++) {
         if (dataType == AUDIOLIB_FLOAT32)
            printf("%12g, ", ((float *) pOut)[c * SAMPLES + n]);
         else
            printf("%12d, ", ((int32_t *) pOut)[c * SAMPLES + n]);
      }
   }
   printf("\n\n");

   free(handle);
   return status;
}

int main(void)
{
   // clang-format off
   float inF[CHANNELS * SAMPLES] = {0.1f, 0.2f, 0.3f, 0.4f,
                                    0.5f, 0.6f, 0.7f, 0.8f,
                                    0.9f, 1.0f, 1.1f, 1.2f};
   int32_t inI[CHANNELS * SAMPLES] = {10, 20, 30, 40,
                                      50, 60, 70, 80,
                                      90, 100, 110, 120};
   // clang-format on

   float   outF[CHANNELS * SAMPLES] = {0};
   int32_t outI[CHANNELS * SAMPLES] = {0};

   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;

   // float: the values are written as they are
   status = runCase("FLOAT", AUDIOLIB_FLOAT32, inF, outF);

   // plain integers: 0.5 rounds to 0 (half to even), -0.25 to 0
   if (status == AUDIOLIB_SUCCESS)
      status = runCase("INT32", AUDIOLIB_INT32, inI, outI);

   return (status == AUDIOLIB_SUCCESS) ? 0 : 1;
}
