// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>
#include <stddef.h>
#include <string.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_typeConversion_idat.h"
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

int AUDIOLIB_typeConversion_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering function");

   int32_t                tpi;
   int32_t                currentTestFail = 0;
   int32_t                fail            = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsIn0, bufParamsOut;
   uint64_t               archCycles = 0;
   uint64_t               estCycles  = 0;

   uint32_t testNum;
   uint32_t comparisonDone = 0;

   AUDIOLIB_typeConversion_testParams_t *prm;
   AUDIOLIB_typeConversion_testParams_t  currPrm;
   AUDIOLIB_typeConversion_getTestParams(&prm, &test_cases);

   AUDIOLIB_typeConversion_InitArgs kerInitArgs;

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 0\n");

   int32_t               handleSize = AUDIOLIB_typeConversion_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 1\n");

   TI_profile_init("AUDIOLIB_typeConversion");
   // file IO for EVM benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_typeConversion.csv", "w+");
   fprintf(fpOutputCSV, "Test ID, Bit Width, inSamples, inChannels, "
                        "estCycles,EVM cycles, Pass/Fail\n");

   for (tpi = 0; tpi < test_cases; tpi++) {
      numReps             = prm[tpi].numReps;
      testNum             = prm[tpi].testID;
      currPrm             = prm[tpi];
      kerInitArgs.testQ31 = currPrm.testQ31;

      for (repCount = 0; repCount < numReps; repCount++) {
         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         int32_t         status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
         int32_t         status_ref_vs_opt = TI_TEST_KERNEL_FAIL;
         AUDIOLIB_STATUS status_init       = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt        = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat        = AUDIOLIB_SUCCESS;
         archCycles                        = 0;
         estCycles                         = 0;

         currentTestFail = 0;

         bufParamsIn0.data_type = currPrm.inDataType;
         bufParamsIn0.dim_x     = currPrm.inSamples;
         bufParamsIn0.dim_y     = currPrm.inChannels;
         bufParamsIn0.stride_y  = bufParamsIn0.dim_x * AUDIOLIB_sizeof(currPrm.inDataType);

         bufParamsOut.data_type = currPrm.outDataType;
         bufParamsOut.dim_x     = currPrm.inSamples;
         bufParamsOut.dim_y     = currPrm.inChannels;
         bufParamsOut.stride_y  = bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.outDataType);

         uint32_t inp0SizeBytes = bufParamsIn0.dim_y * bufParamsIn0.stride_y;
         uint32_t outSizeBytes  = bufParamsOut.dim_y * bufParamsOut.stride_y;

         void *pIn0 = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inp0SizeBytes);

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
         if (pIn0 && pOut && pOutCn) {

            if (currPrm.inDataType == AUDIOLIB_FLOAT32 || currPrm.inDataType == AUDIOLIB_FLOAT64) {

               TI_fillBuffer_float(prm[tpi].testPattern, 0, pIn0, prm[tpi].staticIn0, bufParamsIn0.dim_x,
                                   bufParamsIn0.dim_y, bufParamsIn0.stride_y, AUDIOLIB_sizeof(currPrm.inDataType),
                                   testPatternString);
            }
            else {
               // TBD for other precisions
               TI_fillBuffer(prm[tpi].testPattern, (uint8_t) 255, pIn0, prm[tpi].staticIn0, bufParamsIn0.dim_x,
                             bufParamsIn0.dim_y, bufParamsIn0.stride_y, AUDIOLIB_sizeof(currPrm.inDataType),
                             testPatternString);
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 0\n");

            status_init = AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 1 status_init %d\n",
                                  status_init);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
               status_init           = AUDIOLIB_typeConversion_init(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);
               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 2 status_init %d\n",
                                  status_init);

            status_opt = AUDIOLIB_typeConversion_exec_checkParams(handle, pIn0, pOut);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 3 status_opt %d\n", status_opt);

            if (status_opt == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               status_opt = AUDIOLIB_typeConversion_exec(handle, pIn0, pOut);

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
               status_opt = AUDIOLIB_typeConversion_exec(handle, pIn0, pOut);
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
            status_opt = AUDIOLIB_typeConversion_exec(handle, pIn0, pOut);
            AUDIOLIB_asm(" MARK 7");
            TI_profile_stop();

#endif // #if !defined(__C7X_HOSTEM__)
            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 4 status_opt %d\n", status_opt);

            // initialize the kernel to use the natural C variant
            AUDIOLIB_typeConversion_init(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);

#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 5\n");
#endif
            TI_profile_start(TI_PROFILE_KERNEL_CN);
            AUDIOLIB_asm(" MARK 8");
            status_nat = AUDIOLIB_typeConversion_exec(handle, pIn0, pOutCn);
            AUDIOLIB_asm(" MARK 9");
            TI_profile_stop();

#if AUDIOLIB_DEBUGPRINT
            printf("AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 6 status_nat %d\n", status_nat);
#endif
            if (currPrm.outDataType == AUDIOLIB_FLOAT32 || currPrm.outDataType == AUDIOLIB_FLOAT64) {
               status_nat_vs_opt = TI_compare_mem_2D_float((void *) pOut, (void *) pOutCn, 0, (double) powf(2, -10),
                                                           bufParamsOut.dim_x, bufParamsOut.dim_y,
                                                           bufParamsOut.stride_y, AUDIOLIB_sizeof(currPrm.outDataType));
            }
            else {
               status_nat_vs_opt =
                   TI_compare_mem_2D((void *) pOut, (void *) pOutCn, 0x1, 0, bufParamsOut.dim_x, bufParamsOut.dim_y,
                                     bufParamsOut.stride_y, AUDIOLIB_sizeof(currPrm.outDataType));
            }

            comparisonDone = 1;

            AUDIOLIB_DEBUGPRINTFN(
                0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 7 comparisonDone %d status_nat_vs_opt %d\n",
                comparisonDone, status_nat_vs_opt);

            if (currPrm.staticOut != NULL) {

               if (currPrm.outDataType == AUDIOLIB_FLOAT32 || currPrm.outDataType == AUDIOLIB_FLOAT64) {

                  status_ref_vs_opt = TI_compare_mem_2DDualStride_float(
                      (void *) pOut, (void *) currPrm.staticOut, 0, (double) powf(2, -10), bufParamsOut.dim_x,
                      bufParamsOut.dim_y, bufParamsOut.stride_y,
                      bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.outDataType), AUDIOLIB_sizeof(currPrm.outDataType));
               }
               else {
                  status_ref_vs_opt = TI_compare_mem_2DDualStride(
                      (void *) pOut, currPrm.staticOut, 0x1, 0, bufParamsOut.dim_x, bufParamsOut.dim_y,
                      bufParamsOut.stride_y, bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.outDataType),
                      AUDIOLIB_sizeof(currPrm.outDataType));
               }

               comparisonDone = 1;
            }
            else {
               /* Set to pass since it wasn't supposed to run. */
               status_ref_vs_opt = TI_TEST_KERNEL_PASS;
            }

            AUDIOLIB_DEBUGPRINTFN(
                0,
                "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 8 status_nat_vs_opt %d status_ref_vs_opt "
                "%d currentTestFail "
                "%d\n",
                status_nat_vs_opt, status_ref_vs_opt, currentTestFail);

            AUDIOLIB_DEBUGPRINTFN(
                0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 8 status_init %d status_opt %d status_nat %d\n",
                status_init, status_opt, status_nat);

            /* Set the 'fail' flag based on test vector comparison results */

            currentTestFail =
                ((status_nat_vs_opt == TI_TEST_KERNEL_FAIL) || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_init != AUDIOLIB_SUCCESS) || (status_opt != AUDIOLIB_SUCCESS) ||
                 (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0) || (currentTestFail == 1))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_typeConversion_d CP 8 fail %d\n", fail);

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            sprintf(desc, "%s generated input | inSamples = %d, inChannels = %d", testPatternString, currPrm.inSamples,
                    currPrm.inChannels);
            // Get performance estimate (needed for TI_profile_add_test)
            AUDIOLIB_typeConversion_perfEst(handle, &archCycles, &estCycles, currPrm.inDataType, currPrm.outDataType);

            TI_profile_add_test(testNum++, (currPrm.inSamples * currPrm.inChannels), archCycles, estCycles,
                                currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | inSamples = %d, inChannels = %d", testPatternString,
                    currPrm.inSamples, currPrm.inChannels);
            TI_profile_skip_test(desc);

            // clear the counters between runs; normally handled by TI_profile_typeConversion_test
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
         TI_align_free(pIn0);

      } // end repetitions

      // Write to CSV once per test case (after all repetitions)
      // Uses final values from last repetition
      fprintf(fpOutputCSV, "%d, %d, %d, %d,%ld, %d , %d\n", currPrm.testID, AUDIOLIB_sizeof(currPrm.outDataType) * 8,
              currPrm.inSamples, currPrm.inChannels, estCycles, pProfile[3 * tpi + 1], !currentTestFail);
   } // end idat test cases

   free(handle);
   /* Close results CSV */
   fclose(fpOutputCSV);

   return fail;
}

