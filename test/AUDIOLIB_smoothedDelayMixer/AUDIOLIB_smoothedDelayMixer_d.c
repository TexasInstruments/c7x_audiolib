// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

#include <audiolib.h>
#include <math.h>

// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_smoothedDelayMixer_idat.h"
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

/* Seed the running delays and gains with the start values (smoothing 0); the targets (pKerSetArgs)
   are set() right after, before the first frame. */
static AUDIOLIB_STATUS AUDIOLIB_smoothedDelayMixer_setStart(AUDIOLIB_kernelHandle                handle,
                                                            uint32_t                            *startDelay,
                                                            float                               *startGain,
                                                            AUDIOLIB_smoothedDelayMixer_SetArgs *pKerSetArgs)
{
   AUDIOLIB_smoothedDelayMixer_SetArgs startArgs = *pKerSetArgs;

   startArgs.delay              = startDelay;
   startArgs.gain               = startGain;
   startArgs.smoothingTimeDelay = 0.0f;
   startArgs.smoothingTimeGain  = 0.0f;

   return AUDIOLIB_smoothedDelayMixer_set(handle, &startArgs);
}

/* Reference data comparison of the natural C kernel: output and final delay buffer. */
int AUDIOLIB_smoothedDelayMixer_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering AUDIOLIB_smoothedDelayMixer_d function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsIn, bufParamsOut, bufParamsDelay;
   uint32_t               inpSizeBytes, delaySizeBytes, outSizeBytes;
   uint32_t               testNum;
   uint32_t               scratchSizeBytes;
   uint32_t               comparisonDone = 0;
   uint32_t               numExecReps    = 0, frameCnt;
   int32_t                eleCount       = 0;
   uint64_t               estCycles      = 0;
   uint64_t               archCycles     = 0;

   AUDIOLIB_smoothedDelayMixer_testParams_t *prm;
   AUDIOLIB_smoothedDelayMixer_testParams_t  currPrm;
   AUDIOLIB_smoothedDelayMixer_getTestParams(&prm, &test_cases);
   AUDIOLIB_smoothedDelayMixer_InitArgs kerInitArgs;
   AUDIOLIB_smoothedDelayMixer_SetArgs  kerSetArgs;

   int32_t               handleSize = AUDIOLIB_smoothedDelayMixer_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);
   if (handle == NULL) {
      AUDIOLIB_DEBUGPRINTFN(0, "Memory allocation failed for handle\n");
      fail = 1;
   }

   TI_profile_init("AUDIOLIB_smoothedDelayMixer");

   // file IO for Loki benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_smoothedDelayMixer.csv", "w+");
   fprintf(fpOutputCSV, "Test ID,Test type,Bit Width,maxDelay,numSamples,inChannels,outChannels,Interleave,Mode,"
                        "Est cycles,EVM cycles,EVM/Est,Pass/Fail\n");

   for (tpi = 0; (tpi < test_cases) && (handle != NULL); tpi++) {
      numReps = prm[tpi].numReps;
      testNum = prm[tpi].testID;
      currPrm = prm[tpi];

      for (repCount = 0; repCount < numReps; repCount++) {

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
            bufParamsIn.dim_x = currPrm.inChannels;
            bufParamsIn.dim_y = currPrm.numSamples;

            bufParamsOut.dim_x = currPrm.outChannels;
            bufParamsOut.dim_y = currPrm.numSamples;
         }
         else {
            bufParamsIn.dim_x = currPrm.numSamples;
            bufParamsIn.dim_y = currPrm.inChannels;

            bufParamsOut.dim_x = currPrm.numSamples;
            bufParamsOut.dim_y = currPrm.outChannels;
         }

         /* maxDelay sizes the delay (history) buffer; the delays themselves are given by set() */
         uint32_t maxDelay = currPrm.maxDelay;

         uint32_t CircularBufBaseMmemSize = 512;

         if (currPrm.mode == 0) {
            bufParamsDelay.data_type = currPrm.dataType;
            bufParamsDelay.dim_x     = maxDelay;
            bufParamsDelay.dim_y     = currPrm.inChannels;
            bufParamsDelay.stride_y  = (maxDelay + currPrm.numSamples) * AUDIOLIB_sizeof(currPrm.dataType);
         }
         else {
            while (CircularBufBaseMmemSize < (maxDelay + currPrm.numSamples)) {
               CircularBufBaseMmemSize *= 2;
            }

            bufParamsDelay.data_type = currPrm.dataType;
            bufParamsDelay.dim_x     = maxDelay + currPrm.numSamples;
            bufParamsDelay.dim_y     = currPrm.inChannels;
            bufParamsDelay.stride_y  = CircularBufBaseMmemSize * AUDIOLIB_sizeof(currPrm.dataType);
         }

         kerInitArgs.funcStyle    = AUDIOLIB_FUNCTION_NATC;
         kerInitArgs.mode         = currPrm.mode;
         kerInitArgs.interleave   = currPrm.interleave;
         kerInitArgs.samplingRate = currPrm.samplingRate;
         kerInitArgs.maxDelay     = maxDelay;

         kerSetArgs.delay              = (uint32_t *) currPrm.staticTargetDelayCase;
         kerSetArgs.gain               = (float *) currPrm.staticTargetGainCase;
         kerSetArgs.smoothingTimeDelay = currPrm.smoothingTimeDelay;
         kerSetArgs.smoothingTimeGain  = currPrm.smoothingTimeGain;

         eleCount             = 2 * (__C7X_VEC_SIZE_BYTES__ / AUDIOLIB_sizeof(currPrm.dataType));
         int32_t dim_y_padded = AUDIOLIB_ROW_STRIDE(bufParamsIn.dim_y, eleCount);

         // Here, stride is in bytes
         inpSizeBytes   = numExecReps * dim_y_padded * bufParamsIn.stride_y;
         outSizeBytes   = numExecReps * bufParamsOut.dim_y * bufParamsOut.stride_y;
         delaySizeBytes = bufParamsDelay.dim_y * bufParamsDelay.stride_y;
         /**
          * @brief Upper bound of the optimized kernel scratch buffer, in bytes.
          *
          * Layout: [ fade weight table | tap row | (interleaved) staging rows | ping row ]
          *  - fade weight table: numSamples rounded up to a quad of vectors
          *  - tap row: the cross-faded tap of a path whose delay moves
          *  - staging rows: one row per output channel, interleaved data only
          *  - ping row: the second row of the ping-pong accumulate
          *
          * Each row is counted as a quad-rounded row. quadElems is a variable because
          * AUDIOLIB_ROW_STRIDE does not parenthesise its arguments.
          */
         int32_t quadElems = 4 * eleCount;
         int32_t stagingElems = (currPrm.interleave == AUDIOLIB_DATA_FORMAT_INTERLEAVED)
                                    ? (currPrm.numSamples * AUDIOLIB_ROW_STRIDE(currPrm.outChannels, eleCount))
                                    : 0;
         scratchSizeBytes = ((3 * AUDIOLIB_ROW_STRIDE(currPrm.numSamples, quadElems)) + stagingElems) *
                            AUDIOLIB_sizeof(currPrm.dataType);

         void *pIn, *pDelay, *pOut, *pOutCn, *pDelayCn, *pScratch;

         pIn = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inpSizeBytes);

         if (currPrm.mode == AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR) {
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

         /* Only run the test if the buffer allocations fit in the heap */
         if (pIn && pDelay && pOut && pOutCn && pScratch && pDelayCn) {
            // Copy data to input buffer for all repetitions (frames)
            for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
               TI_fillBuffer_float(prm[tpi].testPattern, 0,
                                   (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y,
                                   (uint8_t *) prm[tpi].staticRefInCase +
                                       frameCnt * bufParamsIn.dim_x * bufParamsIn.dim_y *
                                           AUDIOLIB_sizeof(currPrm.dataType),
                                   bufParamsIn.dim_x, bufParamsIn.dim_y, bufParamsIn.stride_y,
                                   AUDIOLIB_sizeof(currPrm.dataType), testPatternString);
            }

            // Delay buffer is set to zero
            memset(pDelay, 0, delaySizeBytes);
            memset(pDelayCn, 0, delaySizeBytes);

            status_init = AUDIOLIB_smoothedDelayMixer_init_checkParams(handle, &bufParamsIn, &bufParamsDelay,
                                                                       &bufParamsOut, &kerInitArgs);
            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;

               status_init = AUDIOLIB_smoothedDelayMixer_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                              &kerInitArgs);

               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }

            if ((status_init == AUDIOLIB_SUCCESS) &&
                ((uint32_t) AUDIOLIB_smoothedDelayMixer_getScratchSize(handle) > scratchSizeBytes)) {
               status_init = AUDIOLIB_ERR_BUFFER_TOO_SMALL;
            }

            if (status_init == AUDIOLIB_SUCCESS) {
               status_opt = AUDIOLIB_smoothedDelayMixer_exec_checkParams(handle, pIn, pDelay, pOut, pScratch);
            }

            // Initial delays and gains (smoothing 0), then the targets: the smoothed change
            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               status_opt = AUDIOLIB_smoothedDelayMixer_setStart(handle, (uint32_t *) currPrm.staticDelaySizeCase,
                                                                 (float *) currPrm.staticGainInitCase, &kerSetArgs);
            }
            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               status_opt = AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs);
            }

            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               // Execute first frame for cold cycle count
               status_opt = AUDIOLIB_smoothedDelayMixer_exec(handle, pIn, pDelay, pOut, pScratch);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();

               /* The following for loop is to call kernel repeatedly so as to
                * train the branch predictor                                     */
               // Execute frames 1 to (numExecReps - 1) for warm instruction cache test
               for (frameCnt = 1; frameCnt < (numExecReps - 1); frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
                  TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
                  AUDIOLIB_asm(" MARK 4");
                  status_opt = AUDIOLIB_smoothedDelayMixer_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelay,
                      (uint8_t *) pOut + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 5");
                  TI_profile_stop();
               }

               // run warm instruction cache test
               TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);
               AUDIOLIB_asm(" MARK 6");
               // Execute final frame for WARMWRB instruction cache test
               status_opt = AUDIOLIB_smoothedDelayMixer_exec(
                   handle, (uint8_t *) pIn + (numExecReps - 1) * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelay,
                   (uint8_t *) pOut + (numExecReps - 1) * bufParamsOut.dim_y * bufParamsOut.stride_y, pScratch);
               AUDIOLIB_asm(" MARK 7");
               TI_profile_stop();
            }

            /* Performance estimate of the last frame, from the optimized handle */
            AUDIOLIB_smoothedDelayMixer_perfEst(handle, &archCycles, &estCycles, currPrm.dataType);

            /* Test _cn kernel */
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;

            // initialize the kernel to use the natural C variant
            if (status_init == AUDIOLIB_SUCCESS) {
               status_init = AUDIOLIB_smoothedDelayMixer_init(handle, &bufParamsIn, &bufParamsDelay, &bufParamsOut,
                                                              &kerInitArgs);
            }

            // Initial delays and gains (smoothing 0), then the targets: the smoothed change
            if (status_init == AUDIOLIB_SUCCESS) {
               status_nat = AUDIOLIB_smoothedDelayMixer_setStart(handle, (uint32_t *) currPrm.staticDelaySizeCase,
                                                                 (float *) currPrm.staticGainInitCase, &kerSetArgs);
            }
            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               status_nat = AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs);
            }

            if ((status_init == AUDIOLIB_SUCCESS) && (status_nat == AUDIOLIB_SUCCESS)) {
               // Execute all frames for _cn kernel
               for (frameCnt = 0; frameCnt < numExecReps; frameCnt++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_CN);
                  TI_profile_start(TI_PROFILE_KERNEL_CN);
                  AUDIOLIB_asm(" MARK 8");
                  status_nat = AUDIOLIB_smoothedDelayMixer_exec(
                      handle, (uint8_t *) pIn + frameCnt * bufParamsIn.dim_y * bufParamsIn.stride_y, pDelayCn,
                      (uint8_t *) pOutCn + (frameCnt * bufParamsOut.dim_y * bufParamsOut.stride_y), pScratch);
                  AUDIOLIB_asm(" MARK 9");
                  TI_profile_stop();
               }
            }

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

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            sprintf(desc, "%s generated input | numSamples = %d, in/out channels = %d/%d", testPatternString,
                    currPrm.numSamples, currPrm.inChannels, currPrm.outChannels);

            //  write to CSV, must happen prior to write to screen because
            //  TI_profile_formula_add clears values in counters
            fprintf(fpOutputCSV, " %d, %d, %d, %d, %d, %d, %d, %d, %d, %ld, %ld, %f, %u\n", testNum,
                    currPrm.testPattern, AUDIOLIB_sizeof(currPrm.dataType) * 8, maxDelay, currPrm.numSamples,
                    currPrm.inChannels, currPrm.outChannels, currPrm.interleave, currPrm.mode, estCycles,
                    cycles[TI_PROFILE_KERNEL_OPT_WARM],
                    ((AUDIOLIB_F32) cycles[TI_PROFILE_KERNEL_OPT_WARM]) / ((AUDIOLIB_F32) estCycles), !currentTestFail);

            TI_profile_add_test(testNum++, currPrm.numSamples, archCycles, estCycles, currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | numSamples = %d, in/out channels = %d/%d",
                    testPatternString, currPrm.numSamples, currPrm.inChannels, currPrm.outChannels);
            TI_profile_skip_test(desc);

            TI_profile_clear_run_stats();
         } // end of memory allocation successful?

         /* Free buffers for each test vector */
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            TI_align_free(pOut);
            TI_align_free(pScratch);
            free(pOutCn);
            free(pDelayCn);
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

      TI_memError("AUDIOLIB_smoothedDelayMixer");

      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif

   {
      return AUDIOLIB_smoothedDelayMixer_d(&pProfile[0], 0);
   }
}

