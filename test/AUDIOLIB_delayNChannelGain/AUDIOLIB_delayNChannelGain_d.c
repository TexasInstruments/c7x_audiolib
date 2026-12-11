// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_delayNChannelGain_idat.h"
#include "AUDIOLIB_types.h"

/* Comparison tolerances: every value differing from the reference by more than both fails; any value that is not
   bit-exact is reported as a warning. */
#define AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE (1.0e-6)
#define AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE (1.0e-6)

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

/* Compares numValues values of two 1D buffers (the ramp starts). */
static int32_t AUDIOLIB_delayNChannelGain_compareRow(void *pA, void *pB, uint32_t numValues, uint32_t dataType)
{
   return TI_compare_mem_2D_float(pA, pB, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                                  AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, numValues, 1,
                                  numValues * AUDIOLIB_sizeof(dataType), AUDIOLIB_sizeof(dataType));
}

int AUDIOLIB_delayNChannelGain_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering AUDIOLIB_delayNChannelGain_d function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut, bufParamsDelay;
   uint32_t               inpSizeBytes, delaySizeBytes, outSizeBytes, gainSizeBytes;
   uint32_t               testNum;
   uint32_t               comparisonDone = 0;
   uint32_t               numExecReps    = 0, frameCnt, ch;
   uint64_t               estCycles      = 0;
   uint64_t               archCycles     = 0;

   AUDIOLIB_delayNChannelGain_testParams_t *prm;
   AUDIOLIB_delayNChannelGain_testParams_t  currPrm;
   AUDIOLIB_delayNChannelGain_getTestParams(&prm, &test_cases);
   AUDIOLIB_delayNChannelGain_InitArgs kerInitArgs;

   TI_profile_init("AUDIOLIB_delayNChannelGain");

   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_delayNChannelGain.csv", "w+");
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
         int32_t status_ref_vs_nat_Gain      = TI_TEST_KERNEL_FAIL;
         int32_t status_nat_vs_opt           = TI_TEST_KERNEL_FAIL;
         int32_t status_natDelay_vs_optDelay = TI_TEST_KERNEL_FAIL;
         int32_t status_natGain_vs_optGain   = TI_TEST_KERNEL_FAIL;
         int32_t status_ref_vs_opt           = TI_TEST_KERNEL_FAIL;
         int32_t status_refDelay_vs_optDelay = TI_TEST_KERNEL_FAIL;
         int32_t status_refGain_vs_optGain   = TI_TEST_KERNEL_FAIL;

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

         /* Delay rows of strideDelay bytes: D_max + N (linear), or a power-of-two ring (circular) */
         bufParamsDelay.data_type = currPrm.dataType;
         bufParamsDelay.dim_x     = currPrm.strideDelay / AUDIOLIB_sizeof(currPrm.dataType);
         bufParamsDelay.dim_y     = currPrm.numChannels;
         bufParamsDelay.stride_y  = currPrm.strideDelay;

         kerInitArgs.mode       = currPrm.mode;
         kerInitArgs.interleave = currPrm.interleave;
         kerInitArgs.numSamples = currPrm.numSamples;
         for (ch = 0; ch < currPrm.numChannels; ch++) {
            kerInitArgs.delaySize[ch] = ((uint32_t *) currPrm.staticDelaySizeCase)[ch];
         }

         /* The handle holds the ramp table, so its size depends on numSamples */
         int32_t               handleSize = AUDIOLIB_delayNChannelGain_getHandleSize(&kerInitArgs);
         AUDIOLIB_kernelHandle handle     = malloc(handleSize);

         // Here, stride is in bytes; the input is not padded, so a stream reading past it shows in Valgrind
         inpSizeBytes   = numExecReps * bufParamsIn.dim_y * bufParamsIn.stride_y;
         outSizeBytes   = numExecReps * bufParamsOut.dim_y * bufParamsOut.stride_y;
         delaySizeBytes = bufParamsDelay.dim_y * bufParamsDelay.stride_y;
         gainSizeBytes  = currPrm.numChannels * AUDIOLIB_sizeof(currPrm.dataType);

         void *pIn, *pDelay, *pOut, *pOutCn, *pDelayCn, *pGainStart, *pGainStartCn;

         pIn          = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inpSizeBytes);
         pGainStart   = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, gainSizeBytes);
         pGainStartCn = (void *) malloc(gainSizeBytes);

         if (currPrm.mode == AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR) {
            pDelay = (void *) TI_memalign(bufParamsDelay.stride_y, delaySizeBytes);
         }
         else {
            pDelay = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, delaySizeBytes);
         }

         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            pOut     = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
            pOutCn   = (void *) malloc(outSizeBytes);
            pDelayCn = (void *) malloc(delaySizeBytes);
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outSizeBytes);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn   = (void *) ddrBuffer;
            pDelayCn = (void *) (ddrBuffer + outSizeBytes);
         }

         AUDIOLIB_DEBUGPRINTFN(0, "pIn: %p pOut: %p pOutCn: %p\n", pIn, pOut, pOutCn);

         /* Only run the test if the buffer allocations fit in the heap */
         if (handle && pIn && pDelay && pOut && pOutCn && pDelayCn && pGainStart && pGainStartCn) {
            void *pScratch = NULL;

            // Copy data to input buffer for all repetitions (frames)
            for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
               TI_fillBuffer_float(
                   prm[tpi].testPattern, 0, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                   (uint8_t *) prm[tpi].staticRefInCase +
                       frameCnt * bufParamsIn.dim_x * bufParamsIn.dim_y * AUDIOLIB_sizeof(currPrm.dataType),
                   bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y, AUDIOLIB_sizeof(currPrm.dataType),
                   testPatternString);
            }

            // Delay buffer is set to zero, the ramps start at the first frame's start gains
            memset(pDelay, 0, delaySizeBytes);
            memset(pDelayCn, 0, delaySizeBytes);
            memcpy(pGainStart, currPrm.staticGainStartCase, gainSizeBytes);
            memcpy(pGainStartCn, currPrm.staticGainStartCase, gainSizeBytes);

            status_init = AUDIOLIB_delayNChannelGain_init_checkParams(handle, &bufParamsIn, &bufParamsDelay,
                                                                      &bufParamsOut, &kerInitArgs);
            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_delayNChannelGain_d CP 1 status_init %d\n",
                                  status_init);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;

               status_init =
                   AUDIOLIB_delayNChannelGain_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut, &kerInitArgs);

               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            /* The scratch (interleaved only) is sized by the initialized handle */
            if (status_init == AUDIOLIB_SUCCESS) {
               int32_t scratchBytes = AUDIOLIB_delayNChannelGain_getScratchSize(handle);
               pScratch             = (scratchBytes > 0) ? TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, scratchBytes) : NULL;
               status_init = ((scratchBytes > 0) && (pScratch == NULL)) ? AUDIOLIB_ERR_BUFFER_TOO_SMALL : status_init;
            }

            status_opt = AUDIOLIB_delayNChannelGain_exec_checkParams(handle, pIn, currPrm.staticGainCase, pGainStart,
                                                                     pDelay, pOut, pScratch);

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_delayNChannelGain_d CP 3 status_opt %d\n",
                                  status_opt);

            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               // Execute first frame for cold cycle count
               status_opt = AUDIOLIB_delayNChannelGain_exec(handle, pIn, currPrm.staticGainCase, pGainStart, pDelay,
                                                            pOut, pScratch);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();

               /* The following for loop is to call kernel repeatedly so as to
                * train the branch predictor                                     */
               // Execute frames 1 to (numExecReps - 1) for warm instruction cache test
               for (frameCnt = 1; frameCnt < (numExecReps - 1); frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
                  TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
                  AUDIOLIB_asm(" MARK 4");
                  status_opt = AUDIOLIB_delayNChannelGain_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                      (uint8_t *) currPrm.staticGainCase + frameCnt * gainSizeBytes, pGainStart, pDelay,
                      (uint8_t *) pOut + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 5");
                  TI_profile_stop();
               }

               // run warm instruction cache test
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);
               AUDIOLIB_asm(" MARK 6");
               // Execute final frame for WARMWRB instruction cache test
               status_opt = AUDIOLIB_delayNChannelGain_exec(
                   handle, (uint8_t *) pIn + (numExecReps - 1) * bufParamsIn.dim_y * bufParamsIn.stride_y,
                   (uint8_t *) currPrm.staticGainCase + (numExecReps - 1) * gainSizeBytes, pGainStart, pDelay,
                   (uint8_t *) pOut + (numExecReps - 1) * bufParamsOut.dim_y * bufParamsOut.stride_y, pScratch);
               AUDIOLIB_asm(" MARK 7");
               TI_profile_stop();

               AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_delayNChannelGain_d CP 6 status_opt %d\n",
                                     status_opt);
            }

            /* Performance estimate of the last frame, from the optimized handle */
            AUDIOLIB_delayNChannelGain_perfEst(handle, &archCycles, &estCycles, currPrm.dataType);

            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;

            // initialize the kernel to use the natural C variant
            if (status_init == AUDIOLIB_SUCCESS) {
               status_init =
                   AUDIOLIB_delayNChannelGain_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut, &kerInitArgs);
            }

            if (status_init == AUDIOLIB_SUCCESS) {
               // Execute all frames for _cn kernel
               for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_CN);
                  TI_profile_start(TI_PROFILE_KERNEL_CN);
                  AUDIOLIB_asm(" MARK 8");
                  status_nat = AUDIOLIB_delayNChannelGain_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                      (uint8_t *) currPrm.staticGainCase + frameCnt * gainSizeBytes, pGainStartCn, pDelayCn,
                      (uint8_t *) pOutCn + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 9");
                  TI_profile_stop();
               }
            }

            AUDIOLIB_DEBUGPRINTFN(0, "AUDIOLIB_DEBUGPRINT  AUDIOLIB_delayNChannelGain_d CP 8 status_nat %d\n",
                                  status_nat);

            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               status_nat_vs_opt = TI_compare_mem_2D_float(
                   (void *) pOut, (void *) pOutCn, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                   AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, bufParamsOut.dim_x, numExecReps * bufParamsOut.dim_y,
                   bufParamsOut.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

               status_natDelay_vs_optDelay = TI_compare_mem_2D_float(
                   (void *) pDelay, (void *) pDelayCn, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                   AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, bufParamsDelay.dim_x, bufParamsDelay.dim_y,
                   bufParamsDelay.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

               status_natGain_vs_optGain = AUDIOLIB_delayNChannelGain_compareRow(pGainStart, pGainStartCn,
                                                                                 currPrm.numChannels, currPrm.dataType);

               if (currPrm.staticRefOutCase != NULL) {
                  status_ref_vs_opt = TI_compare_mem_2DDualStride_float(
                      (void *) pOut, (void *) currPrm.staticRefOutCase, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                      AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, bufParamsOut.dim_x,
                      numExecReps * bufParamsOut.dim_y, bufParamsOut.stride_y,
                      bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType), AUDIOLIB_sizeof(currPrm.dataType));

                  status_refDelay_vs_optDelay = TI_compare_mem_2D_float(
                      (void *) pDelay, currPrm.staticUpdatedDelayCase, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                      AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, bufParamsDelay.dim_x, bufParamsDelay.dim_y,
                      bufParamsDelay.stride_y, AUDIOLIB_sizeof(currPrm.dataType));

                  status_refGain_vs_optGain = AUDIOLIB_delayNChannelGain_compareRow(
                      pGainStart, currPrm.staticUpdatedGainStartCase, currPrm.numChannels, currPrm.dataType);

                  // For internal testing only
                  status_ref_vs_nat_out = TI_compare_mem_2DDualStride_float(
                      (void *) pOutCn, currPrm.staticRefOutCase, AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE,
                      AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE, bufParamsOut.dim_x,
                      numExecReps * bufParamsOut.dim_y, bufParamsOut.stride_y,
                      bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.dataType), AUDIOLIB_sizeof(currPrm.dataType));

                  status_ref_vs_nat_Delay = TI_compare_mem_2D_float(
                      (void *) pDelayCn, currPrm.staticUpdatedDelayCase,
                      AUDIOLIB_DELAYNCHANNELGAIN_TEST_LOG10_TOLERANCE, AUDIOLIB_DELAYNCHANNELGAIN_TEST_ABS_TOLERANCE,
                      bufParamsDelay.dim_x, bufParamsDelay.dim_y, bufParamsDelay.stride_y,
                      AUDIOLIB_sizeof(currPrm.dataType));

                  status_ref_vs_nat_Gain = AUDIOLIB_delayNChannelGain_compareRow(
                      pGainStartCn, currPrm.staticUpdatedGainStartCase, currPrm.numChannels, currPrm.dataType);

                  comparisonDone = 1;
               }
               else {
                  /* Set to pass since it wasn't supposed to run. */
                  status_ref_vs_opt           = TI_TEST_KERNEL_PASS;
                  status_refDelay_vs_optDelay = TI_TEST_KERNEL_PASS;
                  status_refGain_vs_optGain   = TI_TEST_KERNEL_PASS;
                  status_ref_vs_nat_out       = TI_TEST_KERNEL_PASS;
                  status_ref_vs_nat_Delay     = TI_TEST_KERNEL_PASS;
                  status_ref_vs_nat_Gain      = TI_TEST_KERNEL_PASS;
                  comparisonDone              = 1;
               }
            }

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail =
                ((status_ref_vs_nat_out == TI_TEST_KERNEL_FAIL) || (status_ref_vs_nat_Delay == TI_TEST_KERNEL_FAIL) ||
                 (status_ref_vs_nat_Gain == TI_TEST_KERNEL_FAIL) || (status_nat_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) || (status_natDelay_vs_optDelay == TI_TEST_KERNEL_FAIL) ||
                 (status_natGain_vs_optGain == TI_TEST_KERNEL_FAIL) ||
                 (status_refDelay_vs_optDelay == TI_TEST_KERNEL_FAIL) ||
                 (status_refGain_vs_optGain == TI_TEST_KERNEL_FAIL) || (status_init != AUDIOLIB_SUCCESS) ||
                 (status_opt != AUDIOLIB_SUCCESS) || (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0) ||
                 (currentTestFail == 1))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            AUDIOLIB_DEBUGPRINTFN(0,
                                  "AUDIOLIB_DEBUGPRINT  AUDIOLIB_delayNChannelGain_d CP 10 status_nat_vs_opt %d "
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
            fprintf(fpOutputCSV, " %d, %d, %d, %d, %d, %d, %d, %d, %ld, %ld, %f, %u\n", testNum, currPrm.testPattern,
                    AUDIOLIB_sizeof(currPrm.dataType) * 8, bufParamsDelay.dim_x - currPrm.numSamples,
                    currPrm.numSamples, currPrm.numChannels, currPrm.interleave, currPrm.mode, estCycles,
                    cycles[TI_PROFILE_KERNEL_OPT_WARM],
                    ((AUDIOLIB_F32) cycles[TI_PROFILE_KERNEL_OPT_WARM]) / ((AUDIOLIB_F32) estCycles), !currentTestFail);

            TI_profile_add_test(testNum++, currPrm.numSamples, archCycles, estCycles, currentTestFail, desc);

            if (pScratch != NULL) {
               TI_align_free(pScratch);
            }
         }
         else {
            sprintf(desc, "%s data does not fit in memory | numSamples = %d, numChannels = %d", testPatternString,
                    currPrm.numSamples, currPrm.numChannels);
            TI_profile_skip_test(desc);

            // clear the counters between runs; normally handled by TI_profile_delayNChannelGain_test
            TI_profile_clear_run_stats();
         } // end of memory allocation successful?

         /* Free buffers for each test vector */
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            TI_align_free(pOut);
            free(pOutCn);
            free(pDelayCn);
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            TI_align_free(pOut);
#endif
         }

         TI_align_free(pIn);
         TI_align_free(pDelay);
         TI_align_free(pGainStart);
         free(pGainStartCn);
         free(handle);

      } // end repetitions
   }    // end idat test cases

   /* Close results CSV */
   fclose(fpOutputCSV);

   return fail;
}

