// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>
#include <stddef.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_subBlockStatistics_idat.h"
#include "AUDIOLIB_types.h"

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

int16_t volatile volatileSum = 0; // use volatile to keep compiler from removing this operation

#define AUDIOLIB_SUBBLOCKSTATISTICS_TEST_SENTINEL (0xA5) // byte pattern of the output padding

int AUDIOLIB_subBlockStatistics_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   uint64_t               estCycles;
   uint64_t               archCycles;
   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut;

   uint32_t testNum;
   uint32_t comparisonDone = 0;

   AUDIOLIB_subBlockStatistics_testParams_t *prm;
   AUDIOLIB_subBlockStatistics_testParams_t  currPrm;
   AUDIOLIB_subBlockStatistics_getTestParams(&prm, &test_cases);

   AUDIOLIB_subBlockStatistics_InitArgs kerInitArgs;
   AUDIOLIB_subBlockStatistics_SetArgs  kerSetArgs;

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 0\n");

   // one handle for every case: the stream-mode size is the largest
   kerInitArgs.streamMode           = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
   int32_t               handleSize = AUDIOLIB_subBlockStatistics_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 1\n");

   TI_profile_init("AUDIOLIB_subBlockStatistics");
   // #if (!defined(EVM_TEST))
   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_subBlockStatistics.csv", "w+");
   fprintf(fpOutputCSV,
           "Test ID, Bit Width, inSamples, subBlockSize, inChannels, flagPerChanStats, statisticsType, streamMode, "
           "Arch cycles, EVM cycles, EVM/Arch, Pass/Fail\n");
   // #endif //  #if !defined(EVM_TEST)

   for (tpi = 0; tpi < test_cases; tpi++) {
      numReps = prm[tpi].numReps;
      testNum = prm[tpi].testID;
      currPrm = prm[tpi];

      kerSetArgs.flagPerChanStats = currPrm.flagPerChanStats;
      kerSetArgs.statisticsType   = currPrm.statisticsType;

      kerInitArgs.subBlockSize = currPrm.subBlockSize;
      kerInitArgs.streamMode   = currPrm.streamMode;

      for (repCount = 0; repCount < numReps; repCount++) {
         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         int32_t         status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
         int32_t         status_ref_vs_opt = TI_TEST_KERNEL_FAIL;
         AUDIOLIB_STATUS status_init       = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt        = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat        = AUDIOLIB_SUCCESS;

         estCycles       = 0;
         archCycles      = 0;
         currentTestFail = 0;

         bufParamsIn.data_type = currPrm.dataType;
         bufParamsIn.dim_x     = currPrm.inputBlockSize;
         bufParamsIn.dim_y     = currPrm.numChannels;
         bufParamsIn.stride_y  = currPrm.strideIn;

         bufParamsOut.data_type = currPrm.dataType;
         bufParamsOut.dim_x     = currPrm.inputBlockSize / currPrm.subBlockSize;
         if (currPrm.flagPerChanStats == 0) {
            bufParamsOut.dim_y = 1;
         }
         else {
            bufParamsOut.dim_y = currPrm.numChannels;
         }
         bufParamsOut.stride_y = currPrm.strideOut;

         // Here, stride is in bytes
         uint32_t inpSizeBytes = bufParamsIn.dim_y * bufParamsIn.stride_y;
         uint32_t outSizeBytes = bufParamsOut.dim_y * bufParamsOut.stride_y;

         void *pIn = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inpSizeBytes);

         void *pOut, *pOutCn;
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            pOut   = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
            pOutCn = (void *) malloc(outSizeBytes);
         }
         else if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_MSMC) {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn = (void *) ddrBuffer;
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn = (void *) ddrBuffer;
         }

         AUDIOLIB_DEBUGPRINTFN(0, "pIn: %p pOut: %p pOutCn: %p\n", pIn, pOut, pOutCn);

         /* Only run the test if the buffer allocations fit in the heap */
         if (pIn && pOut && pOutCn) {
            // stream mode: staticIn holds numFrames frames back to back, one per exec call
            uint32_t frameBytes = bufParamsIn.dim_x * bufParamsIn.dim_y * AUDIOLIB_sizeof(currPrm.dataType);
            uint32_t frame;
            uint32_t outRowBytes = bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType);
            uint32_t row, byte;
            /* the default check passes a value within 0.23 % (log10 0.001) or 2^-10 of the reference; a case with
               relTolerance > 0 (the square-root precision cases) needs that relative error and no absolute slack */
            double log10Tolerance = (currPrm.relTolerance > 0) ? log10(1.0 + currPrm.relTolerance) : 0.001;
            double absTolerance   = (currPrm.relTolerance > 0) ? 0.0 : (double) powf(2, -10);

            if (currPrm.dataType == AUDIOLIB_FLOAT32 || currPrm.dataType == AUDIOLIB_FLOAT64) {
               TI_fillBuffer_float(prm[tpi].testPattern, 0, pIn, prm[tpi].staticIn, bufParamsIn.dim_x,
                                   bufParamsIn.dim_y, bufParamsIn.stride_y, AUDIOLIB_sizeof(currPrm.dataType),
                                   testPatternString);
            }
            else {
               // TBD for other precisions
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 0\n");

            status_init =
                AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 1 status_init %d\n",
                                  status_init);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
               kerSetArgs.funcStyle  = AUDIOLIB_FUNCTION_OPTIMIZED;
               status_init = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);
               AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 2 status_init %d\n",
                                  status_init);
            // the row padding past the output width must stay untouched (catches writes past the output)
            memset(pOut, AUDIOLIB_SUBBLOCKSTATISTICS_TEST_SENTINEL, outSizeBytes);

            status_opt = AUDIOLIB_subBlockStatistics_exec_checkParams(handle, pIn, pOut);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 3 status_opt %d\n",
                                  status_opt);

            if (status_opt == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               status_opt = AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();
            }

