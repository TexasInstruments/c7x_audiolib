// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include "AUDIOLIB_bufParams.h"
#include "AUDIOLIB_pulseGenerator.h" // Kernel header
#include "audiolib.h"
#include <cstdio>
#include <cstdlib>
#include <stdint.h>

/******************************************************************************/
/* */
/* Defines & Constants                                                        */
/* */
/******************************************************************************/
#define NUM_SAMPLES (32)
#define SAMPLING_RATE (48000)

/******************************************************************************/
/* */
/* main                                                                       */
/* */
/******************************************************************************/
int main(void)
{
   // clang-format off

   // Setup output buffers for two frames of the pulse
   float outBuf_Frame1[NUM_SAMPLES] = {0.0f};
   float outBuf_Frame2[NUM_SAMPLES] = {0.0f};

   // clang-format on

   // Handles and structs for call to kernel
   AUDIOLIB_STATUS                  status;
   AUDIOLIB_pulseGenerator_InitArgs kerInitArgs;
   AUDIOLIB_pulseGenerator_SetArgs  kerSetArgs;

   // Setup runtime-settable parameters: a 48-sample period, high for its first 12 samples
   kerSetArgs.period = 1.0f;  // 1.0 ms = 48 samples at 48 kHz
   kerSetArgs.onTime = 0.25f; // 0.25 ms = 12 samples at 48 kHz
   kerSetArgs.isOn   = 1;     // Start the pulse

   // Setup initialization parameters
   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED; // Use C7x optimized kernel
   kerInitArgs.samplingRate = SAMPLING_RATE;

   // Get handle size and allocate memory
   int32_t               handleSize = AUDIOLIB_pulseGenerator_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   if (handle == NULL) {
      printf("Failed to allocate handle memory\n");
      return -1;
   }

   AUDIOLIB_bufParams1D_t bufParamsOut;

   // Fill in output buffer parameters
   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = NUM_SAMPLES;

   status = AUDIOLIB_SUCCESS;

   // Check init parameters
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOut, &kerInitArgs);
   }

   // Initialize the kernel
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_init(handle, &bufParamsOut, &kerInitArgs);
   }

   // Set runtime parameters
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs);
   }

   // --- Execute Frame 1 ---

   // Check exec parameters for Frame 1
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_exec_checkParams(handle, outBuf_Frame1);
   }

   // Execute the kernel for Frame 1
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_exec(handle, outBuf_Frame1);
   }

   // --- Execute Frame 2 ---
   // We run exec again on a *different* buffer.
   // The kernel continues the period from its internal sample counter,
   // so Frame 2 starts at sample 32 of the 48-sample period.

   // Check exec parameters for Frame 2
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_exec_checkParams(handle, outBuf_Frame2);
   }

   // Execute the kernel for Frame 2
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_pulseGenerator_exec(handle, outBuf_Frame2);
   }

   // Print results
   printf("--- Frame 1 Output (Period: %.2f ms, On-time: %.2f ms) ---\n", kerSetArgs.period, kerSetArgs.onTime);
   printf("Status: %d\n", status);
   for (size_t s = 0; s < NUM_SAMPLES; s++) {
      // Print 16 samples per line for readability
      printf("%4.1f, ", outBuf_Frame1[s]);
      if ((s + 1) % 16 == 0) {
         printf("\n");
      }
   }

   printf("\n--- Frame 2 Output (State Continued) ---\n");
   printf("Status: %d\n", status);
   for (size_t s = 0; s < NUM_SAMPLES; s++) {
      printf("%4.1f, ", outBuf_Frame2[s]);
      if ((s + 1) % 16 == 0) {
         printf("\n");
      }
   }

   free(handle);
   return 0;
}
