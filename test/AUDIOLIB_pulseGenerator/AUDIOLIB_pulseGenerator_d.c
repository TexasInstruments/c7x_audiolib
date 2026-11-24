// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>
#include <math.h>
#include <stddef.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_pulseGenerator_idat.h"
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

/* Applies the isOn changes the test case requests before the given frame */
static void AUDIOLIB_pulseGenerator_setFrameState(AUDIOLIB_kernelHandle                 handle,
                                                  AUDIOLIB_pulseGenerator_SetArgs      *pKerSetArgs,
                                                  AUDIOLIB_pulseGenerator_testParams_t *pPrm,
                                                  int32_t                               frame)
{
   if (frame == pPrm->isOnOffFrame) {
      pKerSetArgs->isOn = 0;
      AUDIOLIB_pulseGenerator_set(handle, pKerSetArgs);
   }
   if (frame == pPrm->isOnOnFrame) {
      pKerSetArgs->isOn = 1;
      AUDIOLIB_pulseGenerator_set(handle, pKerSetArgs);
   }
}

int AUDIOLIB_pulseGenerator_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   uint64_t               estCycles;
   uint64_t               archCycles;
   AUDIOLIB_bufParams1D_t bufParamsOut;

   uint32_t testNum;
   uint32_t comparisonDone = 0;

   AUDIOLIB_pulseGenerator_testParams_t *prm;
   AUDIOLIB_pulseGenerator_testParams_t  currPrm;
   AUDIOLIB_pulseGenerator_getTestParams(&prm, &test_cases);

   AUDIOLIB_pulseGenerator_InitArgs kerInitArgs;
   AUDIOLIB_pulseGenerator_SetArgs  kerSetArgs;

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 0\n");

   int32_t               handleSize = AUDIOLIB_pulseGenerator_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = calloc(1, handleSize);

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 1\n");

   TI_profile_init("AUDIOLIB_pulseGenerator");
   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_pulseGenerator.csv", "w+");
   fprintf(fpOutputCSV, "Test ID, Bit Width, numSamples,est cycles,"
                        "EVM cycles,EVM/arch, Pass/Fail\n");

   for (tpi = 0; tpi < test_cases; tpi++) {
      numReps                  = prm[tpi].numReps;
      testNum                  = prm[tpi].testID;
      currPrm                  = prm[tpi];
      kerSetArgs.period        = currPrm.period;
      kerSetArgs.onTime        = currPrm.onTime;
      kerInitArgs.samplingRate = currPrm.samplingRate;
      int32_t numExecReps      = currPrm.numExecReps;

      for (repCount = 0; repCount < numReps; repCount++) {
         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         int32_t status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
         int32_t status_ref_vs_opt = TI_TEST_KERNEL_FAIL;

         AUDIOLIB_STATUS status_init = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt  = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat  = AUDIOLIB_SUCCESS;
         estCycles                   = 0;
         archCycles                  = 0;
         currentTestFail             = 0;

         bufParamsOut.data_type = currPrm.dataType;
         bufParamsOut.dim_x     = currPrm.numSamples;

         uint32_t outSizeBytes = bufParamsOut.dim_x * bufParamsOut.data_type;

         void *pOut, *pOutCn;
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            pOut   = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes * numExecReps);
            pOutCn = (void *) malloc(outSizeBytes * numExecReps);
         }
         else if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_MSMC) {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes * numExecReps);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn = (void *) ddrBuffer;
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes * numExecReps);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn = (void *) ddrBuffer;
         }

         AUDIOLIB_DEBUGPRINTFN(0, "pOut: %p pOutCn: %p\n", pOut, pOutCn);

         /* Only run the test if the buffer allocations fit in the heap */
         if (pOut && pOutCn) {
            memset(pOut, 0, outSizeBytes * numExecReps);

            if (prm[tpi].testPattern == STATIC) {
               sprintf(testPatternString, "STATIC");
            }
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 0\n");

            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
            status_init           = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOut, &kerInitArgs);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 1 status_init %d\n",
                                  status_init);

            if (status_init == AUDIOLIB_SUCCESS) {
               kerSetArgs.isOn = currPrm.isOn;
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               status_init = AUDIOLIB_pulseGenerator_init(handle, &bufParamsOut, &kerInitArgs);
               AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs);
               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 2 status_init %d\n",
                                  status_init);

            status_opt = AUDIOLIB_pulseGenerator_exec_checkParams(handle, pOut);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 3 status_opt %d\n", status_opt);

            if (status_opt == AUDIOLIB_SUCCESS) {
               AUDIOLIB_pulseGenerator_setFrameState(handle, &kerSetArgs, &currPrm, 0);
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               status_opt = AUDIOLIB_pulseGenerator_exec(handle, pOut);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();
            }

            /* The following for loop is to call kernel repeatedly so as to
             * train the branch predictor                                   */
            // isOn only switches before frame 0, 1 or the last frame, so no set() runs between the warm calls
            AUDIOLIB_pulseGenerator_setFrameState(handle, &kerSetArgs, &currPrm, 1);
            int32_t k;
            for (k = 0; k < (numExecReps - 2); k++) {
               // run warm instruction cache test
               TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
               AUDIOLIB_asm(" MARK 4");
               status_opt = AUDIOLIB_pulseGenerator_exec(handle, (void *) ((int8_t *) pOut + (k + 1) * outSizeBytes));
               AUDIOLIB_asm(" MARK 5");
               TI_profile_stop();
            }

            // get output to L1D
            int16_t  outSum   = 0;
            int8_t  *pOutTemp = (int8_t *) pOut; // treat output as bytes to be data type agnostic
            uint32_t j;
            for (j = 0; j < bufParamsOut.dim_x; j++) {
               outSum += *pOutTemp;
               pOutTemp++;
            }

            // dummy store of outSum to insure that the compiler does not remove it.
            volatileSum = outSum;

            // run warm instruction cache test
            if (numExecReps != 1) {
               void *pOutFrame = (void *) ((int8_t *) pOut + (numExecReps - 1) * outSizeBytes);

               AUDIOLIB_pulseGenerator_setFrameState(handle, &kerSetArgs, &currPrm, numExecReps - 1);
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);
               AUDIOLIB_asm(" MARK 6");
               status_opt = AUDIOLIB_pulseGenerator_exec(handle, pOutFrame);
               AUDIOLIB_asm(" MARK 7");
               TI_profile_stop();
            }
            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 4 status_opt %d\n", status_opt);

            // initialize the kernel to use the natural C variant
            kerSetArgs.isOn = currPrm.isOn;
            AUDIOLIB_pulseGenerator_init(handle, &bufParamsOut, &kerInitArgs);
            AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs);