/* ------------------------------------------------------------------------------------------------
 * Coverage tests 2000-2005
 *
 * Every case runs with float and with double buffers. The valid configuration is 4 planar input and
 * 3 planar output channels of 16 samples, circular delay rows of RING_MIN_ELEMS samples and
 * maxDelay 16; each check changes one thing at a time from it.
 * ----------------------------------------------------------------------------------------------*/

#define COVERAGE_NUM_SAMPLES (16)
#define COVERAGE_IN_CHANNELS (4)
#define COVERAGE_OUT_CHANNELS (3)
#define COVERAGE_MAX_DELAY (16U)
#define COVERAGE_PATHS (COVERAGE_IN_CHANNELS * COVERAGE_OUT_CHANNELS)

typedef struct {
   AUDIOLIB_bufParams2D_t               in, delay, out;
   AUDIOLIB_smoothedDelayMixer_InitArgs init;
} coverageCfg_t;

/* Back to the valid configuration, so the checks merged into one case stay independent. */
static void coverageReset(coverageCfg_t *pCfg, uint32_t dataType)
{
   const uint32_t elemSize = AUDIOLIB_sizeof(dataType);

   pCfg->in.data_type = dataType;
   pCfg->in.dim_x     = COVERAGE_NUM_SAMPLES;
   pCfg->in.dim_y     = COVERAGE_IN_CHANNELS;
   pCfg->in.stride_y  = COVERAGE_NUM_SAMPLES * elemSize;

   pCfg->out        = pCfg->in;
   pCfg->out.dim_y  = COVERAGE_OUT_CHANNELS;

   pCfg->delay.data_type = dataType;
   pCfg->delay.dim_x     = AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS;
   pCfg->delay.dim_y     = COVERAGE_IN_CHANNELS;
   pCfg->delay.stride_y  = AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS * elemSize;

   pCfg->init.funcStyle    = AUDIOLIB_FUNCTION_NATC;
   pCfg->init.mode         = AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR;
   pCfg->init.interleave   = AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
   pCfg->init.samplingRate = 48000;
   pCfg->init.maxDelay     = COVERAGE_MAX_DELAY;
}