int test_main(uint32_t *pProfile)
{

#if !defined(_HOST_BUILD)

   if (TI_cache_init()) {

      TI_memError("AUDIOLIB_delayNChannelGain");

      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif

   {
      return AUDIOLIB_delayNChannelGain_d(&pProfile[0], 0);
   }
}

/* ------------------------------------------------------------------------------------------------
 * Coverage tests 1000-1006
 *
 * Every case runs with float and with double buffers, and each check once per function style
 * (natural C into status_nat, optimized into status_opt). The valid configuration is 16 planar
 * channels of 16 samples, circular delay rows of 512 bytes and every delay 16; each check changes
 * one thing at a time from it.
 * ----------------------------------------------------------------------------------------------*/

#define COVERAGE_NUM_SAMPLES (16)
#define COVERAGE_NUM_CHANNELS (16)
#define COVERAGE_DELAY (16U)
/* Largest handle of the coverage configurations: the init-only checks use frames of up to 65536 samples. */
#define COVERAGE_MAX_NUM_SAMPLES (65536U)

/* Runs init_checkParams() with the natural C style into *pStatusNat and the optimized style into
   *pStatusOpt. With pKerInitArgs NULL both calls are the same. */
static void coverageInitCheckParams(AUDIOLIB_kernelHandle                handle,
                                    const AUDIOLIB_bufParams2D_t        *pIn,
                                    const AUDIOLIB_bufParams2D_t        *pDelay,
                                    const AUDIOLIB_bufParams2D_t        *pOut,
                                    AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs,
                                    AUDIOLIB_STATUS                     *pStatusNat,
                                    AUDIOLIB_STATUS                     *pStatusOpt)
{
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_NATC;
   }
   *pStatusNat = AUDIOLIB_delayNChannelGain_init_checkParams(handle, pIn, pDelay, pOut, pKerInitArgs);
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
   }
   *pStatusOpt = AUDIOLIB_delayNChannelGain_init_checkParams(handle, pIn, pDelay, pOut, pKerInitArgs);
}

