// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_smoothedDelayNChannel_idat.h"
#include "AUDIOLIB_types.h"

#define AUDIOLIB_ROW_STRIDE(x, y) (((x + y) / y) * y)

#ifdef WIN32
#if defined(__C7504__) || defined(__C7524__)
int8_t ddrBuffer[2048 * 1024];
#else
__attribute__((section(".msmcData"), aligned(128))) int8_t msmcBuffer[AUDIOLIB_L3_RESULTS_BUFFER_SIZE];
__attribute__((section(".ddrData"), aligned(64))) int8_t   ddrBuffer[2048 * 1024];
#endif
#else
#if defined(__C7504__) || defined(__C7524__)
__attribute__((section(".ddrData"), aligned(64))) int8_t ddrBuffer[2048 * 1024];

#else
__attribute__((section(".msmcData"), aligned(128))) int8_t msmcBuffer[AUDIOLIB_L3_RESULTS_BUFFER_SIZE];
__attribute__((section(".ddrData"), aligned(64))) int8_t   ddrBuffer[2048 * 1024];

#endif
#endif // WIN32

/* Seed the running delays with startDelay (smoothingTime 0); the target delays (pKerSetArgs) are
   set() right after, before the first frame. */
static AUDIOLIB_STATUS AUDIOLIB_smoothedDelayNChannel_setStart(AUDIOLIB_kernelHandle                   handle,
                                                  uint32_t                               *startDelay,
                                                  AUDIOLIB_smoothedDelayNChannel_SetArgs *pKerSetArgs)
{
   AUDIOLIB_smoothedDelayNChannel_SetArgs startArgs = *pKerSetArgs;

   startArgs.delay         = startDelay;
   startArgs.smoothingTime = 0.0f;

   return AUDIOLIB_smoothedDelayNChannel_set(handle, &startArgs);
}

int AUDIOLIB_smoothedDelayNChannel_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering AUDIOLIB_smoothedDelayNChannel_d function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut, bufParamsDelay;
   uint32_t               inpSizeBytes, delaySizeBytes, outSizeBytes;
   uint32_t               scratchSizeBytes;
   uint32_t               testNum;
   uint32_t               comparisonDone = 0;
   uint32_t               numExecReps    = 0, frameCnt;
   uint64_t               estCycles      = 0;
   uint64_t               archCycles     = 0;
   int32_t                eleCount       = 0;

   AUDIOLIB_smoothedDelayNChannel_testParams_t *prm;
   AUDIOLIB_smoothedDelayNChannel_testParams_t  currPrm;
   AUDIOLIB_smoothedDelayNChannel_getTestParams(&prm, &test_cases);
   AUDIOLIB_smoothedDelayNChannel_InitArgs kerInitArgs;
   AUDIOLIB_smoothedDelayNChannel_SetArgs  kerSetArgs;

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 0\n");

   int32_t               handleSize = AUDIOLIB_smoothedDelayNChannel_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 1\n");

   TI_profile_init("AUDIOLIB_smoothedDelayNChannel");

   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_smoothedDelayNChannel.csv", "w+");
   fprintf(fpOutputCSV, "Test ID,Test type,Bit Width,maxDelay,numSamples,numChannels,Interleave,Mode,Est "
                        "cycles,EVM cycles,EVM/Est,Pass/Fail\n");

   for (tpi = 0; tpi < test_cases; tpi++) {
      numReps = prm[tpi].numReps;
      testNum = prm[tpi].testID;
      currPrm = prm[tpi];

      for (repCount = 0; repCount < numReps; repCount++) {

         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         int32_t status_ref_vs_nat_out       = TI_TEST_KERNEL_FAIL;
         int32_t status_ref_vs_nat_Delay     = TI_TEST_KERNEL_FAIL;
         int32_t status_nat_vs_opt           = TI_TEST_KERNEL_FAIL;
         int32_t status_natDelay_vs_optDelay = TI_TEST_KERNEL_FAIL;
         int32_t status_ref_vs_opt           = TI_TEST_KERNEL_FAIL;
         int32_t status_refDelay_vs_optDelay = TI_TEST_KERNEL_FAIL;

         AUDIOLIB_STATUS status_init = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt  = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat  = AUDIOLIB_SUCCESS;
         currentTestFail             = 0;
         comparisonDone              = 0;
         archCycles                  = 0;
         estCycles                   = 0;

         numExecReps           = currPrm.numExecReps;
         bufParamsIn.data_type = currPrm.dataType;
         bufParamsIn.stride_y  = currPrm.strideIn;

         bufParamsOut.data_type = currPrm.dataType;
         bufParamsOut.stride_y  = currPrm.strideOut;

         if (currPrm.interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
            bufParamsIn.dim_x = currPrm.numChannels;
            bufParamsIn.dim_y = currPrm.numSamples;

            bufParamsOut.dim_x = currPrm.numChannels;
            bufParamsOut.dim_y = currPrm.numSamples;
         }
         else {
            bufParamsIn.dim_x = currPrm.numSamples;
            bufParamsIn.dim_y = currPrm.numChannels;

            bufParamsOut.dim_x = currPrm.numSamples;
            bufParamsOut.dim_y = currPrm.numChannels;
         }

         /* maxDelay sizes the delay (history) buffer; the delays themselves are given by set() */
         uint32_t maxDelay = currPrm.maxDelay;

         uint32_t CircularBufBaseMmemSize = 512;

         if (currPrm.mode == 0) {
            bufParamsDelay.data_type = currPrm.dataType;
            bufParamsDelay.dim_x     = maxDelay;
            bufParamsDelay.dim_y     = currPrm.numChannels;
            bufParamsDelay.stride_y  = (maxDelay + currPrm.numSamples) * AUDIOLIB_sizeof(currPrm.dataType);
         }
         else {
            while (CircularBufBaseMmemSize < (maxDelay + currPrm.numSamples)) {
               CircularBufBaseMmemSize *= 2;
            }

            bufParamsDelay.data_type = currPrm.dataType;
            bufParamsDelay.dim_x     = maxDelay + currPrm.numSamples;
            bufParamsDelay.dim_y     = currPrm.numChannels;
            bufParamsDelay.stride_y  = CircularBufBaseMmemSize * AUDIOLIB_sizeof(currPrm.dataType);
         }

         kerInitArgs.mode         = currPrm.mode;
         kerInitArgs.interleave   = currPrm.interleave;
         kerInitArgs.samplingRate = currPrm.samplingRate;
         kerInitArgs.maxDelay     = maxDelay;

         kerSetArgs.delay         = (uint32_t *) currPrm.staticTargetDelayCase;
         kerSetArgs.smoothingTime = currPrm.smoothingTime;

         eleCount             = 2 * (__C7X_VEC_SIZE_BYTES__ / AUDIOLIB_sizeof(currPrm.dataType));
         int32_t dim_y_padded = AUDIOLIB_ROW_STRIDE(bufParamsIn.dim_y, eleCount);

         // Here, stride is in bytes
         inpSizeBytes   = numExecReps * dim_y_padded * bufParamsIn.stride_y;
         outSizeBytes   = numExecReps * bufParamsOut.dim_y * bufParamsOut.stride_y;
         delaySizeBytes = bufParamsDelay.dim_y * bufParamsDelay.stride_y;
         /* Weight table (numSamples rounded up to a quad of vectors) and the output staging rows.
            quadElems is a variable because AUDIOLIB_ROW_STRIDE does not parenthesise its arguments. */
         int32_t quadElems = 4 * eleCount;
         scratchSizeBytes  = (AUDIOLIB_ROW_STRIDE(currPrm.numSamples, quadElems) +
                             currPrm.numSamples * AUDIOLIB_ROW_STRIDE(currPrm.numChannels, eleCount)) *
                            AUDIOLIB_sizeof(currPrm.dataType);

         void *pIn, *pDelay, *pOut, *pOutCn, *pDelayCn, *pScratch;

         pIn = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inpSizeBytes);

         if (currPrm.mode == AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR) {
            pDelay = (void *) TI_memalign(bufParamsDelay.stride_y, delaySizeBytes);
         }
         else {
            pDelay = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, delaySizeBytes);
         }

         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            pOut     = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
            pScratch = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, scratchSizeBytes);
            pOutCn   = (void *) malloc(outSizeBytes);
            pDelayCn = (void *) malloc(delaySizeBytes);
         }
         else if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_MSMC) {
#if defined(__C7504__) || defined(__C7524__)
            pOut     = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
            pScratch = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, scratchSizeBytes);