int test_main(uint32_t *pProfile)
{
#if !defined(_HOST_BUILD)
   if (TI_cache_init()) {
      TI_memError("AUDIOLIB_typeConversion");
      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif
   {
      return AUDIOLIB_typeConversion_d(&pProfile[0], 0);
   }
}

int coverage_test_main()
{
   int32_t                          testNum         = 1000;
   int32_t                          currentTestFail = 0;
   AUDIOLIB_typeConversion_InitArgs kerInitArgs;

   int32_t               handleSize = AUDIOLIB_typeConversion_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams2D_t bufParamsIn0, bufParamsOut;

   int   fail = 0;
   void *pIn0, *pOut;

   int32_t inSamples  = 16;
   int32_t inChannels = 16;

   bufParamsIn0.data_type = AUDIOLIB_FLOAT32;
   bufParamsIn0.dim_x     = inChannels;
   bufParamsIn0.dim_y     = inSamples;
   bufParamsIn0.stride_y  = bufParamsIn0.dim_y * AUDIOLIB_sizeof(bufParamsIn0.data_type);

   bufParamsOut.data_type = bufParamsIn0.data_type;
   bufParamsOut.dim_x     = inChannels;
   bufParamsOut.dim_y     = inSamples;
   bufParamsOut.stride_y  = bufParamsOut.dim_y * AUDIOLIB_sizeof(bufParamsOut.data_type);

   uint64_t In0Size = bufParamsIn0.stride_y * bufParamsIn0.dim_y;
   uint64_t OutSize = bufParamsOut.stride_y * bufParamsOut.dim_y;

   AUDIOLIB_bufParams2D_t bufParamsIn0Temp, bufParamsOutTemp;

   pIn0 = (void *) malloc(In0Size);
   pOut = (void *) malloc(OutSize);

   while (testNum <= 1006) {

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
             AUDIOLIB_typeConversion_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_typeConversion_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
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
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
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
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         bufParamsIn0Temp.data_type = bufParamsIn0.data_type;
         bufParamsOutTemp.data_type = bufParamsOut.data_type;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1003:
         /* Valid type pair but mismatched dim_x -> INVALID_DIMENSION
          * (covers the first operand of the dimension-consistency check). */
         bufParamsIn0Temp.data_type = AUDIOLIB_INT16;
         bufParamsOutTemp.data_type = AUDIOLIB_FLOAT32;

         bufParamsIn0Temp.dim_x = bufParamsIn0.dim_x;
         bufParamsOutTemp.dim_x = bufParamsIn0.dim_x + 1;

         bufParamsIn0Temp.dim_y = bufParamsIn0.dim_y;
         bufParamsOutTemp.dim_y = bufParamsIn0.dim_y;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail =
             ((status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) || (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;
      case 1004:
         /* Valid type pair, matching dim_x but mismatched dim_y -> INVALID_DIMENSION
          * (covers the second operand of the dimension-consistency check). */
         bufParamsIn0Temp.data_type = AUDIOLIB_INT16;
         bufParamsOutTemp.data_type = AUDIOLIB_FLOAT32;

         bufParamsIn0Temp.dim_x = bufParamsIn0.dim_x;
         bufParamsOutTemp.dim_x = bufParamsIn0.dim_x;

         bufParamsIn0Temp.dim_y = bufParamsIn0.dim_y;
         bufParamsOutTemp.dim_y = bufParamsIn0.dim_y + 1;

         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt =
             AUDIOLIB_typeConversion_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail =
             ((status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) || (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;

      case 1005: {
         /* Padded (non-tight) strides on the q15/q23 -> float and float -> q23 paths, which take the 2D
          * template branch. Compare optimized against natural C on the valid samples. */
         struct {
            AUDIOLIB_data_type_e inType;
            AUDIOLIB_data_type_e outType;
         } const convPairs[] = {
             {AUDIOLIB_INT16, AUDIOLIB_FLOAT32}, {AUDIOLIB_INT16, AUDIOLIB_FLOAT64},
             {AUDIOLIB_INT32, AUDIOLIB_FLOAT32}, {AUDIOLIB_INT32, AUDIOLIB_FLOAT64},
             {AUDIOLIB_FLOAT32, AUDIOLIB_INT32}, {AUDIOLIB_FLOAT64, AUDIOLIB_INT32},
         };

         const uint32_t strideSamples = 64;
         const uint32_t paddedDimX    = 48;
         const uint32_t paddedDimY    = 3;
         const uint32_t bufBytes      = strideSamples * paddedDimY * sizeof(double);

         void *pInPad    = malloc(bufBytes);
         void *pOutPad   = malloc(bufBytes);
         void *pOutPadCn = malloc(bufBytes);

         uint32_t c, i;
         int32_t  statusAcc;

         currentTestFail = 0;

         for (c = 0; c < sizeof(convPairs) / sizeof(convPairs[0]); c++) {
            bufParamsIn0Temp.data_type = convPairs[c].inType;
            bufParamsIn0Temp.dim_x     = paddedDimX;
            bufParamsIn0Temp.dim_y     = paddedDimY;
            bufParamsIn0Temp.stride_y  = strideSamples * AUDIOLIB_sizeof(convPairs[c].inType);

            bufParamsOutTemp.data_type = convPairs[c].outType;
            bufParamsOutTemp.dim_x     = paddedDimX;
            bufParamsOutTemp.dim_y     = paddedDimY;
            bufParamsOutTemp.stride_y  = strideSamples * AUDIOLIB_sizeof(convPairs[c].outType);

            memset(pInPad, 0, bufBytes);
            memset(pOutPad, 0, bufBytes);
            memset(pOutPadCn, 0, bufBytes);

            for (i = 0; i < strideSamples * paddedDimY; i++) {
               if (convPairs[c].inType == AUDIOLIB_INT16) {
                  ((int16_t *) pInPad)[i] = (int16_t) ((int32_t) (i * 997u) % 60000 - 30000);
               }
               else if (convPairs[c].inType == AUDIOLIB_INT32) {
                  ((int32_t *) pInPad)[i] = (int32_t) (i * 99991u) % 8000000 - 4000000;
               }
               else if (convPairs[c].inType == AUDIOLIB_FLOAT32) {
                  ((float *) pInPad)[i] = ((float) ((int32_t) (i % 200) - 100)) / 128.0f;
               }
               else {
                  ((double *) pInPad)[i] = ((double) ((int32_t) (i % 200) - 100)) / 128.0;
               }
            }

            kerInitArgs.testQ31 = 0;

            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
            statusAcc = (int32_t) AUDIOLIB_typeConversion_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
            statusAcc |= (int32_t) AUDIOLIB_typeConversion_exec(handle, pInPad, pOutPadCn);

            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
            statusAcc |= (int32_t) AUDIOLIB_typeConversion_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
            statusAcc |= (int32_t) AUDIOLIB_typeConversion_exec(handle, pInPad, pOutPad);

            int32_t cmp;
            if (convPairs[c].outType == AUDIOLIB_FLOAT32 || convPairs[c].outType == AUDIOLIB_FLOAT64) {
               cmp = TI_compare_mem_2D_float((void *) pOutPad, (void *) pOutPadCn, 0, (double) powf(2, -10),
                                             bufParamsOutTemp.dim_x, bufParamsOutTemp.dim_y,
                                             bufParamsOutTemp.stride_y, AUDIOLIB_sizeof(convPairs[c].outType));
            }
            else {
               cmp = TI_compare_mem_2D((void *) pOutPad, (void *) pOutPadCn, 0x1, 0, bufParamsOutTemp.dim_x,
                                       bufParamsOutTemp.dim_y, bufParamsOutTemp.stride_y,
                                       AUDIOLIB_sizeof(convPairs[c].outType));
            }

            if ((statusAcc != (int32_t) AUDIOLIB_SUCCESS) || (cmp != TI_TEST_KERNEL_PASS)) {
               currentTestFail = 1;
            }
         }

         free(pInPad);
         free(pOutPad);
         free(pOutPadCn);
         break;
      }

      case 1006: {
         /* Natural C float/double -> Q31: lower saturation (<= -1.0) and NaN/Inf handling */
         float                 inF[6]       = {-1.0f, -2.0f, NAN, INFINITY, -INFINITY, 0.5f};
         double                inD[6]       = {-1.0, -2.0, NAN, INFINITY, -INFINITY, 0.5};
         const int32_t         expected[6]  = {INT32_MIN, INT32_MIN, 0, 0, 0, 1073741824};
         int32_t               outQ31[6];
         AUDIOLIB_data_type_e  inTypes[2]   = {AUDIOLIB_FLOAT32, AUDIOLIB_FLOAT64};
         uint32_t              t, k;
         int32_t               statusAcc1006;

         currentTestFail = 0;

         for (t = 0; t < 2; t++) {
            bufParamsIn0Temp.data_type = inTypes[t];
            bufParamsIn0Temp.dim_x     = 6;
            bufParamsIn0Temp.dim_y     = 1;
            bufParamsIn0Temp.stride_y  = 6 * AUDIOLIB_sizeof(inTypes[t]);

            bufParamsOutTemp.data_type = AUDIOLIB_INT32;
            bufParamsOutTemp.dim_x     = 6;
            bufParamsOutTemp.dim_y     = 1;
            bufParamsOutTemp.stride_y  = 6 * AUDIOLIB_sizeof(AUDIOLIB_INT32);

            kerInitArgs.testQ31   = 1;
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
            statusAcc1006 =
                (int32_t) AUDIOLIB_typeConversion_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
            statusAcc1006 |=
                (int32_t) AUDIOLIB_typeConversion_exec(handle, (t == 0) ? (void *) inF : (void *) inD, outQ31);

            if (statusAcc1006 != (int32_t) AUDIOLIB_SUCCESS) {
               currentTestFail = 1;
            }
            for (k = 0; k < 6; k++) {
               if (outQ31[k] != expected[k]) {
                  currentTestFail = 1;
               }
            }
         }
         kerInitArgs.testQ31 = 0;
         break;
      }

      default:
         break;
      }

      fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

      sprintf(desc, "%s", "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }
   free(pIn0);

   free(pOut);

   free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_typeConversion_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_typeConversion_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_typeConversion_getHandleSize(&kerInitArgs);
   printf("!!! Pushing final execution history. handleSize_LDRA: %d\n", handleSize_LDRA);
#endif

   return fail;
}

/* Main call for intypeConversionidual test projects */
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