static AUDIOLIB_STATUS coverageCheck(AUDIOLIB_kernelHandle handle, coverageCfg_t *pCfg)
{
   return AUDIOLIB_smoothedDelayMixer_init_checkParams(handle, &pCfg->in, &pCfg->delay, &pCfg->out, &pCfg->init);
}

static AUDIOLIB_STATUS coverageInit(AUDIOLIB_kernelHandle handle, coverageCfg_t *pCfg)
{
   return AUDIOLIB_smoothedDelayMixer_init(handle, &pCfg->in, &pCfg->delay, &pCfg->out, &pCfg->init);
}

static void coveragePut(void *p, uint32_t dataType, int32_t idx, double v)
{
   if (dataType == AUDIOLIB_FLOAT32) {
      ((float *) p)[idx] = (float) v;
   }
   else {
      ((double *) p)[idx] = v;
   }
}

static double coverageGet(const void *p, uint32_t dataType, int32_t idx)
{
   return (dataType == AUDIOLIB_FLOAT32) ? (double) ((const float *) p)[idx] : ((const double *) p)[idx];
}

/* Runs frame number frame of 1 channel in, 1 channel out with the input ramp x[n] = n + 1 across frames;
   the output is left in pOut. */
static AUDIOLIB_STATUS coverageFrame(AUDIOLIB_kernelHandle handle, void *pIn, void *pDelay, void *pOut,
                                     uint32_t dataType, int32_t frame)
{
   int32_t n;

   for (n = 0; n < COVERAGE_NUM_SAMPLES; n++) {
      coveragePut(pIn, dataType, n, (double) (frame * COVERAGE_NUM_SAMPLES + n + 1));
   }
   return AUDIOLIB_smoothedDelayMixer_exec(handle, pIn, pDelay, pOut, NULL);
}

