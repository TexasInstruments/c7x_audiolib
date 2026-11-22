// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>
#include <stddef.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_overwriteControl_idat.h"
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

/* Both data types are 32 bits wide and the kernel only selects or copies words, so every comparison is exact */
static int32_t compareExact(void *a, void *b, uint32_t width, uint32_t height, uint32_t strideBytes)
{
   return TI_compare_mem_2D(a, b, 0, 0, width, height, strideBytes, sizeof(uint32_t));
}

int AUDIOLIB_overwriteControl_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsIn0, bufParamsOut;
   uint64_t               archCycles = 0;
   uint64_t               estCycles  = 0;

   uint32_t testNum;
   uint32_t comparisonDone = 0;

   AUDIOLIB_overwriteControl_testParams_t *prm;
   AUDIOLIB_overwriteControl_testParams_t  currPrm;
   AUDIOLIB_overwriteControl_getTestParams(&prm, &test_cases);

   AUDIOLIB_overwriteControl_InitArgs kerInitArgs;
   AUDIOLIB_overwriteControl_SetArgs  kerSetArgs;

   TI_profile_init("AUDIOLIB_overwriteControl");
   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_overwriteControl.csv", "w+");
   fprintf(fpOutputCSV, "Test ID, Data type, isInterLeave, inSamples, inChannels, "
                        "EVM cycles, estCycles, Pass/Fail\n");

   for (tpi = 0; tpi < test_cases; tpi++) {
      numReps = prm[tpi].numReps;
      testNum = prm[tpi].testID;
      currPrm = prm[tpi];

      kerInitArgs.isInterleave = currPrm.isInterleave;
         kerInitArgs.numChannels  = currPrm.inChannels;

      /* The handle size depends on the channel count, so it is allocated per test case */
      int32_t               handleSize = AUDIOLIB_overwriteControl_getHandleSize(&kerInitArgs);
      AUDIOLIB_kernelHandle handle     = malloc(handleSize);

      for (repCount = 0; repCount < numReps; repCount++) {
         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         int32_t         status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
         int32_t         status_ref_vs_opt = TI_TEST_KERNEL_FAIL;
         AUDIOLIB_STATUS status_init       = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_set        = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt        = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat        = AUDIOLIB_SUCCESS;
         archCycles                        = 0;
         estCycles                         = 0;

         currentTestFail = 0;

         if (currPrm.isInterleave == 1) {
            bufParamsIn0.dim_x = currPrm.inChannels;
            bufParamsIn0.dim_y = currPrm.inSamples;
            bufParamsOut.dim_x = currPrm.inChannels;
            bufParamsOut.dim_y = currPrm.inSamples;
         }
         else {
            bufParamsIn0.dim_x = currPrm.inSamples;
            bufParamsIn0.dim_y = currPrm.inChannels;
            bufParamsOut.dim_x = currPrm.inSamples;
            bufParamsOut.dim_y = currPrm.inChannels;
         }
         bufParamsIn0.data_type = currPrm.dataType;
         bufParamsIn0.stride_y  = currPrm.strideIn;
         bufParamsOut.data_type = currPrm.dataType;
         bufParamsOut.stride_y  = currPrm.strideOut;

         uint32_t inp0SizeBytes = bufParamsIn0.dim_y * bufParamsIn0.stride_y;
         uint32_t outSizeBytes  = bufParamsOut.dim_y * bufParamsOut.stride_y;

         void *pIn0 = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inp0SizeBytes);
         /* the flags and values are what set() takes: plain arrays of numChannels elements */
         int32_t *pOverwrite = (int32_t *) malloc(currPrm.inChannels * sizeof(int32_t));
         float   *pValue     = (float *) malloc(currPrm.inChannels * sizeof(float));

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

         /* Only run the test if the buffer allocations fit in the heap */
         if (handle && pIn0 && pOverwrite && pValue && pOut && pOutCn) {

            if (currPrm.dataType == AUDIOLIB_FLOAT32) {
               TI_fillBuffer_float(prm[tpi].testPattern, 0, pIn0, prm[tpi].staticIn0, bufParamsIn0.dim_x,
                                   bufParamsIn0.dim_y, bufParamsIn0.stride_y, AUDIOLIB_sizeof(currPrm.dataType),
                                   testPatternString);
            }
            else {
               TI_fillBuffer(prm[tpi].testPattern, 0, pIn0, prm[tpi].staticIn0, bufParamsIn0.dim_x, bufParamsIn0.dim_y,
                             bufParamsIn0.stride_y, AUDIOLIB_sizeof(currPrm.dataType), testPatternString);
            }
            memcpy(pOverwrite, prm[tpi].staticIn1, currPrm.inChannels * sizeof(int32_t));
            memcpy(pValue, prm[tpi].staticIn2, currPrm.inChannels * sizeof(float));

            kerSetArgs.overwrite = pOverwrite;
            kerSetArgs.value     = pValue;

            status_init = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
               status_init           = AUDIOLIB_overwriteControl_init(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);
               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            /* init leaves every channel copied, set() makes the overwrites */
            status_set = AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);

            status_opt = AUDIOLIB_overwriteControl_exec_checkParams(handle, pIn0, pOut);

            if (status_opt == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               status_opt = AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);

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
               status_opt = AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);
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
            status_opt = AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);
            AUDIOLIB_asm(" MARK 7");
            TI_profile_stop();