#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 5\n");
#endif
            for (k = 0; k < numExecReps; k++) {
               AUDIOLIB_pulseGenerator_setFrameState(handle, &kerSetArgs, &currPrm, k);
               TI_profile_start(TI_PROFILE_KERNEL_CN);
               AUDIOLIB_asm(" MARK 8");
               status_nat = AUDIOLIB_pulseGenerator_exec(handle, (void *) ((int8_t *) pOutCn + k * outSizeBytes));
               AUDIOLIB_asm(" MARK 9");
               TI_profile_stop();
            }

#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 6 status_nat %d\n", status_nat);
#endif
            if (currPrm.dataType == AUDIOLIB_FLOAT32) {
               // Initialize comparison statuses as PASS; fail if any frame fails
               status_nat_vs_opt = TI_TEST_KERNEL_PASS;
               int32_t frame     = 0;
               for (frame = 0; frame < numExecReps; frame++) {
                  int32_t frame_status_nat_vs_opt = TI_compare_mem_2D_float(
                      (void *) ((int8_t *) pOut + frame * outSizeBytes),
                      (void *) ((int8_t *) pOutCn + frame * outSizeBytes), 0.01, (double) powf(2, -10),
                      bufParamsOut.dim_x, 1, 0, AUDIOLIB_sizeof(currPrm.dataType));

                  // Update overall status: fail if any frame fails
                  if (frame_status_nat_vs_opt == TI_TEST_KERNEL_FAIL) {
                     status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
                  }
               }
            }
            else {
               // TBD
            }

            comparisonDone = 1;

            AUDIOLIB_DEBUGPRINTFN(
                0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 7 comparisonDone %d status_nat_vs_opt %d\n",
                comparisonDone, status_nat_vs_opt);

            if (currPrm.staticOut != NULL) {
               if (currPrm.dataType == AUDIOLIB_FLOAT32) {

                  // Initialize reference comparison statuses
                  status_ref_vs_opt = TI_TEST_KERNEL_PASS;

                  int32_t frame = 0;
                  // Frame-by-frame comparison for reference outputs
                  for (frame = 0; frame < numExecReps; frame++) {

                     int32_t frame_status_ref_vs_opt = TI_compare_mem_2DDualStride_float(
                         (void *) ((int8_t *) pOut + frame * outSizeBytes),
                         (void *) ((float *) currPrm.staticOut + frame * currPrm.numSamples), 0.01,
                         (double) powf(2, -10), bufParamsOut.dim_x, 1, 0, 0, AUDIOLIB_sizeof(currPrm.dataType));

                     // Update overall status: fail if any frame fails
                     if (frame_status_ref_vs_opt == TI_TEST_KERNEL_FAIL) {
                        status_ref_vs_opt = TI_TEST_KERNEL_FAIL;
                     }
                  }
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
                                  "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 8 status_nat_vs_opt %d "
                                  "status_ref_vs_opt %d currentTestFail "
                                  "%d\n",
                                  status_nat_vs_opt, status_ref_vs_opt, currentTestFail);

            AUDIOLIB_DEBUGPRINTFN(
                0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 8 status_init %d status_opt %d status_nat %d\n",
                status_init, status_opt, status_nat);

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail = (currentTestFail == 1) || (comparisonDone == 0);
            currentTestFail = currentTestFail || (status_nat_vs_opt == TI_TEST_KERNEL_FAIL);
            currentTestFail = currentTestFail || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL);
            currentTestFail = currentTestFail || (status_init != AUDIOLIB_SUCCESS);
            currentTestFail = currentTestFail || (status_opt != AUDIOLIB_SUCCESS);
            currentTestFail = currentTestFail || (status_nat != AUDIOLIB_SUCCESS);

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_pulseGenerator_d CP 8 fail %d\n", fail);

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            AUDIOLIB_pulseGenerator_get(handle, &kerSetArgs);
            sprintf(desc, "%s generated input | numSamples = %d", testPatternString, currPrm.numSamples);
            AUDIOLIB_pulseGenerator_perfEst(handle, &archCycles, &estCycles);

            // write to CSV, must happen prior to write to screen because
            // TI_profile_formula_add clears values in counters
            fprintf(fpOutputCSV, "%d, %d, %d, %ld, %d, %f, %d\n", currPrm.testID, AUDIOLIB_sizeof(currPrm.dataType) * 8,
                    currPrm.numSamples, estCycles, pProfile[3 * tpi + 1],
                    ((AUDIOLIB_F32) cycles[TI_PROFILE_KERNEL_OPT_WARM]) / ((AUDIOLIB_F32) estCycles), !currentTestFail);

            TI_profile_add_test(testNum++, (currPrm.numSamples * 1), archCycles, estCycles, currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | numSamples = %d", testPatternString, currPrm.numSamples);
            TI_profile_skip_test(desc);

            // clear the counters between runs; normally handled by TI_profile_pulseGenerator_test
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
      TI_memError("AUDIOLIB_pulseGenerator");
      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif
   {
      return AUDIOLIB_pulseGenerator_d(&pProfile[0], 0);
   }
}