#else
            pOut     = (void *) msmcBuffer;
            pScratch = (void *) msmcBuffer + outSizeBytes;
#endif
            pOutCn   = (void *) ddrBuffer;
            pDelayCn = (void *) (ddrBuffer + outSizeBytes);
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            pOut     = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
            pScratch = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, scratchSizeBytes);
#else
            pOut     = (void *) msmcBuffer;
            pScratch = (void *) msmcBuffer + outSizeBytes;
#endif
            pOutCn   = (void *) ddrBuffer;
            pDelayCn = (void *) (ddrBuffer + outSizeBytes);
         }

         AUDIOLIB_DEBUGPRINTFN(0, "pIn: %p pOut: %p pOutCn: %p pScratch: %p\n", pIn, pOut, pOutCn, pScratch);

         /* Only run the test if the buffer allocations fit in the heap */
         if (pIn && pDelay && pOut && pOutCn && pScratch && pDelayCn) {
            // Copy data to input buffer for all repetitions (frames)
            for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
               if (currPrm.interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED) {
                  TI_fillBuffer_float(
                      prm[tpi].testPattern, 0, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                      (uint8_t *) prm[tpi].staticRefInCase +
                          frameCnt * bufParamsIn.dim_x * bufParamsIn.dim_y * AUDIOLIB_sizeof(currPrm.dataType),
                      bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y, AUDIOLIB_sizeof(currPrm.dataType),
                      testPatternString);
               }
               else {
                  TI_fillBuffer_float(
                      prm[tpi].testPattern, 0, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                      (uint8_t *) prm[tpi].staticRefInCase +
                          frameCnt * bufParamsIn.dim_x * bufParamsIn.dim_y * AUDIOLIB_sizeof(currPrm.dataType),
                      bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y, AUDIOLIB_sizeof(currPrm.dataType),
                      testPatternString);
               }
            }

            // Delay buffer is set to zero
            memset(pDelay, 0, delaySizeBytes);
            memset(pDelayCn, 0, delaySizeBytes);

            status_init = AUDIOLIB_smoothedDelayNChannel_init_checkParams(handle, &bufParamsIn, &bufParamsDelay,
                                                                          &bufParamsOut, &kerInitArgs);
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 1 status_init %d\n",
                                  status_init);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;

               status_init = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                                 &kerInitArgs);

               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            if ((status_init == AUDIOLIB_SUCCESS) &&
                ((uint32_t) AUDIOLIB_smoothedDelayNChannel_getScratchSize(handle) > scratchSizeBytes)) {
               status_init = AUDIOLIB_ERR_BUFFER_TOO_SMALL;
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 2 status_init %d\n",
                                  status_init);

            status_opt = AUDIOLIB_smoothedDelayNChannel_exec_checkParams(handle, pIn, pDelay, pOut, pScratch);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 3 status_opt %d\n",
                                  status_opt);

            // Initial delays (smoothingTime 0), then the target delays: the smoothed delay change
            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               status_opt = AUDIOLIB_smoothedDelayNChannel_setStart(handle, (uint32_t *) currPrm.staticDelaySizeCase, &kerSetArgs);
            }
            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               status_opt = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
            }

            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               // Execute first frame for cold cycle count
               status_opt = AUDIOLIB_smoothedDelayNChannel_exec(handle, pIn, pDelay, pOut, pScratch);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();

               AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 4 status_opt %d\n",
                                     status_opt);

               /* The following for loop is to call kernel repeatedly so as to
                * train the branch predictor                                     */
               // Execute frames 1 to (numExecReps - 1) for warm instruction cache test
               for (frameCnt = 1; frameCnt < (numExecReps - 1); frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
                  TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
                  AUDIOLIB_asm(" MARK 4");
                  status_opt = AUDIOLIB_smoothedDelayNChannel_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelay,
                      (uint8_t *) pOut + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 5");
                  TI_profile_stop();
               }

               AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 5 status_opt %d\n",
                                     status_opt);

               // run warm instruction cache test
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);
               AUDIOLIB_asm(" MARK 6");
               // Execute final frame for WARMWRB instruction cache test
               status_opt = AUDIOLIB_smoothedDelayNChannel_exec(
                   handle, (uint8_t *) pIn + (numExecReps - 1) * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelay,
                   (uint8_t *) pOut + (numExecReps - 1) * bufParamsOut.dim_y * bufParamsOut.stride_y, pScratch);
               AUDIOLIB_asm(" MARK 7");
               TI_profile_stop();

               AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 6 status_opt %d\n",
                                     status_opt);
            }

            /* Performance estimate of the last frame, from the optimized handle */
            AUDIOLIB_smoothedDelayNChannel_perfEst(handle, &archCycles, &estCycles, currPrm.dataType);

            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;

            // initialize the kernel to use the natural C variant
            if (status_init == AUDIOLIB_SUCCESS) {
               status_init = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                                 &kerInitArgs);
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 7 status_init %d\n",
                                  status_init);

            // Initial delays (smoothingTime 0), then the target delays: the smoothed delay change
            if (status_init == AUDIOLIB_SUCCESS) {
               status_nat = AUDIOLIB_smoothedDelayNChannel_setStart(handle, (uint32_t *) currPrm.staticDelaySizeCase, &kerSetArgs);
            }
            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               status_nat = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
            }

            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               // Execute all frames for _cn kernel
               for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_CN);
                  TI_profile_start(TI_PROFILE_KERNEL_CN);
                  AUDIOLIB_asm(" MARK 8");
                  status_nat = AUDIOLIB_smoothedDelayNChannel_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelayCn,
                      (uint8_t *) pOutCn + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 9");
                  TI_profile_stop();
               }
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 8 status_nat %d\n",
                                  status_nat);

            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               status_nat_vs_opt = TI_compare_mem_2D_float((void *) pOut, (void *) pOutCn, 0.001, (double) powf(2, -10),
                                                           bufParamsOut.dim_x, numExecReps * bufParamsOut.dim_y,
                                                           bufParamsOut.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

               status_natDelay_vs_optDelay = TI_compare_mem_2D_float(
                   (void *) pDelay, (void *) pDelayCn, 0.001, (double) powf(2, -10), bufParamsDelay.dim_x,
                   bufParamsDelay.dim_y, bufParamsDelay.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

               if (currPrm.staticRefOutCase != NULL) {
                  status_ref_vs_opt = TI_compare_mem_2DDualStride_float(
                      (void *) pOut, (void *) currPrm.staticRefOutCase, 0.001, (double) powf(2, -10),
                      bufParamsOut.dim_x, numExecReps * bufParamsOut.dim_y, bufParamsOut.stride_y,
                      bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType), AUDIOLIB_sizeof(currPrm.dataType));

                  status_refDelay_vs_optDelay =
                      TI_compare_mem_2D_float((void *) pDelay, currPrm.staticUpdatedDelayCase, 0.001,
                                              (double) powf(2, -10), bufParamsDelay.dim_x, bufParamsDelay.dim_y,
                                              bufParamsDelay.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

                  // For internal testing only
                  status_ref_vs_nat_out = TI_compare_mem_2DDualStride_float(
                      (void *) pOutCn, currPrm.staticRefOutCase, 0.001, (double) powf(2, -10), bufParamsOut.dim_x,
                      numExecReps * bufParamsOut.dim_y, bufParamsOut.stride_y,
                      bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType), AUDIOLIB_sizeof(currPrm.dataType));

                  status_ref_vs_nat_Delay =
                      TI_compare_mem_2D_float((void *) pDelayCn, currPrm.staticUpdatedDelayCase, 0.001,
                                              (double) powf(2, -10), bufParamsDelay.dim_x, bufParamsDelay.dim_y,
                                              bufParamsDelay.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

                  AUDIOLIB_DEBUGPRINTFN(0,
                                        "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 9 status_ref_vs_nat_out: "
                                        "%d status_ref_vs_nat_Delay: %d\n",
                                        status_ref_vs_nat_out, status_ref_vs_nat_Delay);

                  comparisonDone = 1;
               }
               else {
                  /* Set to pass since it wasn't supposed to run. */
                  status_ref_vs_opt           = TI_TEST_KERNEL_PASS;
                  status_refDelay_vs_optDelay = TI_TEST_KERNEL_PASS;
                  status_ref_vs_nat_out       = TI_TEST_KERNEL_PASS;
                  status_ref_vs_nat_Delay     = TI_TEST_KERNEL_PASS;
                  comparisonDone              = 1;
               }
            }

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail =
                ((status_ref_vs_nat_out == TI_TEST_KERNEL_FAIL) || (status_ref_vs_nat_Delay == TI_TEST_KERNEL_FAIL) ||
                 (status_nat_vs_opt == TI_TEST_KERNEL_FAIL) || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_natDelay_vs_optDelay == TI_TEST_KERNEL_FAIL) ||
                 (status_refDelay_vs_optDelay == TI_TEST_KERNEL_FAIL) || (status_init != AUDIOLIB_SUCCESS) ||
                 (status_opt != AUDIOLIB_SUCCESS) || (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0) ||
                 (currentTestFail == 1))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            AUDIOLIB_DEBUGPRINTFN(0,
                                  "AUDIOLIB_DEBUGPRINT  AUDIOLIB_smoothedDelayNChannel_d CP 10 status_nat_vs_opt %d "
                                  "status_natDelay_vs_optDelay: %d; status_ref_vs_opt: %d;"
                                  " status_refDelay_vs_optDelay: %d currentTestFail: %d \n",
                                  status_nat_vs_opt, status_natDelay_vs_optDelay, status_ref_vs_opt,
                                  status_refDelay_vs_optDelay, currentTestFail);

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            sprintf(desc, "%s generated input | numSamples = %d, numChannels = %d", testPatternString,
                    currPrm.numSamples, currPrm.numChannels);

            //  write to CSV, must happen prior to write to screen because
            //  TI_profile_formula_add clears values in counters
            fprintf(fpOutputCSV, " %d, %d, %d, %d, %d, %d, %d, %d, %ld, %ld, %f, %u\n",
                    testNum, currPrm.testPattern, AUDIOLIB_sizeof(currPrm.dataType) * 8, maxDelay, currPrm.numSamples,
                    currPrm.numChannels, currPrm.interleave, currPrm.mode, estCycles,
                    cycles[TI_PROFILE_KERNEL_OPT_WARM],
                    ((AUDIOLIB_F32) cycles[TI_PROFILE_KERNEL_OPT_WARM]) / ((AUDIOLIB_F32) estCycles), !currentTestFail);

            TI_profile_add_test(testNum++, currPrm.numSamples, archCycles, estCycles, currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | numSamples = %d, numChannels = %d", testPatternString,
                    currPrm.numSamples, currPrm.numChannels);
            TI_profile_skip_test(desc);

            // clear the counters between runs; normally handled by TI_profile_smoothedDelayNChannel_test
            TI_profile_clear_run_stats();
         } // end of memory allocation successful?

         /* Free buffers for each test vector */
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            TI_align_free(pOut);
            TI_align_free(pScratch);
            free(pOutCn);
            free(pDelayCn);
         }
         else if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_MSMC) {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
            TI_align_free(pScratch);
#endif
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
            TI_align_free(pScratch);
#endif
         }

         TI_align_free(pIn);
         TI_align_free(pDelay);

      } // end repetitions
   }    // end idat test cases

   free(handle);

   /* Close results CSV */
   fclose(fpOutputCSV);

   return fail;
}