/* Runs init() with the natural C style into *pStatusNat and the optimized style into *pStatusOpt.
   The handle is left initialised for the optimized style. */
static void coverageInit(AUDIOLIB_kernelHandle                handle,
                         AUDIOLIB_bufParams2D_t              *pIn,
                         AUDIOLIB_bufParams2D_t              *pDelay,
                         AUDIOLIB_bufParams2D_t              *pOut,
                         AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs,
                         AUDIOLIB_STATUS                     *pStatusNat,
                         AUDIOLIB_STATUS                     *pStatusOpt)
{
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_NATC;
   }
   *pStatusNat = AUDIOLIB_delayNChannelGain_init(handle, pIn, pDelay, pOut, pKerInitArgs);
   if (pKerInitArgs != NULL) {
      pKerInitArgs->funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
   }
   *pStatusOpt = AUDIOLIB_delayNChannelGain_init(handle, pIn, pDelay, pOut, pKerInitArgs);
}

/* Back to the valid configuration, so the checks merged into one case stay independent. */
static void coverageReset(const AUDIOLIB_bufParams2D_t        *pIn,
                          const AUDIOLIB_bufParams2D_t        *pDelay,
                          const AUDIOLIB_bufParams2D_t        *pOut,
                          AUDIOLIB_bufParams2D_t              *pInTemp,
                          AUDIOLIB_bufParams2D_t              *pDelayTemp,
                          AUDIOLIB_bufParams2D_t              *pOutTemp,
                          AUDIOLIB_delayNChannelGain_InitArgs *pKerInitArgs)
{
   int32_t ch;

   *pInTemp                 = *pIn;
   *pDelayTemp              = *pDelay;
   *pOutTemp                = *pOut;
   pKerInitArgs->funcStyle  = AUDIOLIB_FUNCTION_OPTIMIZED;
   pKerInitArgs->mode       = AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR;
   pKerInitArgs->interleave = AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
   pKerInitArgs->numSamples = COVERAGE_NUM_SAMPLES;
   for (ch = 0; ch < AUDIOLIB_DELAYNCHANNELGAIN_MAX_NUM_CHANNELS; ch++) {
      pKerInitArgs->delaySize[ch] = COVERAGE_DELAY;
   }
}