int coverage_test_main()
{
   int32_t                          testNum         = 1000;
   int32_t                          currentTestFail = 0;
   AUDIOLIB_pulseGenerator_InitArgs kerInitArgs;
   AUDIOLIB_pulseGenerator_SetArgs  kerSetArgs;

   int32_t               handleSize = AUDIOLIB_pulseGenerator_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = calloc(1, handleSize);

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams1D_t bufParamsOut;

   int   fail = 0;
   void *pOut;

   int32_t numSamples = 16;

   bufParamsOut.data_type = AUDIOLIB_FLOAT32;
   bufParamsOut.dim_x     = numSamples;

   uint64_t OutSize = bufParamsOut.dim_x * bufParamsOut.data_type;

   AUDIOLIB_bufParams1D_t bufParamsOutTemp;

   pOut = (void *) malloc(OutSize);

   kerSetArgs.period        = 1.0f;
   kerSetArgs.onTime        = 0.5f;
   kerSetArgs.isOn          = 1;
   kerInitArgs.samplingRate = 48000;

   while (testNum <= 1006) {

      switch (testNum) {
      case 1000:
         bufParamsOutTemp.data_type = bufParamsOut.data_type;
         bufParamsOutTemp.dim_x     = bufParamsOut.dim_x;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat            = AUDIOLIB_pulseGenerator_init_checkParams(NULL, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt            = AUDIOLIB_pulseGenerator_init_checkParams(NULL, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1001:
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;
         bufParamsOutTemp.dim_x     = bufParamsOut.dim_x;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat            = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt            = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1002:
         bufParamsOutTemp.data_type = bufParamsOut.data_type;
         bufParamsOutTemp.dim_x     = 0;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt            = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail       = (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION);

         bufParamsOutTemp.dim_x   = bufParamsOut.dim_x;
         kerInitArgs.samplingRate = 0;
         status_opt               = AUDIOLIB_pulseGenerator_init_checkParams(handle, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail          = currentTestFail || (status_opt != AUDIOLIB_ERR_INVALID_VALUE);
         kerInitArgs.samplingRate = 48000;
         break;
      case 1003:
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;
         bufParamsOutTemp.dim_x     = bufParamsOut.dim_x;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat            = AUDIOLIB_pulseGenerator_init(handle, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt            = AUDIOLIB_pulseGenerator_init(handle, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1004:
         status_nat      = AUDIOLIB_pulseGenerator_exec_checkParams(handle, NULL);
         status_opt      = AUDIOLIB_pulseGenerator_exec_checkParams(NULL, pOut);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1005:
         status_nat      = AUDIOLIB_pulseGenerator_set(NULL, &kerSetArgs);
         status_opt      = AUDIOLIB_pulseGenerator_get(handle, NULL);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         if (AUDIOLIB_pulseGenerator_set(handle, NULL) != AUDIOLIB_ERR_NULL_POINTER) {
            currentTestFail = 1;
         }
         if (AUDIOLIB_pulseGenerator_get(NULL, &kerSetArgs) != AUDIOLIB_ERR_NULL_POINTER) {
            currentTestFail = 1;
         }
         break;
      case 1006:
         currentTestFail   = 0;
         kerSetArgs.period = -1.0f;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.period = 1.0f;
         kerSetArgs.onTime = -1.0f;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.onTime = 0.5f;
         kerSetArgs.isOn   = 2;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.isOn = 1;
         // NaN, infinity and sample counts past INT32_MAX
         kerSetArgs.period = NAN;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.period = 1.0f;
         kerSetArgs.onTime = NAN;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.onTime = INFINITY;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.onTime = 1.0e9f;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.onTime = 0.5f;
         kerSetArgs.period = 1.0e9f;
         if (AUDIOLIB_pulseGenerator_set(handle, &kerSetArgs) != AUDIOLIB_ERR_INVALID_VALUE) {
            currentTestFail = 1;
         }
         kerSetArgs.period = 1.0f;
         // a rejected set leaves the parameters unchanged
         {
            AUDIOLIB_pulseGenerator_SetArgs getArgs;
            if ((AUDIOLIB_pulseGenerator_get(handle, &getArgs) != AUDIOLIB_SUCCESS) || (getArgs.period == 1.0e9f) ||
                (getArgs.onTime == 1.0e9f)) {
               currentTestFail = 1;
            }
         }
         break;

      default:
         break;
      }

      fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

      sprintf(desc, "%s", "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }
   free(pOut);

   free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_pulseGenerator_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_pulseGenerator_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_pulseGenerator_getHandleSize(&kerInitArgs);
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

   return test_fail && cov_fail;
}
#endif