/* Runs frames 0 to numFrames - 1 of the ramp. */
static AUDIOLIB_STATUS coverageRun(AUDIOLIB_kernelHandle handle, void *pIn, void *pDelay, void *pOut, uint32_t dataType,
                                   int32_t numFrames)
{
   AUDIOLIB_STATUS status = AUDIOLIB_SUCCESS;
   int32_t         frame;

   for (frame = 0; (frame < numFrames) && (status == AUDIOLIB_SUCCESS); frame++) {
      status = coverageFrame(handle, pIn, pDelay, pOut, dataType, frame);
   }
   return status;
}

int coverage_test_main()
{
   int32_t testNum         = 2000;
   int32_t currentTestFail = 0;
   int     fail            = 0;

   AUDIOLIB_smoothedDelayMixer_InitArgs kerInitArgs;
   AUDIOLIB_smoothedDelayMixer_SetArgs  kerSetArgs, getArgs;

   int32_t               handleSize = AUDIOLIB_smoothedDelayMixer_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = malloc(handleSize);
   fail = fail || (handle == NULL);

   coverageCfg_t cfg, cfgTemp;
   uint32_t delays[COVERAGE_PATHS];
   float    gains[COVERAGE_PATHS];
   int32_t  k, dt, caseId, p, n;

   /* Sized for double; a circular row must be aligned to its ring (exec_checkParams checks it) */
   const uint32_t ringBytes = AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS * sizeof(double);
   void *pIn    = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_IN_CHANNELS * sizeof(double));
   void *pDelay = TI_memalign(ringBytes, ringBytes * COVERAGE_IN_CHANNELS);
   void *pOut   = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_OUT_CHANNELS * sizeof(double));

/* The condition is evaluated first, always: it often holds the init() / set() call under test. */
#define COVERAGE_EXPECT(cond)                                                                                          \
   do {                                                                                                                \
      const int coverageOk_ = (cond);                                                                                  \
      currentTestFail       = currentTestFail || !coverageOk_;                                                         \
   } while (0)