#if !defined(__C7X_HOSTEM__)
            /* The following for loop is to call kernel repeatedly so as to
             * train the branch predictor                                   */
            uint32_t k;
            for (k = 0; k < 4; k++) {
               // run warm instruction cache test
               TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
               AUDIOLIB_asm(" MARK 4");
               status_opt = AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
               ;
               AUDIOLIB_asm(" MARK 5");
               TI_profile_stop();
            }

            // get output to L1D
            int16_t outSum   = 0;
            int8_t *pOutTemp = (int8_t *) pOut; // treat output as bytes to be data type agnostic
            for (k = 0; k < bufParamsOut.dim_x; k++) {
               outSum += *pOutTemp;
               pOutTemp++;
            }

            // dummy store of outSum to insure that the compiler does not remove it.
            volatileSum = outSum;

            // run warm instruction cache test
            TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);

            AUDIOLIB_asm(" MARK 6");
            status_opt = AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
            AUDIOLIB_asm(" MARK 7");
            TI_profile_stop();

#endif // #if !defined(__C7X_HOSTEM__)
            if (currPrm.streamMode == AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON) {
               // the timing calls above merged extra frames: set() resets the running state, then every frame
               // is merged once, in order
               AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
               for (frame = 0; frame < currPrm.numFrames; frame++) {
                  TI_fillBuffer_float(prm[tpi].testPattern, 0, pIn, (int8_t *) prm[tpi].staticIn + frame * frameBytes,
                                      bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y,
                                      AUDIOLIB_sizeof(currPrm.dataType), testPatternString);
                  status_opt = AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
               }
            }

            for (row = 0; row < bufParamsOut.dim_y; row++) {
               for (byte = outRowBytes; byte < (uint32_t) bufParamsOut.stride_y; byte++) {
                  if (((uint8_t *) pOut)[row * bufParamsOut.stride_y + byte] !=
                      AUDIOLIB_SUBBLOCKSTATISTICS_TEST_SENTINEL) {
                     currentTestFail = 1;
                  }
               }
            }

            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
            kerSetArgs.funcStyle  = AUDIOLIB_FUNCTION_NATC;
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 4 status_opt %d\n",
                                  status_opt);

            // initialize the kernel to use the natural C variant
            AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn, &bufParamsOut, &kerInitArgs);
            AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 5\n");