int test_main(uint32_t *pProfile)
{

#if !defined(_HOST_BUILD)

   if (TI_cache_init()) {

      TI_memError("AUDIOLIB_smoothedDelayNChannel");

      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif

   {
      return AUDIOLIB_smoothedDelayNChannel_d(&pProfile[0], 0);
   }
}

/* ------------------------------------------------------------------------------------------------
 * Coverage tests 1000-1006
 *
 * Every case runs with float and with double buffers, and each check once per function style
 * (natural C into status_nat, optimized into status_opt). The valid configuration is 16 planar
 * channels of 16 samples, circular delay rows of RING_MIN_ELEMS samples and maxDelay 16; each check
 * changes one thing at a time from it.
 * ----------------------------------------------------------------------------------------------*/

#define COVERAGE_NUM_SAMPLES (16)
#define COVERAGE_NUM_CHANNELS (16)
#define COVERAGE_MAX_DELAY (16U)
/* Double interleaved needs the most scratch: weight table plus output staging rows. */
#define COVERAGE_SCRATCH_BYTES (4096)

/* Runs init_checkParams() with the natural C style into *pStatusNat and the optimized style into
   *pStatusOpt. With pKerInitArgs NULL both calls are the same. */
static void coverageInitCheckParams(AUDIOLIB_kernelHandle                    handle,
                                    const AUDIOLIB_bufParams2D_t            *pIn,
                                    const AUDIOLIB_bufParams2D_t            *pDelay,
                                    const AUDIOLIB_bufParams2D_t            *pOut,
                                    AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs,
                                    AUDIOLIB_STATUS                         *pStatusNat,
                                    AUDIOLIB_STATUS                         *pStatusOpt)
{
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_NATC;
   }
   *pStatusNat = AUDIOLIB_smoothedDelayNChannel_init_checkParams(handle, pIn, pDelay, pOut, pKerInitArgs);
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
   }
   *pStatusOpt = AUDIOLIB_smoothedDelayNChannel_init_checkParams(handle, pIn, pDelay, pOut, pKerInitArgs);
}