/* Interleaved buffer parameters of the coverage configuration: one row per sample. */
static void coverageInterleaved(AUDIOLIB_bufParams2D_t *pBufParams)
{
   pBufParams->dim_x    = COVERAGE_NUM_CHANNELS;
   pBufParams->dim_y    = COVERAGE_NUM_SAMPLES;
   pBufParams->stride_y = COVERAGE_NUM_CHANNELS * AUDIOLIB_sizeof(pBufParams->data_type);
}

int coverage_test_main()
{
   int32_t                                 currentTestFail = 0;
   AUDIOLIB_delayNChannelGain_InitArgs     kerInitArgs;

   kerInitArgs.numSamples           = COVERAGE_MAX_NUM_SAMPLES;
   int32_t               handleSize = AUDIOLIB_delayNChannelGain_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);

   AUDIOLIB_STATUS status_nat;
   AUDIOLIB_STATUS status_opt;

   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut, bufParamsDelay;
   AUDIOLIB_bufParams2D_t bufParamsInTemp, bufParamsOutTemp, bufParamsDelayTemp;

   int   fail = 0;
   void *pIn, *pDelay, *pOut, *pGain, *pScratch;

   int32_t k, ch, dt, caseId;

   /* A circular row must be aligned to its ring (exec_checkParams checks it); 512 bytes covers both types. */
   const uint32_t ringBytes = AUDIOLIB_DELAYNCHANNELGAIN_RING_MIN_BYTES;
   pIn      = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_NUM_CHANNELS * sizeof(double));
   pDelay   = TI_memalign(ringBytes, ringBytes * COVERAGE_NUM_CHANNELS);
   pOut     = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_NUM_CHANNELS * sizeof(double));
   pGain    = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, 2 * COVERAGE_NUM_CHANNELS * sizeof(double));
   pScratch = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_NUM_CHANNELS * sizeof(double));