#endif
            for (frame = 0; frame < currPrm.numFrames; frame++) {
               TI_fillBuffer_float(prm[tpi].testPattern, 0, pIn, (int8_t *) prm[tpi].staticIn + frame * frameBytes,
                                   bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y,
                                   AUDIOLIB_sizeof(currPrm.dataType), testPatternString);
               TI_profile_start(TI_PROFILE_KERNEL_CN);
               AUDIOLIB_asm(" MARK 8");
               status_nat = AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOutCn);
               AUDIOLIB_asm(" MARK 9");
               TI_profile_stop();
            }

#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 6 status_nat %d\n", status_nat);
#endif
            if (currPrm.dataType == AUDIOLIB_FLOAT32 || currPrm.dataType == AUDIOLIB_FLOAT64) {
               status_nat_vs_opt = TI_compare_mem_2D_float((void *) pOut, (void *) pOutCn, log10Tolerance, absTolerance,
                                                           bufParamsOut.dim_x, bufParamsOut.dim_y,
                                                           bufParamsOut.stride_y, AUDIOLIB_sizeof(currPrm.dataType));
            }
            else {
               // TBD
            }
            comparisonDone = 1;

            AUDIOLIB_DEBUGPRINTFN(
                0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 7 comparisonDone %d status_nat_vs_opt %d\n",
                comparisonDone, status_nat_vs_opt);

            if (currPrm.staticOut != NULL) {
               AUDIOLIB_bufParams2D_t bufParamsOutTemp = bufParamsOut;
               bufParamsOutTemp.stride_y = bufParamsOutTemp.dim_x * AUDIOLIB_sizeof(bufParamsOutTemp.data_type);

               if (currPrm.dataType == AUDIOLIB_FLOAT32 || currPrm.dataType == AUDIOLIB_FLOAT64) {
                  status_ref_vs_opt = TI_compare_mem_2DDualStride_float(
                      (void *) pOut, (void *) currPrm.staticOut, log10Tolerance, absTolerance, bufParamsOut.dim_x,
                      bufParamsOut.dim_y, bufParamsOut.stride_y, bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType),
                      AUDIOLIB_sizeof(currPrm.dataType));
               }
               else {
               }

               comparisonDone = 1;
            }
            else {
               /* Set to pass since it wasn't supposed to run. */
               status_ref_vs_opt = TI_TEST_KERNEL_PASS;
            }

            AUDIOLIB_DEBUGPRINTFN(0,
                                  "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 8 status_nat_vs_opt %d "
                                  "status_ref_vs_opt %d currentTestFail "
                                  "%d\n",
                                  status_nat_vs_opt, status_ref_vs_opt, currentTestFail);

            AUDIOLIB_DEBUGPRINTFN(
                0,
                "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 8 status_init %d status_opt %d status_nat %d\n",
                status_init, status_opt, status_nat);

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail =
                ((status_nat_vs_opt == TI_TEST_KERNEL_FAIL) || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_init != AUDIOLIB_SUCCESS) || (status_opt != AUDIOLIB_SUCCESS) ||
                 (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0) || (currentTestFail == 1))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_subBlockStatistics_d CP 8 fail %d\n", fail);

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            AUDIOLIB_subBlockStatistics_perfEst(handle, &archCycles, &estCycles);
            AUDIOLIB_subBlockStatistics_get(handle, &kerSetArgs);
            sprintf(
                desc,
                "%s generated input | inSamples = %d, inChannels = %d, flagPerChanStats = %d, statistics Type = %d ",
                testPatternString, currPrm.inputBlockSize, currPrm.numChannels, kerSetArgs.flagPerChanStats,
                kerSetArgs.statisticsType);
            // #if (!defined(EVM_TEST))
            // write to CSV, must happen prior to write to screen because
            // TI_profile_formula_add clears values in counters
            fprintf(fpOutputCSV, "%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %f, %d\n", currPrm.testID,
                    AUDIOLIB_sizeof(currPrm.dataType) * 8, currPrm.inputBlockSize, currPrm.subBlockSize,
                    currPrm.numChannels, currPrm.flagPerChanStats, currPrm.statisticsType, currPrm.streamMode,
                    (int32_t) estCycles, pProfile[3 * tpi + 1],
                    ((AUDIOLIB_F32) cycles[TI_PROFILE_KERNEL_OPT_WARM]) / ((AUDIOLIB_F32) estCycles), !currentTestFail);
            // #endif // #if (!defined(EVM_TEST))

            TI_profile_add_test(testNum++, (currPrm.inputBlockSize * currPrm.numChannels), archCycles, estCycles,
                                currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | inSamples = %d, inChannels = %d", testPatternString,
                    currPrm.inputBlockSize, currPrm.numChannels);
            TI_profile_skip_test(desc);

            // clear the counters between runs; normally handled by TI_profile_subBlockStatistics_test
            TI_profile_clear_run_stats();

         } // end of memory allocation successful?

         /* Free buffers for each test vector */
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            free(pOutCn);
            TI_align_free(pOut);
         }
         else if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_MSMC) {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
#endif
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
#endif
         }
         TI_align_free(pIn);
      } // end repetitions
   }    // end idat test cases

   free(handle);
   // #if !defined(EVM_TEST)
   /* Close results CSV */
   fclose(fpOutputCSV);
   // #endif // #if !defined(EVM_TEST)

   return fail;
}