/* Runs init() with the natural C style into *pStatusNat and the optimized style into *pStatusOpt.
   The handle is left initialised for the optimized style. */
static void coverageInit(AUDIOLIB_kernelHandle                    handle,
                         AUDIOLIB_bufParams2D_t                  *pIn,
                         AUDIOLIB_bufParams2D_t                  *pDelay,
                         AUDIOLIB_bufParams2D_t                  *pOut,
                         AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs,
                         AUDIOLIB_STATUS                         *pStatusNat,
                         AUDIOLIB_STATUS                         *pStatusOpt)
{
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_NATC;
   }
   *pStatusNat = AUDIOLIB_smoothedDelayNChannel_init(handle, pIn, pDelay, pOut, pKerInitArgs);
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
   }
   *pStatusOpt = AUDIOLIB_smoothedDelayNChannel_init(handle, pIn, pDelay, pOut, pKerInitArgs);
}

/* Interleaved buffer parameters of the coverage configuration: one row per sample. */
static void coverageInterleaved(AUDIOLIB_bufParams2D_t *pBufParams)
{
   pBufParams->dim_x    = COVERAGE_NUM_CHANNELS;
   pBufParams->dim_y    = COVERAGE_NUM_SAMPLES;
   pBufParams->stride_y = COVERAGE_NUM_CHANNELS * AUDIOLIB_sizeof(pBufParams->data_type);
}