#endif // #if !defined(__C7X_HOSTEM__)
            /* Test _cn kernel. init resets the overwrites, so set() is called again. */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;

            status_nat = AUDIOLIB_overwriteControl_init(handle, &bufParamsIn0, &bufParamsOut, &kerInitArgs);
            if (status_nat == AUDIOLIB_SUCCESS) {
               status_nat = AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);
            }

            TI_profile_start(TI_PROFILE_KERNEL_CN);
            AUDIOLIB_asm(" MARK 8");
            status_nat = (status_nat == AUDIOLIB_SUCCESS) ? AUDIOLIB_overwriteControl_exec(handle, pIn0, pOutCn)
                                                          : status_nat;
            AUDIOLIB_asm(" MARK 9");
            TI_profile_stop();

            status_nat_vs_opt = compareExact(pOut, pOutCn, bufParamsOut.dim_x, bufParamsOut.dim_y, bufParamsOut.stride_y);

            comparisonDone = 1;

            if (currPrm.staticOut != NULL) {
               status_ref_vs_opt = TI_compare_mem_2DDualStride(
                   pOut, currPrm.staticOut, 0, 0, bufParamsOut.dim_x, bufParamsOut.dim_y, bufParamsOut.stride_y,
                   bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType), AUDIOLIB_sizeof(currPrm.dataType));

               comparisonDone = 1;
            }
            else {
               /* Set to pass since it wasn't supposed to run. */
               status_ref_vs_opt = TI_TEST_KERNEL_PASS;
            }

            AUDIOLIB_DEBUGPRINTFN(0,
                                  "AUDIOLIB_DEBUGPRINT  AUDIOLIB_overwriteControl_d status_nat_vs_opt %d "
                                  "status_ref_vs_opt %d\n",
                                  status_nat_vs_opt, status_ref_vs_opt);

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail =
                ((status_nat_vs_opt == TI_TEST_KERNEL_FAIL) || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_init != AUDIOLIB_SUCCESS) || (status_set != AUDIOLIB_SUCCESS) ||
                 (status_opt != AUDIOLIB_SUCCESS) || (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0) ||
                 (currentTestFail == 1))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            sprintf(desc, "%s generated input | inSamples = %d, inChannels = %d", testPatternString, currPrm.inSamples,
                    currPrm.inChannels);
            // write to CSV, must happen prior to write to screen because
            // TI_profile_formula_add clears values in counters
            AUDIOLIB_overwriteControl_perfEst(handle, &archCycles, &estCycles);
            fprintf(fpOutputCSV, "%d, %d, %d, %d, %d, %d ,%ld, %d\n", currPrm.testID,
                    AUDIOLIB_sizeof(currPrm.dataType) * 8, currPrm.isInterleave,
                    currPrm.inSamples, currPrm.inChannels, pProfile[3 * tpi + 1], estCycles, !currentTestFail);

            TI_profile_add_test(testNum++, (currPrm.inSamples * currPrm.inChannels), archCycles, estCycles,
                                currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | inSamples = %d, inChannels = %d", testPatternString,
                    currPrm.inSamples, currPrm.inChannels);
            TI_profile_skip_test(desc);

            // clear the counters between runs
            TI_profile_clear_run_stats();

         } // end of memory allocation successful?

         /* Free buffers for each test vector */
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            free(pOutCn);
            TI_align_free(pOut);
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
#endif
         }
         TI_align_free(pIn0);
         free(pOverwrite);
         free(pValue);

      } // end repetitions
      free(handle);
   } // end idat test cases

   /* Close results CSV */
   fclose(fpOutputCSV);

   return fail;
}