#define COVERAGE_EXPECT_STATUS(got, want) COVERAGE_EXPECT((got) == (want))
#define COVERAGE_RESET() (cfgTemp = cfg, kerInitArgs = cfg.init)

   for (caseId = 2000; (caseId <= 2005) && (handle != NULL); caseId++) {
      currentTestFail = 0;

      for (dt = 0; dt < 2; dt++) {
         const uint32_t dataType  = (dt == 0) ? AUDIOLIB_FLOAT32 : AUDIOLIB_FLOAT64;
         const uint32_t otherType = (dt == 0) ? AUDIOLIB_FLOAT64 : AUDIOLIB_FLOAT32;
         const uint32_t elemSize  = AUDIOLIB_sizeof(dataType);

         coverageReset(&cfg, dataType);
         COVERAGE_RESET();
         for (p = 0; p < COVERAGE_PATHS; p++) {
            delays[p] = 0U;
            gains[p]  = 0.0f;
         }
         kerSetArgs.delay              = delays;
         kerSetArgs.gain               = gains;
         kerSetArgs.smoothingTimeDelay = 1.0f;
         kerSetArgs.smoothingTimeGain  = 1.0f;

         switch (caseId) {
         case 2000:
            /* init_checkParams(): the valid configuration passes, linear and circular */
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            cfgTemp.init.mode    = AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR;
            cfgTemp.delay.stride_y = (COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES) * elemSize;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            /* each NULL argument -> NULL_POINTER */
            for (k = 0; k < 5; k++) {
               COVERAGE_EXPECT_STATUS(
                   AUDIOLIB_smoothedDelayMixer_init_checkParams((k == 0) ? NULL : handle, (k == 1) ? NULL : &cfg.in,
                                                                (k == 2) ? NULL : &cfg.delay,
                                                                (k == 3) ? NULL : &cfg.out,
                                                                (k == 4) ? NULL : &cfg.init),
                   AUDIOLIB_ERR_NULL_POINTER);
            }
            /* input neither FLOAT32 nor FLOAT64, output type != input type, delay type != output type */
            for (k = 0; k < 3; k++) {
               cfgTemp = cfg;
               if (k == 0) {
                  cfgTemp.in.data_type = cfgTemp.out.data_type = cfgTemp.delay.data_type = AUDIOLIB_INT32;
               }
               else if (k == 1) {
                  cfgTemp.out.data_type = otherType;
               }
               else {
                  cfgTemp.delay.data_type = AUDIOLIB_UINT32;
               }
               COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_TYPE);
            }
            break;

         case 2001:
            /* init_checkParams(): mode, interleave, samplingRate, maxDelay */
            cfgTemp.init.mode = 5U;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_NOT_IMPLEMENTED);
            cfgTemp = cfg;
            cfgTemp.init.interleave = 2U;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_VALUE);
            cfgTemp = cfg;
            cfgTemp.init.samplingRate = 0;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_VALUE);
            cfgTemp.init.samplingRate = -48000;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_VALUE);
            cfgTemp = cfg;
            cfgTemp.init.maxDelay = AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_DELAY + 1;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_VALUE);
            break;

         case 2002:
            /* init_checkParams(): channel counts, sample counts, delay buffer rows and strides */
            for (k = 0; k < 11; k++) {
               cfgTemp = cfg;
               switch (k) {
               case 0:
                  cfgTemp.in.dim_y = 0; /* no input channels */
                  break;
               case 1:
                  cfgTemp.in.dim_y = AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS + 1;
                  break;
               case 2:
                  cfgTemp.out.dim_y = 0; /* no output channels */
                  break;
               case 3:
                  cfgTemp.out.dim_y = AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS + 1;
                  break;
               case 4:
                  cfgTemp.in.dim_x = cfgTemp.out.dim_x = 0; /* no samples */
                  break;
               case 5:
                  cfgTemp.out.dim_x = COVERAGE_NUM_SAMPLES / 2; /* output and input sample counts differ */
                  break;
               case 6:
                  cfgTemp.delay.dim_y = COVERAGE_IN_CHANNELS - 1; /* fewer delay rows than input channels */
                  break;
               case 7:
                  cfgTemp.delay.stride_y = AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS * elemSize + 1U;
                  break;
               case 8:
                  cfgTemp.delay.stride_y = 3U * (AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS / 2) * elemSize; /* not 2^n */
                  break;
               case 9:
                  cfgTemp.delay.stride_y = (AUDIOLIB_SMOOTHEDDELAYMIXER_RING_MIN_ELEMS / 2) * elemSize; /* < min ring */
                  break;
               default:
                  cfgTemp.init.maxDelay = 200U; /* ring shorter than maxDelay + numSamples */
                  break;
               }
               COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_DIMENSION);
            }
            /* linear row shorter than maxDelay + numSamples */
            cfgTemp                = cfg;
            cfgTemp.init.mode      = AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR;
            cfgTemp.delay.stride_y = (COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES - 1U) * elemSize;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_DIMENSION);
            /* interleaved: channels are dim_x, samples dim_y; 5 input and 2 output channels pass */
            cfgTemp                 = cfg;
            cfgTemp.init.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
            cfgTemp.in.dim_x        = 5;
            cfgTemp.in.dim_y        = COVERAGE_NUM_SAMPLES;
            cfgTemp.out.dim_x       = 2;
            cfgTemp.out.dim_y       = COVERAGE_NUM_SAMPLES;
            cfgTemp.delay.dim_y     = 5;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            cfgTemp.out.dim_x = AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_OUT_CHANNELS + 1;
            COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_DIMENSION);
            break;

         case 2003:
            /* init(): NULL arguments, optimized style, bad type, too many channels */
            for (k = 0; k < 5; k++) {
               COVERAGE_EXPECT_STATUS(
                   AUDIOLIB_smoothedDelayMixer_init((k == 0) ? NULL : handle, (k == 1) ? NULL : &cfgTemp.in,
                                                    (k == 2) ? NULL : &cfgTemp.delay, (k == 3) ? NULL : &cfgTemp.out,
                                                    (k == 4) ? NULL : &cfgTemp.init),
                   AUDIOLIB_ERR_NULL_POINTER);
            }
            cfgTemp.init.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            cfgTemp = cfg;
            cfgTemp.in.data_type = cfgTemp.out.data_type = cfgTemp.delay.data_type = AUDIOLIB_INT32;
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_TYPE);
            cfgTemp = cfg;
            cfgTemp.in.dim_y = AUDIOLIB_SMOOTHEDDELAYMIXER_MAX_NUM_IN_CHANNELS + 1;
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_ERR_INVALID_DIMENSION);
            /* every mode and data format initialises; the natural C kernel needs no scratch */
            for (k = 0; k < 4; k++) {
               cfgTemp                 = cfg;
               cfgTemp.init.mode       = (k & 1) ? AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR : AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR;
               cfgTemp.init.interleave = (k & 2) ? AUDIOLIB_DATA_FORMAT_INTERLEAVED : AUDIOLIB_DATA_FORMAT_NON_INTERLEAVED;
               if (k & 2) {
                  cfgTemp.in.dim_x  = COVERAGE_IN_CHANNELS;
                  cfgTemp.in.dim_y  = COVERAGE_NUM_SAMPLES;
                  cfgTemp.out.dim_x = COVERAGE_OUT_CHANNELS;
                  cfgTemp.out.dim_y = COVERAGE_NUM_SAMPLES;
               }
               COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT(AUDIOLIB_smoothedDelayMixer_getScratchSize(handle) == 0);
            }
            COVERAGE_EXPECT(AUDIOLIB_smoothedDelayMixer_getScratchSize(NULL) == -1);
            /* A circular ring above 16 MB needs CBK0 + CBK1 in the SE template. Init only reads the
               buffer sizes, so no 32 MB buffer is allocated; planar and interleaved init both set it. */
            for (k = 0; k < 2; k++) {
               const int32_t ringBytesLarge = (int32_t) (1U << 25); /* 32 MB, a power of two */
               cfgTemp                      = cfg;
               cfgTemp.init.funcStyle       = AUDIOLIB_FUNCTION_OPTIMIZED;
               cfgTemp.delay.dim_x          = (uint32_t) ringBytesLarge / elemSize;
               cfgTemp.delay.stride_y       = ringBytesLarge;
               if (k == 1) {
                  cfgTemp.init.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
                  cfgTemp.in.dim_x        = COVERAGE_IN_CHANNELS;
                  cfgTemp.in.dim_y        = COVERAGE_NUM_SAMPLES;
                  cfgTemp.out.dim_x       = COVERAGE_OUT_CHANNELS;
                  cfgTemp.out.dim_y       = COVERAGE_NUM_SAMPLES;
               }
               COVERAGE_EXPECT_STATUS(coverageCheck(handle, &cfgTemp), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            }
            break;

         case 2004:
            /* set(): NULL arguments, invalid values, get() round trip */
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(NULL, &kerSetArgs), AUDIOLIB_ERR_NULL_POINTER);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, NULL), AUDIOLIB_ERR_NULL_POINTER);
            getArgs        = kerSetArgs;
            getArgs.delay  = NULL;
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &getArgs), AUDIOLIB_ERR_NULL_POINTER);
            getArgs        = kerSetArgs;
            getArgs.gain   = NULL;
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &getArgs), AUDIOLIB_ERR_NULL_POINTER);
            for (k = 0; k < 6; k++) {
               getArgs = kerSetArgs;
               if (k == 0) {
                  getArgs.smoothingTimeDelay = -1.0f;
               }
               else if (k == 1) {
                  getArgs.smoothingTimeDelay = NAN;
               }
               else if (k == 2) {
                  getArgs.smoothingTimeGain = -0.5f;
               }
               else if (k == 3) {
                  getArgs.smoothingTimeGain = INFINITY;
               }
               else if (k == 4) {
                  gains[COVERAGE_PATHS - 1] = NAN;
               }
               else {
                  gains[COVERAGE_PATHS - 1] = INFINITY;
               }
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &getArgs), AUDIOLIB_ERR_INVALID_VALUE);
               gains[COVERAGE_PATHS - 1] = 0.0f;
            }
            delays[COVERAGE_PATHS - 1] = COVERAGE_MAX_DELAY + 1U; /* last path, above maxDelay */
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_ERR_INVALID_VALUE);
            delays[COVERAGE_PATHS - 1] = COVERAGE_MAX_DELAY; /* exactly maxDelay is accepted */
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_get(handle, &getArgs), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT((getArgs.delay == delays) && (getArgs.gain == gains) &&
                            (getArgs.smoothingTimeDelay == 1.0f) && (getArgs.smoothingTimeGain == 1.0f));
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_get(NULL, &getArgs), AUDIOLIB_ERR_NULL_POINTER);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_get(handle, NULL), AUDIOLIB_ERR_NULL_POINTER);
            break;

         case 2005:
            /* exec_checkParams() */
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec_checkParams(handle, pIn, pDelay, pOut, NULL),
                                   AUDIOLIB_SUCCESS); /* the scratch may be NULL */
            for (k = 0; k < 4; k++) {
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec_checkParams(
                                          (k == 0) ? NULL : handle, (k == 1) ? NULL : pIn, (k == 2) ? NULL : pDelay,
                                          (k == 3) ? NULL : pOut, NULL),
                                      AUDIOLIB_ERR_NULL_POINTER);
            }
            /* circular ring not aligned to its size */
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec_checkParams(handle, pIn,
                                                                                (uint8_t *) pDelay + elemSize, pOut, NULL),
                                   AUDIOLIB_ERR_NOT_ALIGNED_PTRS_STRIDES);
            /* linear rows have no alignment requirement */
            cfgTemp.init.mode      = AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR;
            cfgTemp.delay.stride_y = (COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES) * elemSize;
            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec_checkParams(handle, pIn,
                                                                                (uint8_t *) pDelay + elemSize, pOut, NULL),
                                   AUDIOLIB_SUCCESS);
            break;

         default:
            break;
         }

      }

      fail = fail || currentTestFail;
      sprintf(desc, "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }

   /* ---- Behaviour 2006-2009: single path (4 in, 3 out use only path 0 live; others gain 0) ---- */
   for (caseId = 2006; (caseId <= 2009) && (handle != NULL); caseId++) {
      currentTestFail = 0;

      for (dt = 0; dt < 2; dt++) {
         const uint32_t dataType = (dt == 0) ? AUDIOLIB_FLOAT32 : AUDIOLIB_FLOAT64;
         const double   tol      = (dt == 0) ? 1.0e-5 : 1.0e-12; /* float one-pole settles ~1.4e-6 short of its target */

         for (k = 0; k < 2; k++) { /* delay mode: linear, circular */
            coverageReset(&cfg, dataType);
            cfg.init.mode = (k == 0) ? AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR : AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR;
            cfg.in.dim_y  = 1;
            cfg.out.dim_y = 1;
            cfg.delay.dim_y = 1;
            if (k == 0) {
               cfg.delay.stride_y = (COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES) * AUDIOLIB_sizeof(dataType);
            }
            memset(pDelay, 0, ringBytes * COVERAGE_IN_CHANNELS);

            delays[0] = 0U;
            gains[0]  = 1.0f;
            kerSetArgs.delay              = delays;
            kerSetArgs.gain               = gains;
            kerSetArgs.smoothingTimeDelay = 0.0f;
            kerSetArgs.smoothingTimeGain  = 0.0f;

            COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfg), AUDIOLIB_SUCCESS);
            COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);

            if (caseId == 2006) {
               /* Silent until set(): a fresh handle has gain 0 and delay 0 */
               COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfg), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(coverageRun(handle, pIn, pDelay, pOut, dataType, 1), AUDIOLIB_SUCCESS);
               for (n = 0; n < COVERAGE_NUM_SAMPLES; n++) {
                  COVERAGE_EXPECT(coverageGet(pOut, dataType, n) == 0.0);
               }
            }
            else if (caseId == 2007) {
               /* Smoothing 0: delay 5 and gain 0.5 apply from the first sample: y[n] = 0.5 * x[n - 5] */
               delays[0] = 5U;
               gains[0]  = 0.5f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(coverageRun(handle, pIn, pDelay, pOut, dataType, 2), AUDIOLIB_SUCCESS);
               for (n = 0; n < COVERAGE_NUM_SAMPLES; n++) {
                  /* second frame: x[n - 5] = 16 + n + 1 - 5 */
                  COVERAGE_EXPECT(fabs(coverageGet(pOut, dataType, n) - 0.5 * (double) (COVERAGE_NUM_SAMPLES + n - 4)) <
                                  tol * 64.0);
               }
            }
            else if (caseId == 2008) {
               /* Delay cross-fade, then a second target set() during the fade waits for it: after the
                  fades the output is the input delayed by the last target, 9 samples. */
               delays[0]                     = 4U;
               kerSetArgs.smoothingTimeDelay = 0.1f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(coverageRun(handle, pIn, pDelay, pOut, dataType, 1), AUDIOLIB_SUCCESS);
               delays[0] = 9U;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               for (n = 1; n < 40; n++) {
                  COVERAGE_EXPECT_STATUS(coverageFrame(handle, pIn, pDelay, pOut, dataType, n), AUDIOLIB_SUCCESS);
               }
               for (p = 0; p < COVERAGE_NUM_SAMPLES; p++) {
                  COVERAGE_EXPECT(fabs(coverageGet(pOut, dataType, p) -
                                       (double) (39 * COVERAGE_NUM_SAMPLES + p + 1 - 9)) < tol * 1024.0);
               }
            }
            else {
               /* Gain smoothing: constant input 1, gain 0 -> 1, 1 ms: y[0] = k = 1 - exp(-1 / (fs * tau)),
                  and the gain has reached the target after 100 frames. */
               gains[0]                     = 0.0f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               gains[0]                     = 1.0f;
               kerSetArgs.smoothingTimeGain = 1.0f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               for (n = 0; n < 100; n++) {
                  int32_t i;
                  for (i = 0; i < COVERAGE_NUM_SAMPLES; i++) {
                     coveragePut(pIn, dataType, i, 1.0);
                  }
                  COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec(handle, pIn, pDelay, pOut, NULL),
                                         AUDIOLIB_SUCCESS);
                  if (n == 0) {
                     const double expect = 1.0 - exp(-1.0 / (48000.0 * 1.0 / 1000.0));
                     COVERAGE_EXPECT(fabs(coverageGet(pOut, dataType, 0) - expect) < tol);
                  }
               }
               COVERAGE_EXPECT(fabs(coverageGet(pOut, dataType, COVERAGE_NUM_SAMPLES - 1) - 1.0) < tol);
            }
         }
      }

      fail = fail || currentTestFail;
      sprintf(desc, "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }

   /* ---- 2010 planar, 2011 interleaved: optimized kernel against natural C, frame by frame, 4 in and 3 out.
      A delay fade and a gain ramp start, then a second delay target is set while the fade runs, so the fade
      end chains into the pending fade. ---- */
   {
      AUDIOLIB_kernelHandle handleCn = malloc(handleSize);
      void                 *pDelayCn = TI_memalign(ringBytes, ringBytes * COVERAGE_IN_CHANNELS);
      void *pOutCn = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, COVERAGE_NUM_SAMPLES * COVERAGE_OUT_CHANNELS * sizeof(double));

      fail = fail || (handleCn == NULL);
      for (caseId = 2010; (caseId <= 2011) && (handle != NULL) && (handleCn != NULL); caseId++) {
         const bool interleaved = (caseId == 2011);
         currentTestFail        = 0;

         for (dt = 0; dt < 2; dt++) {
            const uint32_t dataType = (dt == 0) ? AUDIOLIB_FLOAT32 : AUDIOLIB_FLOAT64;
            const uint32_t elemSize = AUDIOLIB_sizeof(dataType);
            const double   tol      = (dt == 0) ? 1.0e-4 : 1.0e-10; /* the inputs stay within +-1.3 */

            for (k = 0; k < 2; k++) { /* delay mode: linear, circular */
               void   *pScratch = NULL;
               int32_t frame, c;

               coverageReset(&cfg, dataType);
               cfg.init.mode = (k == 0) ? AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_LINEAR : AUDIOLIB_SMOOTHEDDELAYMIXER_MODE_CIRCULAR;
               if (k == 0) {
                  cfg.delay.dim_x    = COVERAGE_MAX_DELAY + COVERAGE_NUM_SAMPLES;
                  cfg.delay.stride_y = cfg.delay.dim_x * elemSize;
               }
               if (interleaved) {
                  cfg.init.interleave = AUDIOLIB_DATA_FORMAT_INTERLEAVED;
                  cfg.in.dim_x        = COVERAGE_IN_CHANNELS;
                  cfg.in.dim_y        = COVERAGE_NUM_SAMPLES;
                  cfg.in.stride_y     = COVERAGE_IN_CHANNELS * elemSize;
                  cfg.out.dim_x       = COVERAGE_OUT_CHANNELS;
                  cfg.out.dim_y       = COVERAGE_NUM_SAMPLES;
                  cfg.out.stride_y    = COVERAGE_OUT_CHANNELS * elemSize;
               }
               memset(pDelay, 0, ringBytes * COVERAGE_IN_CHANNELS);
               memset(pDelayCn, 0, ringBytes * COVERAGE_IN_CHANNELS);

               COVERAGE_EXPECT_STATUS(coverageInit(handleCn, &cfg), AUDIOLIB_SUCCESS);
               cfgTemp                = cfg;
               cfgTemp.init.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
               COVERAGE_EXPECT_STATUS(coverageInit(handle, &cfgTemp), AUDIOLIB_SUCCESS);
               if (AUDIOLIB_smoothedDelayMixer_getScratchSize(handle) > 0) {
                  pScratch = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, AUDIOLIB_smoothedDelayMixer_getScratchSize(handle));
               }

               /* Every path live at once, then a delay fade and a gain ramp start together */
               for (p = 0; p < COVERAGE_PATHS; p++) {
                  delays[p] = 0U;
                  gains[p]  = 0.25f + (0.05f * (float) (p % 5));
               }
               kerSetArgs.delay              = delays;
               kerSetArgs.gain               = gains;
               kerSetArgs.smoothingTimeDelay = 0.0f;
               kerSetArgs.smoothingTimeGain  = 0.0f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handleCn, &kerSetArgs), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
               for (p = 0; p < COVERAGE_PATHS; p++) {
                  delays[p] = (uint32_t) ((p * 5) % (int32_t) (COVERAGE_MAX_DELAY + 1U));
                  gains[p]  = 0.6f - (0.04f * (float) p);
               }
               kerSetArgs.smoothingTimeDelay = 0.1f;
               kerSetArgs.smoothingTimeGain  = 0.2f;
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handleCn, &kerSetArgs), AUDIOLIB_SUCCESS);
               COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);

               for (frame = 0; frame < 40; frame++) {
                  /* A 0.1 ms fade lasts a few 16-sample frames, so frame 1 is still inside it */
                  if (frame == 1) {
                     for (p = 0; p < COVERAGE_PATHS; p++) {
                        delays[p] = (uint32_t) (((p * 7) + 3) % (int32_t) (COVERAGE_MAX_DELAY + 1U));
                     }
                     COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handleCn, &kerSetArgs), AUDIOLIB_SUCCESS);
                     COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_set(handle, &kerSetArgs), AUDIOLIB_SUCCESS);
                  }
                  for (n = 0; n < COVERAGE_NUM_SAMPLES; n++) {
                     for (c = 0; c < COVERAGE_IN_CHANNELS; c++) {
                        const int32_t idx = interleaved ? ((n * COVERAGE_IN_CHANNELS) + c) : ((c * COVERAGE_NUM_SAMPLES) + n);
                        const double  x =
                            ((double) ((((frame * COVERAGE_NUM_SAMPLES) + n) % 37) - 18) / 18.0) + (0.1 * (double) c);
                        coveragePut(pIn, dataType, idx, x);
                     }
                  }
                  COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec(handleCn, pIn, pDelayCn, pOutCn, NULL),
                                         AUDIOLIB_SUCCESS);
                  COVERAGE_EXPECT_STATUS(AUDIOLIB_smoothedDelayMixer_exec(handle, pIn, pDelay, pOut, pScratch),
                                         AUDIOLIB_SUCCESS);
                  for (n = 0; n < (COVERAGE_NUM_SAMPLES * COVERAGE_OUT_CHANNELS); n++) {
                     COVERAGE_EXPECT(fabs(coverageGet(pOut, dataType, n) - coverageGet(pOutCn, dataType, n)) < tol);
                  }
               }

               if (pScratch != NULL) {
                  TI_align_free(pScratch);
               }
            }
         }

         fail = fail || currentTestFail;
         sprintf(desc, "COVERAGE TEST");
         TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
      }

      TI_align_free(pDelayCn);
      TI_align_free(pOutCn);
      free(handleCn);
   }
#undef COVERAGE_RESET
#undef COVERAGE_EXPECT
#undef COVERAGE_EXPECT_STATUS

   TI_align_free(pIn);
   TI_align_free(pDelay);
   TI_align_free(pOut);
   free(handle);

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
#endif

   return test_fail || cov_fail;
}
#endif