/* Back to the valid configuration, so the checks merged into one case stay independent. */
static void coverageReset(const AUDIOLIB_bufParams2D_t           *pIn,
                          const AUDIOLIB_bufParams2D_t           *pDelay,
                          const AUDIOLIB_bufParams2D_t           *pOut,
                          AUDIOLIB_bufParams2D_t                 *pInTemp,
                          AUDIOLIB_bufParams2D_t                 *pDelayTemp,
                          AUDIOLIB_bufParams2D_t                 *pOutTemp,
                          AUDIOLIB_smoothedDelayNChannel_InitArgs *pKerInitArgs,
                          AUDIOLIB_smoothedDelayNChannel_SetArgs  *pKerSetArgs,
                          uint32_t                               *pDelays)
{
   int32_t ch;

   *pInTemp                   = *pIn;
   *pDelayTemp                = *pDelay;
   *pOutTemp                  = *pOut;
   pKerInitArgs->funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
   pKerInitArgs->mode         = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR;
   pKerInitArgs->interleave   = AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
   pKerInitArgs->samplingRate = 48000;
   pKerInitArgs->maxDelay     = COVERAGE_MAX_DELAY;
   for (ch = 0; ch < AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS; ch++) {
      pDelays[ch] = 0U;
   }
   pKerSetArgs->delay         = pDelays;
   pKerSetArgs->smoothingTime = 1.0f;
}

int coverage_test_main()
{
   int32_t                                 testNum         = 1000;
   int32_t                                 currentTestFail = 0;
   AUDIOLIB_smoothedDelayNChannel_InitArgs kerInitArgs;
   AUDIOLIB_smoothedDelayNChannel_SetArgs  kerSetArgs;

   int32_t               handleSize = AUDIOLIB_smoothedDelayNChannel_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS expectedStatus;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut, bufParamsDelay;
   AUDIOLIB_bufParams2D_t bufParamsInTemp, bufParamsOutTemp, bufParamsDelayTemp;

   int   fail = 0;
   void *pIn, *pDelay, *pOut, *pScratch;

   uint32_t delays[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS];
   int32_t  ch, k, style, dt, caseId;

   /* Sized for double; a circular row must be aligned to its ring (exec_checkParams checks it), and
      the double ring's alignment covers the float ring too. */
   const uint32_t ringBytes = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_RING_MIN_ELEMS * sizeof(double);
   pIn      = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_NUM_CHANNELS * sizeof(double));
   pDelay   = TI_memalign(ringBytes, ringBytes * COVERAGE_NUM_CHANNELS);
   pOut     = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_NUM_CHANNELS * sizeof(double));
   pScratch = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_SCRATCH_BYTES);