int test_main(uint32_t *pProfile)
{
#if !defined(_HOST_BUILD)
   if (TI_cache_init()) {
      TI_memError("AUDIOLIB_overwriteControl");
      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif
   {
      return AUDIOLIB_overwriteControl_d(&pProfile[0], 0);
   }
}

int coverage_test_main()
{
   int32_t                             testNum         = 1000;
   int32_t                             currentTestFail = 0;
   AUDIOLIB_overwriteControl_InitArgs kerInitArgs;
   AUDIOLIB_overwriteControl_SetArgs  kerSetArgs;

   kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_NATC;
   kerInitArgs.isInterleave = 0;
   kerInitArgs.numChannels  = 16;

   int32_t               handleSize = AUDIOLIB_overwriteControl_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams2D_t bufParamsIn0, bufParamsOut;

   int   fail = 0;
   void *pIn0, *pOut;

   int32_t inSamples  = 16;
   int32_t inChannels = 16;

   bufParamsIn0.data_type = AUDIOLIB_INT32;
   bufParamsIn0.dim_x     = inSamples;
   bufParamsIn0.dim_y     = inChannels;
   bufParamsIn0.stride_y  = bufParamsIn0.dim_x * AUDIOLIB_sizeof(bufParamsIn0.data_type);

   bufParamsOut = bufParamsIn0;

   uint64_t In0Size = bufParamsIn0.stride_y * bufParamsIn0.dim_y;
   uint64_t OutSize = bufParamsOut.stride_y * bufParamsOut.dim_y;

   AUDIOLIB_bufParams2D_t bufParamsIn0Temp, bufParamsOutTemp;

   int32_t overwrite[16] = {1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0};
   float   value[16]     = {0.5f, 0.f, -0.5f, 0.f, 2.f, 0.f, -2.f, 0.f, 0.25f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};

   pIn0 = (void *) calloc(1, In0Size);
   pOut = (void *) calloc(1, OutSize);

   while (testNum <= 1012) {

      bufParamsIn0Temp = bufParamsIn0;
      bufParamsOutTemp = bufParamsOut;

      switch (testNum) {
      case 1000:
         /* init_checkParams: NULL handle -> NULL_POINTER */
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat = AUDIOLIB_overwriteControl_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1001:
         /* init_checkParams: NULL init args and NULL buffer params -> NULL_POINTER */
         status_nat = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, NULL);
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, NULL, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1002:
         /* unsupported input data type -> INVALID_TYPE */
         bufParamsIn0Temp.data_type = AUDIOLIB_UINT32;
         bufParamsOutTemp.data_type = AUDIOLIB_UINT32;
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         status_nat = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsOutTemp, &bufParamsIn0Temp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_TYPE) || (status_opt != AUDIOLIB_ERR_INVALID_TYPE));
         break;
      case 1003:
         /* input and output data types differ -> INVALID_TYPE */
         bufParamsOutTemp.data_type = AUDIOLIB_FLOAT32;
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = (status_opt != AUDIOLIB_ERR_INVALID_TYPE);
         break;
      case 1004:
         /* output dimensions differ from input dimensions -> INVALID_DIMENSION */
         bufParamsOutTemp.dim_x = bufParamsOut.dim_x / 2;
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         bufParamsOutTemp       = bufParamsOut;
         bufParamsOutTemp.dim_y = bufParamsOut.dim_y / 2;
         status_nat = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                            (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;
      case 1005:
         /* numChannels differs from the channel axis of the buffer (dim_y when not interleaved) -> INVALID_DIMENSION */
         kerInitArgs.numChannels  = 8;
         kerInitArgs.isInterleave = 0;
         status_nat = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         /* interleaved: the channel axis is dim_x = 16 samples here, numChannels 16 would match, 8 does not */
         kerInitArgs.isInterleave = 1;
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         kerInitArgs.numChannels  = 16;
         kerInitArgs.isInterleave = 0;
         currentTestFail = ((status_nat != AUDIOLIB_ERR_INVALID_DIMENSION) ||
                            (status_opt != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;
      case 1006:
         /* a valid configuration passes the check */
         status_opt = AUDIOLIB_overwriteControl_init_checkParams(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = (status_opt != AUDIOLIB_SUCCESS);
         break;
      case 1007:
         /* init with NULL handle -> NULL_POINTER */
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
         status_opt = AUDIOLIB_overwriteControl_init(NULL, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         currentTestFail = (status_opt != AUDIOLIB_ERR_NULL_POINTER);
         break;
      case 1008:
         /* exec_checkParams: NULL handle / input / output -> NULL_POINTER; all valid -> SUCCESS */
         status_nat = AUDIOLIB_overwriteControl_exec_checkParams(NULL, pIn0, pOut);
         status_opt = AUDIOLIB_overwriteControl_exec_checkParams(handle, pIn0, pOut);
         currentTestFail = ((status_nat != AUDIOLIB_ERR_NULL_POINTER) || (status_opt != AUDIOLIB_SUCCESS) ||
                            (AUDIOLIB_overwriteControl_exec_checkParams(handle, NULL, pOut) !=
                             AUDIOLIB_ERR_NULL_POINTER) ||
                            (AUDIOLIB_overwriteControl_exec_checkParams(handle, pIn0, NULL) !=
                             AUDIOLIB_ERR_NULL_POINTER));
         break;
      case 1009:
         /* set: NULL handle, NULL args, NULL overwrite, NULL value -> NULL_POINTER */
         kerSetArgs.overwrite = overwrite;
         kerSetArgs.value     = value;
         currentTestFail      = (AUDIOLIB_overwriteControl_set(NULL, &kerSetArgs) != AUDIOLIB_ERR_NULL_POINTER) ||
                           (AUDIOLIB_overwriteControl_set(handle, NULL) != AUDIOLIB_ERR_NULL_POINTER);
         kerSetArgs.overwrite = NULL;
         currentTestFail |= (AUDIOLIB_overwriteControl_set(handle, &kerSetArgs) != AUDIOLIB_ERR_NULL_POINTER);
         kerSetArgs.overwrite = overwrite;
         kerSetArgs.value     = NULL;
         currentTestFail |= (AUDIOLIB_overwriteControl_set(handle, &kerSetArgs) != AUDIOLIB_ERR_NULL_POINTER);
         break;
      case 1010:
         /* plain int: a tie rounds to even, out of range saturates, NaN and Inf give 0 */
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_nat = AUDIOLIB_overwriteControl_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         {
            float v[16] = {2.5f, 0.f, 3.5f, 0.f, -2.5f, 0.f, 3.0e9f, 0.f, -3.0e9f, 0.f, 0.f / 0.f, 0.f, 1.f / 0.f, 0.f,
                           -1.f / 0.f, 0.f};
            kerSetArgs.overwrite = overwrite;
            kerSetArgs.value     = v;
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);
            int32_t *pOut32 = (int32_t *) pOut;
            currentTestFail = (status_nat != AUDIOLIB_SUCCESS) || (pOut32[0 * inSamples] != 2) ||
                              (pOut32[2 * inSamples] != 4) || (pOut32[4 * inSamples] != -2) ||
                              (pOut32[6 * inSamples] != INT32_MAX) || (pOut32[8 * inSamples] != INT32_MIN) ||
                              (pOut32[10 * inSamples] != 0) || (pOut32[12 * inSamples] != 0) ||
                              (pOut32[14 * inSamples] != 0);
         }
         break;
      case 1011:
         /* float: the value is written unchanged and a second set() with no overwrites turns the channel back to a copy */
         bufParamsIn0Temp.data_type = AUDIOLIB_FLOAT32;
         bufParamsOutTemp.data_type = AUDIOLIB_FLOAT32;
         kerInitArgs.funcStyle      = AUDIOLIB_FUNCTION_NATC;
         status_nat = AUDIOLIB_overwriteControl_init(handle, &bufParamsIn0Temp, &bufParamsOutTemp, &kerInitArgs);
         {
            int32_t none[16] = {0};
            int32_t i;
            float  *pInF     = (float *) pIn0;
            float  *pOutF    = (float *) pOut;
            for (i = 0; i < inChannels * inSamples; i++) {
               pInF[i] = (float) i;
            }
            kerSetArgs.overwrite = overwrite;
            kerSetArgs.value     = value;
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);
            currentTestFail = (status_nat != AUDIOLIB_SUCCESS) || (pOutF[0] != 0.5f) || (pOutF[2 * inSamples + 1] != -0.5f);
            kerSetArgs.overwrite = none;
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_set(handle, &kerSetArgs);
            status_nat = (status_nat != AUDIOLIB_SUCCESS) ? status_nat : AUDIOLIB_overwriteControl_exec(handle, pIn0, pOut);
            currentTestFail |= (status_nat != AUDIOLIB_SUCCESS) || (pOutF[0] != 0.f) || (pOutF[2 * inSamples + 1] != (float) (2 * inSamples + 1));
         }
         break;
      case 1012:
         /* getHandleSize grows with the channel count */
         {
            AUDIOLIB_overwriteControl_InitArgs a = kerInitArgs, b = kerInitArgs;
            a.numChannels = 16;
            b.numChannels = 1000;
            currentTestFail = (AUDIOLIB_overwriteControl_getHandleSize(&b) <= AUDIOLIB_overwriteControl_getHandleSize(&a));
         }
         break;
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
   /* For every call of AUDIOLIB_overwriteControl_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_overwriteControl_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_overwriteControl_getHandleSize(&kerInitArgs);
   printf("!!! Pushing final execution history. handleSize_LDRA: %d\n", handleSize_LDRA);
#endif

   return fail;
}

/* Main call for overwriteControl test projects */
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