int test_main(uint32_t *pProfile)
{
#if !defined(_HOST_BUILD)
   if (TI_cache_init()) {
      TI_memError("AUDIOLIB_subBlockStatistics");
      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif
   {
      return AUDIOLIB_subBlockStatistics_d(&pProfile[0], 0);
   }
}

int coverage_test_main()
{
   int32_t                              testNum         = 1000;
   int32_t                              currentTestFail = 0;
   AUDIOLIB_subBlockStatistics_InitArgs kerInitArgs;

   kerInitArgs.streamMode           = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
   kerInitArgs.subBlockSize         = 16;
   int32_t               handleSize = AUDIOLIB_subBlockStatistics_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);
   kerInitArgs.streamMode           = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams2D_t bufParamsIn0, bufParamsOut;
   AUDIOLIB_bufParams1D_t bufParamsIn1;

   int   fail = 0;
   void *pIn, *pIn1, *pOut;

   int32_t inSamples  = 16;
   int32_t inChannels = 16;

   bufParamsIn0.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn0.dim_x     = inChannels;
   bufParamsIn0.dim_y     = inSamples;
   bufParamsIn0.stride_y  = bufParamsIn0.dim_y * AUDIOLIB_sizeof(bufParamsIn0.data_type);

   bufParamsIn1.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn1.dim_x     = 1;

   bufParamsOut.data_type = bufParamsIn0.data_type;
   bufParamsOut.dim_x     = inChannels;
   bufParamsOut.dim_y     = inSamples;
   bufParamsOut.stride_y  = bufParamsOut.dim_y * AUDIOLIB_sizeof(bufParamsOut.data_type);

   uint64_t In0Size = bufParamsIn0.stride_y * bufParamsIn0.dim_y;
   uint64_t In1Size = bufParamsIn1.dim_x * AUDIOLIB_sizeof(bufParamsIn1.data_type);
   uint64_t OutSize = bufParamsOut.stride_y * bufParamsOut.dim_y;

   AUDIOLIB_bufParams2D_t bufParamsIn0Temp, bufParamsOutTemp;

   pIn  = (void *) malloc(In0Size);
   pIn1 = (void *) malloc(In1Size);
   pOut = (void *) malloc(OutSize);

   while (testNum <= 1013) {

      switch (testNum) {
      case 1000:
         bufParamsIn0Temp.data_type = bufParamsIn0.data_type;
         bufParamsOutTemp.data_type = bufParamsOut.data_type;

         bufParamsIn0Temp.dim_x = bufParamsIn0.dim_x;
         bufParamsOutTemp.dim_x = bufParamsOut.dim_x;

         bufParamsIn0Temp.dim_y = bufParamsIn0.dim_y;
         bufParamsOutTemp.dim_y = bufParamsOut.dim_y;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat =
             AUDIOLIB_subBlockStatistics_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_subBlockStatistics_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1001:

         bufParamsIn0Temp.data_type = AUDIOLIB_UINT32;
         bufParamsOutTemp.data_type = bufParamsOut.data_type;

         bufParamsIn0Temp.dim_x = bufParamsIn0.dim_x;
         bufParamsOutTemp.dim_x = bufParamsOut.dim_x;

         bufParamsIn0Temp.dim_y = bufParamsIn0.dim_y;
         bufParamsOutTemp.dim_y = bufParamsOut.dim_y;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1002:
         bufParamsIn0Temp.data_type = bufParamsIn0.data_type;
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;

         bufParamsIn0Temp.dim_x = bufParamsIn0.dim_x;
         bufParamsOutTemp.dim_x = bufParamsOut.dim_x;

         bufParamsIn0Temp.dim_y = bufParamsIn0.dim_y;
         bufParamsOutTemp.dim_y = bufParamsOut.dim_y;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         bufParamsIn0Temp.data_type = bufParamsIn0.data_type;
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1003: // stream mode other than OFF/ON
         bufParamsIn0Temp       = bufParamsIn0;
         bufParamsOutTemp       = bufParamsOut;
         kerInitArgs.streamMode = 2;
         status_opt =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = (status_opt != AUDIOLIB_ERR_INVALID_VALUE);
         break;
      case 1004: // stream mode needs subBlockSize == dim_x
         bufParamsIn0Temp         = bufParamsIn0;
         bufParamsOutTemp         = bufParamsOut;
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
         kerInitArgs.subBlockSize = bufParamsIn0Temp.dim_x / 2;
         status_opt =
             AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = (status_opt != AUDIOLIB_ERR_INVALID_VALUE);
         break;
      case 1005: { /* stream mode keeps one statistic of all channels: set() rejects per channel with 2+ channels and
                      keeps the settings of the last accepted set() */
         AUDIOLIB_subBlockStatistics_SetArgs kerSetArgs, kerGetArgs;
         AUDIOLIB_STATUS                     status_init, status_valid;
         bufParamsIn0Temp         = bufParamsIn0;
         bufParamsOutTemp         = bufParamsOut;
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
         kerInitArgs.subBlockSize = bufParamsIn0Temp.dim_x;
         kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_init = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerSetArgs.flagPerChanStats = 0;
         kerSetArgs.statisticsType   = AUDIOLIB_STAT_MEAN;
         kerSetArgs.funcStyle        = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_valid                = AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
         kerSetArgs.flagPerChanStats = 1;
         kerSetArgs.statisticsType   = AUDIOLIB_STAT_MAX;
         status_opt                  = AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
         AUDIOLIB_subBlockStatistics_get(handle, &kerGetArgs);
         currentTestFail = ((status_init != AUDIOLIB_SUCCESS) || (status_valid != AUDIOLIB_SUCCESS) ||
                            (status_opt != AUDIOLIB_ERR_INVALID_VALUE) || (kerGetArgs.flagPerChanStats != 0) ||
                            (kerGetArgs.statisticsType != AUDIOLIB_STAT_MEAN));
         break;
      }
      case 1006: { /* stream mode: set() restarts the running state (max of 1, then min and mean of 2 alone) */
         AUDIOLIB_subBlockStatistics_SetArgs kerSetArgs;
         float                              *pInFloat = (float *) pIn, outMax, outMin, outMean;
         int32_t                             mode, i, failures = 0;
         memset(&kerSetArgs, 0, sizeof(kerSetArgs));
         bufParamsIn0Temp         = bufParamsIn0;
         bufParamsOutTemp         = bufParamsOut;
         bufParamsOutTemp.dim_x   = 1;
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
         kerInitArgs.subBlockSize = bufParamsIn0.dim_x;
         /* 0: natural C, 1: optimized */
         for (mode = 0; mode < 2; mode++) {
            kerInitArgs.funcStyle = (mode == 0) ? AUDIOLIB_FUNCTION_NATC : AUDIOLIB_FUNCTION_OPTIMIZED;
            kerSetArgs.funcStyle  = kerInitArgs.funcStyle;
            AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
            for (i = 0; i < (int32_t) (In0Size / sizeof(float)); i++) {
               pInFloat[i] = 1.0f;
            }
            kerSetArgs.statisticsType = AUDIOLIB_STAT_MAX;
            AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
            AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
            outMax = *(float *) pOut;
            for (i = 0; i < (int32_t) (In0Size / sizeof(float)); i++) {
               pInFloat[i] = 2.0f;
            }
            kerSetArgs.statisticsType = AUDIOLIB_STAT_MIN;
            AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
            AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
            outMin                    = *(float *) pOut;
            kerSetArgs.statisticsType = AUDIOLIB_STAT_MEAN;
            AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
            AUDIOLIB_subBlockStatistics_exec(handle, pIn, pOut);
            outMean = *(float *) pOut;
            if ((outMax != 1.0f) || (outMin != 2.0f) || (outMean != 2.0f)) {
               failures++;
            }
         }
         currentTestFail          = (failures != 0);
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         kerInitArgs.subBlockSize = 16;
         break;
      }
      case 1007: { /* null pointers: output buffer parameters and init args */
         AUDIOLIB_STATUS statusOut, statusArgs;
         bufParamsIn0Temp = bufParamsIn0;
         bufParamsOutTemp = bufParamsOut;
         statusOut        = AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, NULL, &kerInitArgs);
         statusArgs = AUDIOLIB_subBlockStatistics_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, NULL);
         currentTestFail = ((statusOut != AUDIOLIB_ERR_NULL_POINTER) || (statusArgs != AUDIOLIB_ERR_NULL_POINTER));
         break;
      }
      case 1008: { /* null input or output pointer at exec time */
         AUDIOLIB_STATUS statusIn, statusOut;
         statusIn        = AUDIOLIB_subBlockStatistics_exec_checkParams(handle, NULL, pOut);
         statusOut       = AUDIOLIB_subBlockStatistics_exec_checkParams(handle, pIn, NULL);
         currentTestFail = ((statusIn != AUDIOLIB_ERR_NULL_POINTER) || (statusOut != AUDIOLIB_ERR_NULL_POINTER));
         break;
      }
      case 1009: { /* get() and set() with null pointers */
         AUDIOLIB_subBlockStatistics_SetArgs kerSetArgs;
         AUDIOLIB_STATUS                     statusGetHandle, statusGetArgs, statusSet;
         memset(&kerSetArgs, 0, sizeof(kerSetArgs));
         statusGetHandle = AUDIOLIB_subBlockStatistics_get(NULL, &kerSetArgs);
         statusGetArgs   = AUDIOLIB_subBlockStatistics_get(handle, NULL);
         statusSet       = AUDIOLIB_subBlockStatistics_set(NULL, &kerSetArgs);
         currentTestFail = ((statusGetHandle != AUDIOLIB_ERR_NULL_POINTER) ||
                            (statusGetArgs != AUDIOLIB_ERR_NULL_POINTER) || (statusSet != AUDIOLIB_ERR_NULL_POINTER));
         break;
      }
      case 1010: { /* init rejects dim_x = 0, subBlockSize = 0 and a dim_x that is not a multiple of subBlockSize */
         AUDIOLIB_STATUS statusDim, statusSbs, statusMultiple;
         bufParamsIn0Temp         = bufParamsIn0;
         bufParamsOutTemp         = bufParamsOut;
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_OPTIMIZED;
         bufParamsIn0Temp.dim_x   = 0;
         kerInitArgs.subBlockSize = 4;
         statusDim = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         bufParamsIn0Temp.dim_x   = bufParamsIn0.dim_x;
         kerInitArgs.subBlockSize = 0;
         statusSbs = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.subBlockSize = bufParamsIn0.dim_x - 1;
         statusMultiple  = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((statusDim != AUDIOLIB_ERR_INVALID_VALUE) || (statusSbs != AUDIOLIB_ERR_INVALID_VALUE) ||
                            (statusMultiple != AUDIOLIB_ERR_INVALID_VALUE));
         kerInitArgs.subBlockSize = 16;
         break;
      }
      case 1011: { /* init and set without init_checkParams reject a data type other than FLOAT32/FLOAT64 */
         AUDIOLIB_subBlockStatistics_SetArgs kerSetArgs;
         AUDIOLIB_STATUS                     statusNatc, statusOpt, statusStream, statusSet;
         memset(&kerSetArgs, 0, sizeof(kerSetArgs));
         bufParamsIn0Temp           = bufParamsIn0;
         bufParamsOutTemp           = bufParamsOut;
         bufParamsIn0Temp.data_type = AUDIOLIB_UINT32;
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;
         kerInitArgs.subBlockSize   = bufParamsIn0.dim_x;
         kerInitArgs.funcStyle      = AUDIOLIB_FUNCTION_NATC;
         kerInitArgs.streamMode     = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         statusNatc = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         statusOpt = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.streamMode = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON;
         statusStream    = AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         statusSet       = AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs);
         currentTestFail = ((statusNatc != AUDIOLIB_ERR_INVALID_TYPE) || (statusOpt != AUDIOLIB_ERR_INVALID_TYPE) ||
                            (statusStream != AUDIOLIB_ERR_INVALID_TYPE) || (statusSet != AUDIOLIB_ERR_INVALID_TYPE));
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         kerInitArgs.subBlockSize = 16;
         break;
      }
      case 1012: { /* the handle size without init args is the mode-OFF size */
         kerInitArgs.streamMode = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         currentTestFail        = (AUDIOLIB_subBlockStatistics_getHandleSize(NULL) !=
                            AUDIOLIB_subBlockStatistics_getHandleSize(&kerInitArgs));
         break;
      }
      case 1013: { /* set() rejects a statistic outside AUDIOLIB_StatisticsType in every function family */
         AUDIOLIB_subBlockStatistics_SetArgs kerSetArgs;
         int32_t                             mode, failures = 0;
         memset(&kerSetArgs, 0, sizeof(kerSetArgs));
         bufParamsIn0Temp            = bufParamsIn0;
         bufParamsOutTemp            = bufParamsOut;
         bufParamsOutTemp.dim_x      = 1;
         kerSetArgs.statisticsType   = AUDIOLIB_STAT_SUM_SQUARES + 1;
         kerSetArgs.flagPerChanStats = 0;
         /* 0: natural C, 1: optimized per sub-block, 2: optimized frame, 3: stream mode */
         for (mode = 0; mode < 4; mode++) {
            kerInitArgs.funcStyle = (mode == 0) ? AUDIOLIB_FUNCTION_NATC : AUDIOLIB_FUNCTION_OPTIMIZED;
            kerInitArgs.streamMode =
                (mode == 3) ? AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_ON : AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
            kerInitArgs.subBlockSize = (mode == 1) ? (bufParamsIn0.dim_x / 2) : bufParamsIn0.dim_x;
            bufParamsOutTemp.dim_x   = bufParamsIn0.dim_x / kerInitArgs.subBlockSize;
            kerSetArgs.funcStyle     = kerInitArgs.funcStyle;
            if (AUDIOLIB_subBlockStatistics_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs) !=
                AUDIOLIB_SUCCESS) {
               failures++;
            }
            if (AUDIOLIB_subBlockStatistics_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
               failures++;
            }
         }
         currentTestFail          = (failures != 0);
         kerInitArgs.streamMode   = AUDIOLIB_SUBBLOCKSTATISTICS_STREAM_OFF;
         kerInitArgs.subBlockSize = 16;
         break;
      }

      default:
         break;
      }

      fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

      sprintf(desc, "%s", "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }
   free(pIn);
   free(pIn1);

   free(pOut);

   free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_subBlockStatistics_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_subBlockStatistics_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_subBlockStatistics_getHandleSize(&kerInitArgs);
   printf("!!! Pushing final execution history. handleSize_LDRA: %d\n", handleSize_LDRA);
#endif

   return fail;
}

/* Main call for insubBlockStatisticsidual test projects */
#if !defined(__ONESHOTTEST)
int main()
{
   int test_fail = 1, cov_fail = 1;

   uint32_t profile[1024 * 3];

   AUDIOLIB_TEST_init();

   test_fail = test_main(&profile[0]);
   cov_fail  = coverage_test_main();
   ;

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

   return test_fail && cov_fail;
}
#endif