#define COVERAGE_RESET()                                                                                               \
   coverageReset(&bufParamsIn, &bufParamsDelay, &bufParamsOut, &bufParamsInTemp, &bufParamsDelayTemp,                \
                 &bufParamsOutTemp, &kerInitArgs, &kerSetArgs, delays)

   for (caseId = 1000; caseId <= 1006; caseId++) {
      currentTestFail = 0;

      for (dt = 0; dt < 2; dt++) {
         /* The data type under test, and the other supported type for the type-mismatch check */
         const uint32_t dataType  = (dt == 0) ? AUDIOLIB_FLOAT32 : AUDIOLIB_FLOAT64;
         const uint32_t otherType = (dt == 0) ? AUDIOLIB_FLOAT64 : AUDIOLIB_FLOAT32;
         const uint32_t elemSize  = AUDIOLIB_sizeof(dataType);

         bufParamsIn.data_type = dataType;
         bufParamsIn.dim_x     = COVERAGE_NUM_SAMPLES;
         bufParamsIn.dim_y     = COVERAGE_NUM_CHANNELS;
         bufParamsIn.stride_y  = bufParamsIn.dim_x * elemSize;

         bufParamsDelay.data_type = dataType;
         bufParamsDelay.dim_x     = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_RING_MIN_ELEMS;
         bufParamsDelay.dim_y     = COVERAGE_NUM_CHANNELS;
         bufParamsDelay.stride_y  = bufParamsDelay.dim_x * elemSize;

         bufParamsOut = bufParamsIn;

         COVERAGE_RESET();

         switch (caseId) {
         case 1000:
            /* init_checkParams(): each NULL argument -> NULL_POINTER */
            for (k = 0; k < 5; k++) {
               coverageInitCheckParams((k == 0) ? NULL : handle, (k == 1) ? NULL : &bufParamsInTemp,
                                       (k == 2) ? NULL : &bufParamsDelayTemp, (k == 3) ? NULL : &bufParamsOutTemp,
                                       (k == 4) ? NULL : &kerInitArgs, &status_nat, &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_NULL_POINTER) ||
                                 (status_opt != AUDIOLIB_ERR_NULL_POINTER);
            }
            /* init_checkParams(): input neither FLOAT32 nor FLOAT64, output type != input type, delay type
               != output type -> INVALID_TYPE */
            for (k = 0; k < 3; k++) {
               bufParamsInTemp    = bufParamsIn;
               bufParamsOutTemp   = bufParamsOut;
               bufParamsDelayTemp = bufParamsDelay;
               if (k == 0) {
                  bufParamsInTemp.data_type    = AUDIOLIB_INT32;
                  bufParamsOutTemp.data_type   = AUDIOLIB_INT32;
                  bufParamsDelayTemp.data_type = AUDIOLIB_INT32;
               }
               else if (k == 1) {
                  bufParamsOutTemp.data_type = otherType;
               }
               else {
                  bufParamsDelayTemp.data_type = AUDIOLIB_UINT32;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_TYPE) ||
                                 (status_opt != AUDIOLIB_ERR_INVALID_TYPE);
            }
            break;

         case 1001:
            /* init_checkParams(): mode other than linear / circular -> NOT_IMPLEMENTED */
            kerInitArgs.mode = 5U;
            coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                    &status_nat, &status_opt);
            currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_NOT_IMPLEMENTED) ||
                              (status_opt != AUDIOLIB_ERR_NOT_IMPLEMENTED);
            COVERAGE_RESET();
            /* init_checkParams(): interleave above 1, sampling rate 0 / negative / INT32_MIN, maxDelay above
               MAX_DELAY -> INVALID_VALUE; sampling rate 1 (smallest valid) -> SUCCESS */
            for (k = 0; k < 6; k++) {
               kerInitArgs.interleave   = (k == 0) ? 2U : AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
               kerInitArgs.samplingRate = (k == 1)   ? 0
                                          : (k == 3) ? -48000
                                          : (k == 4) ? INT32_MIN
                                          : (k == 5) ? 1
                                                     : 48000;
               kerInitArgs.maxDelay     = (k == 2) ? (AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_DELAY + 1U) : COVERAGE_MAX_DELAY;
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               expectedStatus  = (k == 5) ? AUDIOLIB_SUCCESS : AUDIOLIB_ERR_INVALID_VALUE;
               currentTestFail = currentTestFail || (status_nat != expectedStatus) || (status_opt != expectedStatus);
            }
            break;

         case 1002:
            /* init_checkParams(), input/output grid: no channels, too many channels, no samples, output
               columns or rows different from the input -> INVALID_DIMENSION */
            for (k = 0; k < 5; k++) {
               bufParamsInTemp  = bufParamsIn;
               bufParamsOutTemp = bufParamsOut;
               if (k == 0) {
                  bufParamsInTemp.dim_y = 0;
               }
               else if (k == 1) {
                  bufParamsInTemp.dim_y = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS + 1;
               }
               else if (k == 2) {
                  bufParamsInTemp.dim_x = 0;
               }
               else if (k == 3) {
                  bufParamsOutTemp.dim_x = bufParamsOut.dim_x / 2;
               }
               else {
                  bufParamsOutTemp.dim_y = bufParamsOut.dim_y - 1;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                                 (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);
            }
            COVERAGE_RESET();
            /* init_checkParams(), delay buffer: fewer rows than channels, stride not a whole number of
               elements, circular ring not a power of two, below RING_MIN_ELEMS, or shorter than
               maxDelay + numSamples, linear row shorter than maxDelay + numSamples -> INVALID_DIMENSION */
            for (k = 0; k < 6; k++) {
               bufParamsDelayTemp   = bufParamsDelay;
               kerInitArgs.mode     = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR;
               kerInitArgs.maxDelay = COVERAGE_MAX_DELAY;
               if (k == 0) {
                  bufParamsDelayTemp.dim_y = 1;
               }
               else if (k == 1) {
                  bufParamsDelayTemp.stride_y = bufParamsDelay.stride_y + 2;
               }
               else if (k == 2) {
                  bufParamsDelayTemp.stride_y = 192 * elemSize;
               }
               else if (k == 3) {
                  bufParamsDelayTemp.stride_y = 64 * elemSize;
               }
               else if (k == 4) {
                  kerInitArgs.maxDelay = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_RING_MIN_ELEMS - COVERAGE_NUM_SAMPLES + 1;
               }
               else {
                  kerInitArgs.mode            = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_LINEAR;
                  bufParamsDelayTemp.stride_y = (COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES - 1) * elemSize;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                                 (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);
            }
            COVERAGE_RESET();
            /* init_checkParams(): scratch above INT32_MAX bytes, 64 channels of 2^24 samples (parameters
               only, no buffer) -> INVALID_DIMENSION */
            bufParamsInTemp.dim_x       = 1U << 24;
            bufParamsInTemp.dim_y       = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS;
            bufParamsInTemp.stride_y    = bufParamsInTemp.dim_x * elemSize;
            bufParamsOutTemp            = bufParamsInTemp;
            bufParamsDelayTemp.dim_y    = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS;
            bufParamsDelayTemp.stride_y = (1U << 25) * elemSize;
            coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                    &status_nat, &status_opt);
            currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                              (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);
            break;

         case 1003:
            /* init(): each NULL argument -> NULL_POINTER; too many channels (init() guards its
               per-channel arrays without init_checkParams()) or a scratch above INT32_MAX bytes -> INVALID_DIMENSION */
            for (k = 0; k < 5; k++) {
               coverageInit((k == 0) ? NULL : handle, (k == 1) ? NULL : &bufParamsInTemp,
                            (k == 2) ? NULL : &bufParamsDelayTemp, (k == 3) ? NULL : &bufParamsOutTemp,
                            (k == 4) ? NULL : &kerInitArgs, &status_nat, &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_NULL_POINTER) ||
                                 (status_opt != AUDIOLIB_ERR_NULL_POINTER);
            }
            bufParamsInTemp.dim_y = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS + 1;
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                              (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);
            /* 2^30 samples per frame: parameters only, no buffer */
            bufParamsInTemp.dim_y = COVERAGE_NUM_CHANNELS;
            bufParamsInTemp.dim_x = 1U << 30;
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                              (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);
            COVERAGE_RESET();
            /* init(): unsupported data type, planar and interleaved -> INVALID_TYPE */
            for (k = 0; k < 2; k++) {
               kerInitArgs.interleave = (uint32_t) k;
               bufParamsInTemp        = bufParamsIn;
               if (k == 1) {
                  coverageInterleaved(&bufParamsInTemp);
               }
               bufParamsInTemp.data_type = AUDIOLIB_UINT16;
               bufParamsOutTemp          = bufParamsInTemp;
               coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                            &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_ERR_INVALID_TYPE) ||
                                 (status_opt != AUDIOLIB_ERR_INVALID_TYPE);
            }
            COVERAGE_RESET();
            /* init() without init_checkParams(), planar and interleaved: an invalid mode fails only the
               optimized init (natural C builds no SE template); a 2^23-element (32 MB) ring is accepted by
               both (optimized: SE CBK1 block-size encoding). */
            for (k = 0; k < 2; k++) {
               kerInitArgs.interleave = (uint32_t) k;
               bufParamsInTemp        = bufParamsIn;
               if (k == 1) {
                  coverageInterleaved(&bufParamsInTemp);
               }
               bufParamsOutTemp = bufParamsInTemp;

               kerInitArgs.mode = 2U;
               coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                            &status_opt);
               currentTestFail = currentTestFail || (status_nat != AUDIOLIB_SUCCESS) ||
                                 (status_opt != AUDIOLIB_ERR_NOT_IMPLEMENTED);

               kerInitArgs.mode            = AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MODE_CIRCULAR;
               bufParamsDelayTemp.stride_y = (1U << 23) * elemSize;
               coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                            &status_opt);
               currentTestFail    = currentTestFail || (status_nat != AUDIOLIB_SUCCESS) || (status_opt != AUDIOLIB_SUCCESS);
               bufParamsDelayTemp = bufParamsDelay;
            }
            break;

         case 1004:
            /* exec_checkParams() on a handle of each style: each NULL buffer -> NULL_POINTER, a circular
               pDelay not aligned to its ring -> NOT_ALIGNED_PTRS_STRIDES, all valid -> SUCCESS */
            for (style = 0; style < 2; style++) {
               AUDIOLIB_STATUS *pStatus = (style == 0) ? &status_nat : &status_opt;
               AUDIOLIB_STATUS  statusInit;

               kerInitArgs.funcStyle = (style == 0) ? AUDIOLIB_FUNCTION_NATC : AUDIOLIB_FUNCTION_OPTIMIZED;
               statusInit = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsInTemp, &bufParamsDelayTemp,
                                                                &bufParamsOutTemp, &kerInitArgs);
               currentTestFail = currentTestFail || (statusInit != AUDIOLIB_SUCCESS);
               for (k = 0; k < 5; k++) {
                  *pStatus = AUDIOLIB_smoothedDelayNChannel_exec_checkParams(
                      (k == 0) ? NULL : handle, (k == 1) ? NULL : pIn, (k == 2) ? NULL : pDelay, (k == 3) ? NULL : pOut,
                      (k == 4) ? NULL : pScratch);
                  currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               }
               *pStatus = AUDIOLIB_smoothedDelayNChannel_exec_checkParams(handle, pIn, (uint8_t *) pDelay + 64, pOut,
                                                                          pScratch);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES);
               *pStatus        = AUDIOLIB_smoothedDelayNChannel_exec_checkParams(handle, pIn, pDelay, pOut, pScratch);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
            }
            break;

         case 1005:
            /* set() on a handle of each style: NULL handle, arguments or delay array -> NULL_POINTER;
               negative or infinite smoothing time, or a delay above maxDelay -> INVALID_VALUE; smoothing
               time 0 with a delay of exactly maxDelay -> SUCCESS. Then get() returns the last set()
               arguments, NULL handle or arguments -> NULL_POINTER; getScratchSize(NULL) -> -1, planar
               scratch = the weight table, numSamples rounded up to a quad of vectors. */
            for (style = 0; style < 2; style++) {
               AUDIOLIB_STATUS                       *pStatus = (style == 0) ? &status_nat : &status_opt;
               AUDIOLIB_STATUS                        statusInit;
               AUDIOLIB_smoothedDelayNChannel_SetArgs kerGetArgs;
               const int32_t quadElems = 4 * (__C7X_VEC_SIZE_BYTES__ / (int32_t) elemSize);

               kerInitArgs.funcStyle = (style == 0) ? AUDIOLIB_FUNCTION_NATC : AUDIOLIB_FUNCTION_OPTIMIZED;
               statusInit = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsInTemp, &bufParamsDelayTemp,
                                                                &bufParamsOutTemp, &kerInitArgs);
               currentTestFail = currentTestFail || (statusInit != AUDIOLIB_SUCCESS);

               *pStatus        = AUDIOLIB_smoothedDelayNChannel_set(NULL, &kerSetArgs);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               *pStatus        = AUDIOLIB_smoothedDelayNChannel_set(handle, NULL);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               kerSetArgs.delay = NULL;
               *pStatus         = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail  = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               kerSetArgs.delay = delays;

               kerSetArgs.smoothingTime = -1.0f;
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_ERR_INVALID_VALUE);
               kerSetArgs.smoothingTime = INFINITY;
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_ERR_INVALID_VALUE);
               kerSetArgs.smoothingTime = 0.0f;
               delays[0]                = COVERAGE_MAX_DELAY + 1U;
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_ERR_INVALID_VALUE);
               delays[0]                = COVERAGE_MAX_DELAY;
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
               delays[0]                = 0U;

               kerSetArgs.smoothingTime = 2.5f;
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
               *pStatus                 = AUDIOLIB_smoothedDelayNChannel_get(handle, &kerGetArgs);
               currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS) ||
                                 (kerGetArgs.delay != kerSetArgs.delay) || (kerGetArgs.smoothingTime != 2.5f);
               *pStatus        = AUDIOLIB_smoothedDelayNChannel_get(handle, NULL);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               *pStatus        = AUDIOLIB_smoothedDelayNChannel_get(NULL, &kerGetArgs);
               currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_ERR_NULL_POINTER);
               kerSetArgs.smoothingTime = 1.0f;

               currentTestFail = currentTestFail || (AUDIOLIB_smoothedDelayNChannel_getScratchSize(NULL) != -1) ||
                                 (AUDIOLIB_smoothedDelayNChannel_getScratchSize(handle) !=
                                  (int32_t) (AUDIOLIB_ceilingDiv(COVERAGE_NUM_SAMPLES, quadElems) * quadElems *
                                             (int32_t) elemSize));
            }
            break;

         case 1006:
            /* set() while a fade runs, on a handle of each style, planar and interleaved: set(A, 0)
               applies A at once, set(B, 0.01) starts A -> B, set(B, 0.01) again leaves nothing pending,
               set(C, 0.01) leaves C pending. One exec frame ends A -> B and starts the pending B -> C. */
            {
               uint32_t delaysB[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS];
               uint32_t delaysC[AUDIOLIB_SMOOTHEDDELAYNCHANNEL_MAX_NUM_CHANNELS];

               for (ch = 0; ch < COVERAGE_NUM_CHANNELS; ch++) {
                  delays[ch]  = (uint32_t) ch;
                  delaysB[ch] = COVERAGE_MAX_DELAY - (uint32_t) ch;
                  delaysC[ch] = (uint32_t) ((ch * 5) % 17);
               }
               memset(pIn, 0, bufParamsIn.stride_y * bufParamsIn.dim_y);
               memset(pDelay, 0, bufParamsDelay.stride_y * bufParamsDelay.dim_y);
               for (style = 0; style < 4; style++) {
                  AUDIOLIB_STATUS *pStatus = ((style & 1) == 0) ? &status_nat : &status_opt;

                  kerInitArgs.funcStyle  = ((style & 1) == 0) ? AUDIOLIB_FUNCTION_NATC : AUDIOLIB_FUNCTION_OPTIMIZED;
                  kerInitArgs.interleave = (uint32_t) (style >> 1);
                  bufParamsInTemp        = bufParamsIn;
                  if (style >= 2) {
                     coverageInterleaved(&bufParamsInTemp);
                  }
                  bufParamsOutTemp = bufParamsInTemp;
                  *pStatus = AUDIOLIB_smoothedDelayNChannel_init(handle, &bufParamsInTemp, &bufParamsDelayTemp,
                                                                 &bufParamsOutTemp, &kerInitArgs);
                  currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
                  for (k = 0; k < 4; k++) {
                     kerSetArgs.delay         = (k == 0) ? delays : ((k == 3) ? delaysC : delaysB);
                     kerSetArgs.smoothingTime = (k == 0) ? 0.0f : 0.01f;
                     *pStatus                 = AUDIOLIB_smoothedDelayNChannel_set(handle, &kerSetArgs);
                     currentTestFail          = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
                  }
                  *pStatus        = AUDIOLIB_smoothedDelayNChannel_exec(handle, pIn, pDelay, pOut, pScratch);
                  currentTestFail = currentTestFail || (*pStatus != AUDIOLIB_SUCCESS);
               }
            }
            break;

         default:
            break;
         }
      }

      fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

      sprintf(desc, "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }
#undef COVERAGE_RESET

   TI_align_free(pIn);
   TI_align_free(pDelay);
   TI_align_free(pOut);
   TI_align_free(pScratch);
   free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_smoothedDelayNChannel_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_smoothedDelayNChannel_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_smoothedDelayNChannel_getHandleSize(&kerInitArgs);
   printf("!!! Pushing final execution history. handleSize_LDRA: %d\n", handleSize_LDRA);
#endif

   return fail;
}

/* Main call for individual test projects */
#if !defined(__ONESHOTTEST)
int main()
{
   int test_fail = 1, cov_fail = 1;

   uint32_t profile[1024 * 3];

   AUDIOLIB_TEST_init();

   test_fail = test_main(&profile[0]);
   cov_fail  = coverage_test_main();
#if !defined(NO_PRINTF)
   if ((test_fail == 0) && (cov_fail == 0))
      printf("All Test Pass!\n");
   else
      printf("Test Fail!\n");

   int i;
   for (i = 0; i < test_cases; i++) {
      printf("Test %4d: Cold Cycles = %8d, Warm Cycles = %8d, Warm Cycles WRB = %8d\n", i, profile[3 * i],
             profile[3 * i + 1], profile[3 * i + 2]);
   }
#endif

   return test_fail || cov_fail;
}
#endif