#define COVERAGE_RESET()                                                                                               \
   coverageReset(&bufParamsIn, &bufParamsDelay, &bufParamsOut, &bufParamsInTemp, &bufParamsDelayTemp,                  \
                 &bufParamsOutTemp, &kerInitArgs)
#define COVERAGE_EXPECT(expected)                                                                                      \
   currentTestFail = currentTestFail || (status_nat != (expected)) || (status_opt != (expected))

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
         bufParamsDelay.dim_x     = ringBytes / elemSize;
         bufParamsDelay.dim_y     = COVERAGE_NUM_CHANNELS;
         bufParamsDelay.stride_y  = ringBytes;

         bufParamsOut = bufParamsIn;

         COVERAGE_RESET();

         switch (caseId) {
         case 1000:
            /* init_checkParams(): each NULL argument -> NULL_POINTER */
            for (k = 0; k < 5; k++) {
               coverageInitCheckParams((k == 0) ? NULL : handle, (k == 1) ? NULL : &bufParamsInTemp,
                                       (k == 2) ? NULL : &bufParamsDelayTemp, (k == 3) ? NULL : &bufParamsOutTemp,
                                       (k == 4) ? NULL : &kerInitArgs, &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_ERR_NULL_POINTER);
            }
            /* init_checkParams(): input neither FLOAT32 nor FLOAT64, output type != input type, delay type
               != output type -> INVALID_TYPE */
            for (k = 0; k < 3; k++) {
               COVERAGE_RESET();
               if (k == 0) {
                  bufParamsInTemp.data_type    = AUDIOLIB_INT32;
                  bufParamsOutTemp.data_type   = AUDIOLIB_INT32;
                  bufParamsDelayTemp.data_type = AUDIOLIB_INT32;
               }
               else if (k == 1) {
                  bufParamsOutTemp.data_type = otherType;
               }
               else {
                  bufParamsDelayTemp.data_type = otherType;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_TYPE);
            }
            break;

         case 1001:
            /* init_checkParams(): mode other than linear / circular -> NOT_IMPLEMENTED */
            kerInitArgs.mode = 5U;
            coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                    &status_nat, &status_opt);
            COVERAGE_EXPECT(AUDIOLIB_ERR_NOT_IMPLEMENTED);
            /* init_checkParams(): interleave above 1 -> INVALID_VALUE */
            COVERAGE_RESET();
            kerInitArgs.interleave = 2U;
            coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                    &status_nat, &status_opt);
            COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_VALUE);
            /* init_checkParams(): the valid configuration, planar and interleaved, linear and circular -> SUCCESS */
            for (k = 0; k < 4; k++) {
               COVERAGE_RESET();
               if ((k & 1) != 0) {
                  kerInitArgs.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
                  coverageInterleaved(&bufParamsInTemp);
                  coverageInterleaved(&bufParamsOutTemp);
               }
               kerInitArgs.mode =
                   (k < 2) ? AUDIOLIB_DELAYNCHANNELGAIN_MODE_CIRCULAR : AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR;
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                                       &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_SUCCESS);
            }
            break;

         case 1002:
            /* init_checkParams(): input and output grids -> INVALID_DIMENSION: no channels, more than 64 channels,
               no samples, InitArgs::numSamples != frame length, a frame above MAX_NUM_SAMPLES, output width or
               height != input, negative input / output stride, input / output stride shorter than a row, input /
               output stride not a whole number of elements */
            for (k = 0; k < 13; k++) {
               COVERAGE_RESET();
               switch (k) {
               case 0: bufParamsInTemp.dim_y = 0U; bufParamsOutTemp.dim_y = 0U; break;
               case 1: bufParamsInTemp.dim_y = 65U; bufParamsOutTemp.dim_y = 65U; break;
               case 2: bufParamsInTemp.dim_x = 0U; bufParamsOutTemp.dim_x = 0U; break;
               case 3: kerInitArgs.numSamples = COVERAGE_NUM_SAMPLES + 1U; break;
               case 4:
                  bufParamsInTemp.dim_x  = (1U << 26) + 1U;
                  bufParamsOutTemp.dim_x = bufParamsInTemp.dim_x;
                  kerInitArgs.numSamples = bufParamsInTemp.dim_x;
                  break;
               case 5: bufParamsOutTemp.dim_x = COVERAGE_NUM_SAMPLES + 1U; break;
               case 6: bufParamsOutTemp.dim_y = COVERAGE_NUM_CHANNELS + 1U; break;
               case 7: bufParamsInTemp.stride_y = -64; break;
               case 8: bufParamsOutTemp.stride_y = -64; break;
               case 9: bufParamsInTemp.stride_y = (COVERAGE_NUM_SAMPLES - 1) * elemSize; break;
               case 10: bufParamsOutTemp.stride_y = (COVERAGE_NUM_SAMPLES - 1) * elemSize; break;
               case 11: bufParamsInTemp.stride_y = COVERAGE_NUM_SAMPLES * elemSize + 1; break;
               default: bufParamsOutTemp.stride_y = COVERAGE_NUM_SAMPLES * elemSize + 1; break;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp,
                                       &kerInitArgs, &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_DIMENSION);
            }
            break;

         case 1003:
            /* init_checkParams(): delay buffer and scratch -> INVALID_DIMENSION: stride not positive, fewer rows
               than channels, stride not a whole number of elements, rows shorter than D_max + N, circular ring
               below 512 bytes, circular ring not a power of two, interleaved scratch above INT32_MAX bytes */
            for (k = 0; k < 7; k++) {
               COVERAGE_RESET();
               switch (k) {
               case 0: bufParamsDelayTemp.stride_y = 0; break;
               case 1: bufParamsDelayTemp.dim_y = COVERAGE_NUM_CHANNELS - 1U; break;
               case 2: bufParamsDelayTemp.stride_y = ringBytes + 1; break;
               case 3: kerInitArgs.delaySize[3] = (ringBytes / elemSize) - COVERAGE_NUM_SAMPLES + 1U; break;
               case 4:
                  bufParamsDelayTemp.stride_y = (int32_t) (256U / elemSize) * (int32_t) elemSize;
                  for (ch = 0; ch < COVERAGE_NUM_CHANNELS; ch++) {
                     kerInitArgs.delaySize[ch] = 1U;
                  }
                  break;
               case 5: bufParamsDelayTemp.stride_y = (int32_t) ringBytes + (int32_t) (ringBytes / 2U); break;
               default:
                  /* 64 interleaved channels of 2^26 samples: 2^32 or 2^35 bytes of output rows; linear rows of
                     one frame and no history */
                  kerInitArgs.interleave       = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
                  kerInitArgs.mode             = AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR;
                  kerInitArgs.numSamples       = 1U << 26;
                  bufParamsInTemp.dim_x        = 64U;
                  bufParamsInTemp.dim_y        = 1U << 26;
                  bufParamsInTemp.stride_y     = 64 * (int32_t) elemSize;
                  bufParamsOutTemp             = bufParamsInTemp;
                  bufParamsDelayTemp.dim_y     = 64U;
                  bufParamsDelayTemp.stride_y  = (int32_t) ((1U << 26) * elemSize);
                  for (ch = 0; ch < 64; ch++) {
                     kerInitArgs.delaySize[ch] = 0U;
                  }
                  break;
               }
               coverageInitCheckParams(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp,
                                       &kerInitArgs, &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_DIMENSION);
            }
            break;

         case 1004:
            /* init(): each NULL argument -> NULL_POINTER */
            for (k = 0; k < 5; k++) {
               coverageInit((k == 0) ? NULL : handle, (k == 1) ? NULL : &bufParamsInTemp,
                            (k == 2) ? NULL : &bufParamsDelayTemp, (k == 3) ? NULL : &bufParamsOutTemp,
                            (k == 4) ? NULL : &kerInitArgs, &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_ERR_NULL_POINTER);
            }
            /* init(): more than 64 channels -> INVALID_DIMENSION; a type other than FLOAT32 / FLOAT64 ->
               INVALID_TYPE */
            COVERAGE_RESET();
            bufParamsInTemp.dim_y = 65U;
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_DIMENSION);
            COVERAGE_RESET();
            bufParamsInTemp.data_type = AUDIOLIB_INT32;
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            COVERAGE_EXPECT(AUDIOLIB_ERR_INVALID_TYPE);
            /* init(): every variant -> SUCCESS: planar / interleaved, equal / different delays, the
               largest frame (64 channels of 65536 samples, in a ring above 16 MB), linear / circular */
            for (k = 0; k < 16; k++) {
               COVERAGE_RESET();
               if ((k & 8) != 0) {
                  kerInitArgs.mode = AUDIOLIB_DELAYNCHANNELGAIN_MODE_LINEAR;
               }
               if ((k & 1) != 0) {
                  kerInitArgs.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
                  coverageInterleaved(&bufParamsInTemp);
                  coverageInterleaved(&bufParamsOutTemp);
               }
               if ((k & 2) != 0) {
                  kerInitArgs.delaySize[1] = 3U;
               }
               if ((k & 4) != 0) {
                  /* 64 channels of 65536 samples in a 32 MB ring (not allocated: init does not touch pDelay) */
                  kerInitArgs.numSamples      = COVERAGE_MAX_NUM_SAMPLES;
                  bufParamsInTemp.dim_x       = ((k & 1) != 0) ? 64U : COVERAGE_MAX_NUM_SAMPLES;
                  bufParamsInTemp.dim_y       = ((k & 1) != 0) ? COVERAGE_MAX_NUM_SAMPLES : 64U;
                  bufParamsInTemp.stride_y    = (int32_t) (bufParamsInTemp.dim_x * elemSize);
                  bufParamsOutTemp            = bufParamsInTemp;
                  bufParamsDelayTemp.dim_y    = 64U;
                  bufParamsDelayTemp.stride_y = 1 << 25;
               }
               coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs,
                            &status_nat, &status_opt);
               COVERAGE_EXPECT(AUDIOLIB_SUCCESS);
            }
            break;

         case 1005:
            /* exec_checkParams(): each NULL buffer -> NULL_POINTER; no scratch for planar data -> SUCCESS; no scratch
               for interleaved data -> NULL_POINTER; circular rows not aligned to the ring -> NOT_ALIGNED_PTRS_STRIDES
               (the optimized and the natural C handle take the same checks) */
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            for (k = 0; k < 6; k++) {
               status_opt = AUDIOLIB_delayNChannelGain_exec_checkParams(
                   (k == 0) ? NULL : handle, (k == 1) ? NULL : pIn, (k == 2) ? NULL : pGain, (k == 3) ? NULL : pGain,
                   (k == 4) ? NULL : pDelay, (k == 5) ? NULL : pOut, pScratch);
               currentTestFail = currentTestFail || (status_opt != AUDIOLIB_ERR_NULL_POINTER);
            }
            status_opt = AUDIOLIB_delayNChannelGain_exec_checkParams(handle, pIn, pGain, pGain, pDelay, pOut, NULL);
            currentTestFail = currentTestFail || (status_opt != AUDIOLIB_SUCCESS);
            status_opt = AUDIOLIB_delayNChannelGain_exec_checkParams(handle, pIn, pGain, pGain, (uint8_t *) pDelay + 64,
                                                                     pOut, pScratch);
            currentTestFail = currentTestFail || (status_opt != AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES);
            COVERAGE_RESET();
            kerInitArgs.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
            coverageInterleaved(&bufParamsInTemp);
            coverageInterleaved(&bufParamsOutTemp);
            coverageInit(handle, &bufParamsInTemp, &bufParamsDelayTemp, &bufParamsOutTemp, &kerInitArgs, &status_nat,
                         &status_opt);
            status_opt = AUDIOLIB_delayNChannelGain_exec_checkParams(handle, pIn, pGain, pGain, pDelay, pOut, NULL);
            currentTestFail = currentTestFail || (status_opt != AUDIOLIB_ERR_NULL_POINTER);
            break;

         default:
            /* getHandleSize(): NULL or a frame above MAX_NUM_SAMPLES -> -1; getScratchSize(): NULL -> -1 */
            currentTestFail        = currentTestFail || (AUDIOLIB_delayNChannelGain_getHandleSize(NULL) != -1);
            kerInitArgs.numSamples = (1U << 26) + 1U;
            currentTestFail        = currentTestFail || (AUDIOLIB_delayNChannelGain_getHandleSize(&kerInitArgs) != -1);
            currentTestFail        = currentTestFail || (AUDIOLIB_delayNChannelGain_getScratchSize(NULL) != -1);
            break;
         }
      }

      fail = fail || currentTestFail;
      printf("Coverage test %d: %s\n", caseId, currentTestFail ? "FAIL" : "PASS");
   }

   TI_align_free(pIn);
   TI_align_free(pDelay);
   TI_align_free(pOut);
   TI_align_free(pGain);
   TI_align_free(pScratch);
   free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_delayNChannelGain_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_delayNChannelGain_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_delayNChannelGain_getHandleSize(&kerInitArgs);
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
