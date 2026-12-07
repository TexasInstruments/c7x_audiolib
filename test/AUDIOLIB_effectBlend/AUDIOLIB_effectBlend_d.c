// Copyright (C) 2026 Texas Instruments Incorporated
//
// SPDX-License-Identifier: Apache-2.0

// include AUDIOLIB
#include <audiolib.h>
#include <stddef.h>
// include test infrastructure provided by AUDIOLIB
#include "../common/AUDIOLIB_test.h"

// include test data for this kernel
#include "AUDIOLIB_effectBlend_idat.h"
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

/* Start the gains at startMix (smoothingTime 0), then apply the test mix. */
static AUDIOLIB_STATUS AUDIOLIB_effectBlend_setStartAndTarget(AUDIOLIB_kernelHandle               handle,
                                                              float                               startMix,
                                                              const AUDIOLIB_effectBlend_SetArgs *pKerSetArgs)
{
   AUDIOLIB_effectBlend_SetArgs startArgs = *pKerSetArgs;
   AUDIOLIB_STATUS              status;

   startArgs.mix           = startMix;
   startArgs.smoothingTime = 0.0f;

   status = AUDIOLIB_effectBlend_set(handle, &startArgs);
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_effectBlend_set(handle, pKerSetArgs);
   }
   else {
      /* Nothing to do here */
   }
   return status;
}

/* Address of frame `frame` inside a static array of packed frames, or NULL when there is none. */
static void *AUDIOLIB_effectBlend_staticFrame(void *pStatic, int32_t frame, uint32_t frameBytes)
{
   void *pFrame = NULL;

   if (pStatic != NULL) {
      pFrame = (void *) ((int8_t *) pStatic + (frame * frameBytes));
   }
   else {
      /* Nothing to do here */
   }
   return pFrame;
}

int AUDIOLIB_effectBlend_d(uint32_t *pProfile, uint8_t LevelOfFeedback)
{
   AUDIOLIB_DEBUGPRINTFN(0, "%s\n", "Entering function");

   int32_t                tpi;
   int32_t                currentTestFail;
   int32_t                fail = 0;
   uint32_t               repCount;
   uint32_t               numReps;
   AUDIOLIB_bufParams2D_t bufParamsDry;
   AUDIOLIB_bufParams2D_t bufParamsWet;
   AUDIOLIB_bufParams2D_t bufParamsOut;
   uint32_t               testNum;
   uint32_t               comparisonDone = 0;

   AUDIOLIB_effectBlend_testParams_t *prm;
   AUDIOLIB_effectBlend_testParams_t  currPrm;
   AUDIOLIB_effectBlend_getTestParams(&prm, &test_cases);

   AUDIOLIB_effectBlend_InitArgs kerInitArgs;
   AUDIOLIB_effectBlend_SetArgs  kerSetArgs;

   kerInitArgs.funcStyle            = AUDIOLIB_FUNCTION_OPTIMIZED;
   int32_t               handleSize = AUDIOLIB_effectBlend_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, handleSize);
   memset(handle, 0, handleSize);

   TI_profile_init("AUDIOLIB_effectBlend");
   // file IO for EVM benchmarking
   FILE *fpOutputCSV = fopen("AUDIOLIB_effectBlend.csv", "w+");
   fprintf(fpOutputCSV, "Test ID,Bit Width,inSamples,inChannels,frames,isInterleaved,startMix,mix,mixType,"
                        "smoothingTime,sampling rate,EST cycles,EVM cycles,Pass/Fail\n");

   for (tpi = 0; tpi < test_cases; tpi++) {
      uint64_t archCycles = 0, estCycles = 0;
      numReps                   = prm[tpi].numReps;
      testNum                   = prm[tpi].testID;
      currPrm                   = prm[tpi];
      kerSetArgs.mix            = currPrm.mix;
      kerSetArgs.mixType        = currPrm.mixType;
      kerSetArgs.smoothingTime  = currPrm.smoothingTime;
      kerInitArgs.samplingRate  = (float) currPrm.samplingRate;
      kerInitArgs.isInterleaved = currPrm.isInterleaved;

      int32_t numExecReps = currPrm.frames;

      for (repCount = 0; repCount < numReps; repCount++) {
         AUDIOLIB_DEBUGPRINTFN(0, "Current TestID: %d Current Repetition: %d\n", currPrm.testID, repCount + 1);

         AUDIOLIB_STATUS status_init       = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_opt        = AUDIOLIB_SUCCESS;
         AUDIOLIB_STATUS status_nat        = AUDIOLIB_SUCCESS;
         int32_t         status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
         int32_t         status_ref_vs_opt = TI_TEST_KERNEL_FAIL;

         currentTestFail = 0;

         /* Planar: rows = channels, columns = samples. Interleaved: rows = samples, columns = channels. */
         bufParamsDry.data_type = currPrm.sampleDataType;
         bufParamsDry.dim_x     = (currPrm.isInterleaved != 0U) ? currPrm.numChannels : currPrm.numSamples;
         bufParamsDry.dim_y     = (currPrm.isInterleaved != 0U) ? currPrm.numSamples : currPrm.numChannels;
         bufParamsDry.stride_y  = currPrm.strideIn;
         bufParamsWet           = bufParamsDry;
         bufParamsOut           = bufParamsDry;
         bufParamsOut.stride_y  = currPrm.strideOut;

         // Here, stride is in bytes
         uint32_t inFrameBytes     = bufParamsDry.dim_y * bufParamsDry.stride_y;
         uint32_t outFrameBytes    = bufParamsOut.dim_y * bufParamsOut.stride_y;
         uint32_t staticFrameBytes = currPrm.numSamples * currPrm.numChannels * AUDIOLIB_sizeof(currPrm.sampleDataType);

         void *pDry = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inFrameBytes * numExecReps);
         void *pWet = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, inFrameBytes * numExecReps);

         void *pOut, *pOutCn;
         if (currPrm.outputDataLocation == AUDIOLIB_TEST_OUTPUT_HEAP) {
            pOut   = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outFrameBytes * numExecReps);
            pOutCn = (void *) malloc(outFrameBytes * numExecReps);
         }
         else {
#if defined(__C7504__) || defined(__C7524__)
            pOut = (void *) TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, outFrameBytes * numExecReps);
#else
            pOut = (void *) msmcBuffer;
#endif
            pOutCn = (void *) ddrBuffer;
         }

         AUDIOLIB_DEBUGPRINTFN(0, "pDry: %p pWet: %p pOut: %p pOutCn: %p\n", pDry, pWet, pOut, pOutCn);

         /* Only run the test if the buffer allocations fit in the heap */
         if (pDry && pWet && pOut && pOutCn) {
            int32_t frame = 0;
            int32_t k;

            // Fill input buffers frame by frame
            for (frame = 0; frame < numExecReps; frame++) {
               TI_fillBuffer_float(prm[tpi].testPattern, 0, (void *) ((int8_t *) pDry + (frame * inFrameBytes)),
                                   AUDIOLIB_effectBlend_staticFrame(prm[tpi].staticDry, frame, staticFrameBytes),
                                   bufParamsDry.dim_x, bufParamsDry.dim_y, bufParamsDry.stride_y,
                                   AUDIOLIB_sizeof(currPrm.sampleDataType), testPatternString);
               TI_fillBuffer_float(prm[tpi].testPattern, 0, (void *) ((int8_t *) pWet + (frame * inFrameBytes)),
                                   AUDIOLIB_effectBlend_staticFrame(prm[tpi].staticWet, frame, staticFrameBytes),
                                   bufParamsWet.dim_x, bufParamsWet.dim_y, bufParamsWet.stride_y,
                                   AUDIOLIB_sizeof(currPrm.sampleDataType), testPatternString);
            }

            status_init = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParamsDry, &bufParamsWet, &bufParamsOut,
                                                                &kerInitArgs);

            if (status_init == AUDIOLIB_SUCCESS) {
               TI_profile_start(TI_PROFILE_KERNEL_INIT);
               AUDIOLIB_asm(" MARK 0");
               kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_OPTIMIZED;
               status_init =
                   AUDIOLIB_effectBlend_init(handle, &bufParamsDry, &bufParamsWet, &bufParamsOut, &kerInitArgs);
               AUDIOLIB_asm(" MARK 1");
               TI_profile_stop();
            }
            if (status_init == AUDIOLIB_SUCCESS) {
               status_init = AUDIOLIB_effectBlend_setStartAndTarget(handle, currPrm.startMix, &kerSetArgs);
            }

            status_opt = AUDIOLIB_effectBlend_exec_checkParams(handle, pDry, pWet, pOut);

            if ((status_init == AUDIOLIB_SUCCESS) && (status_opt == AUDIOLIB_SUCCESS)) {
               TI_profile_start(TI_PROFILE_KERNEL_OPT);
               AUDIOLIB_asm(" MARK 2");
               status_opt = AUDIOLIB_effectBlend_exec(handle, pDry, pWet, pOut);
               AUDIOLIB_asm(" MARK 3");
               TI_profile_stop();

               /* Call the kernel repeatedly to train the branch predictor */
               for (k = 1; k < (numExecReps - 1); k++) {
                  TI_profile_clear_cycle_count_single(TI_PROFILE_KERNEL_OPT_WARM);
                  TI_profile_start(TI_PROFILE_KERNEL_OPT_WARM);
                  status_opt = AUDIOLIB_effectBlend_exec(handle, (void *) ((int8_t *) pDry + k * inFrameBytes),
                                                         (void *) ((int8_t *) pWet + k * inFrameBytes),
                                                         (void *) ((int8_t *) pOut + k * outFrameBytes));
                  TI_profile_stop();
               }

               if (numExecReps != 1) {
                  TI_profile_start(TI_PROFILE_KERNEL_OPT_WARMWRB);
                  status_opt =
                      AUDIOLIB_effectBlend_exec(handle, (void *) ((int8_t *) pDry + (numExecReps - 1) * inFrameBytes),
                                                (void *) ((int8_t *) pWet + (numExecReps - 1) * inFrameBytes),
                                                (void *) ((int8_t *) pOut + (numExecReps - 1) * outFrameBytes));
                  TI_profile_stop();
               }
            }

            int16_t outSum    = 0;
            int8_t *pOutTempL = (int8_t *) pOut;
            size_t  j         = 0;
            for (j = 0; j < outFrameBytes; j++) {
               outSum += *pOutTempL;
               pOutTempL++;
            }
            volatileSum = outSum;

            // initialize the kernel to use the natural C variant
            kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
            AUDIOLIB_effectBlend_init(handle, &bufParamsDry, &bufParamsWet, &bufParamsOut, &kerInitArgs);
            status_nat = AUDIOLIB_effectBlend_setStartAndTarget(handle, currPrm.startMix, &kerSetArgs);

            TI_profile_start(TI_PROFILE_KERNEL_CN);
            for (k = 0; (k < numExecReps) && (status_nat == AUDIOLIB_SUCCESS); k++) {
               status_nat = AUDIOLIB_effectBlend_exec(handle, (void *) ((int8_t *) pDry + k * inFrameBytes),
                                                      (void *) ((int8_t *) pWet + k * inFrameBytes),
                                                      (void *) ((int8_t *) pOutCn + k * outFrameBytes));
            }
            AUDIOLIB_asm(" MARK 9");
            TI_profile_stop();

            // Compare optimized vs. natural C, frame by frame
            status_nat_vs_opt = TI_TEST_KERNEL_PASS;
            for (frame = 0; frame < numExecReps; frame++) {
               if (TI_compare_mem_2D_float((void *) ((int8_t *) pOut + frame * outFrameBytes),
                                           (void *) ((int8_t *) pOutCn + frame * outFrameBytes), 0.001,
                                           (double) powf(2, -10), bufParamsOut.dim_x, bufParamsOut.dim_y,
                                           bufParamsOut.stride_y,
                                           AUDIOLIB_sizeof(currPrm.sampleDataType)) == TI_TEST_KERNEL_FAIL) {
                  status_nat_vs_opt = TI_TEST_KERNEL_FAIL;
               }
            }
            comparisonDone = 1;

            // Compare optimized vs. the Python reference, frame by frame
            if (currPrm.staticOut != NULL) {
               status_ref_vs_opt = TI_TEST_KERNEL_PASS;
               for (frame = 0; frame < numExecReps; frame++) {
                  if (TI_compare_mem_2DDualStride_float(
                          (void *) ((int8_t *) pOut + frame * outFrameBytes),
                          AUDIOLIB_effectBlend_staticFrame(currPrm.staticOut, frame, staticFrameBytes), 0.001,
                          (double) powf(2, -10), bufParamsOut.dim_x, bufParamsOut.dim_y, bufParamsOut.stride_y,
                          bufParamsOut.dim_x * AUDIOLIB_sizeof(currPrm.sampleDataType),
                          AUDIOLIB_sizeof(currPrm.sampleDataType)) == TI_TEST_KERNEL_FAIL) {
                     status_ref_vs_opt = TI_TEST_KERNEL_FAIL;
                  }
               }
            }
            else {
               /* Set to pass since it wasn't supposed to run. */
               status_ref_vs_opt = TI_TEST_KERNEL_PASS;
            }

            AUDIOLIB_DEBUGPRINTFN(0, "status_init %d status_opt %d status_nat %d nat_vs_opt %d ref_vs_opt %d\n",
                                  status_init, status_opt, status_nat, status_nat_vs_opt, status_ref_vs_opt);

            /* Set the 'fail' flag based on test vector comparison results */
            currentTestFail =
                ((status_nat_vs_opt == TI_TEST_KERNEL_FAIL) || (status_ref_vs_opt == TI_TEST_KERNEL_FAIL) ||
                 (status_init != AUDIOLIB_SUCCESS) || (status_opt != AUDIOLIB_SUCCESS) ||
                 (status_nat != AUDIOLIB_SUCCESS) || (comparisonDone == 0))
                    ? 1
                    : 0;

            fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

            pProfile[3 * tpi]     = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT);
            pProfile[3 * tpi + 1] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARM);
            pProfile[3 * tpi + 2] = (int32_t) TI_profile_get_cycles(TI_PROFILE_KERNEL_OPT_WARMWRB);

            AUDIOLIB_effectBlend_get(handle, &kerSetArgs);
            sprintf(desc,
                    "%s generated input | inSamples = %d, inChannels = %d, isInterleaved = %d, startMix = %0.3f, "
                    "mix = %0.3f, mixType = %d, smoothingTime = %0.3f ms, dataType = %d",
                    testPatternString, currPrm.numSamples, currPrm.numChannels, currPrm.isInterleaved,
                    (double) currPrm.startMix, (double) kerSetArgs.mix, kerSetArgs.mixType,
                    (double) kerSetArgs.smoothingTime, currPrm.sampleDataType);

            AUDIOLIB_effectBlend_perfEst(handle, &archCycles, &estCycles);

            // write to CSV, must happen prior to write to screen because
            // TI_profile_formula_add clears values in counters
            fprintf(fpOutputCSV, "%d,%d,%d,%d,%d,%u,%f,%f,%u,%f,%d,%lld,%d,%d\n", currPrm.testID,
                    AUDIOLIB_sizeof(currPrm.sampleDataType) * 8, currPrm.numSamples, currPrm.numChannels,
                    currPrm.frames, currPrm.isInterleaved, (double) currPrm.startMix, (double) currPrm.mix,
                    currPrm.mixType, (double) currPrm.smoothingTime, currPrm.samplingRate, (long long) estCycles,
                    pProfile[3 * tpi + 1], // EVM cycles (warm cycles)
                    !currentTestFail);

            TI_profile_add_test(testNum++, currPrm.numSamples * currPrm.numChannels, archCycles, estCycles,
                                currentTestFail, desc);
         }
         else {
            sprintf(desc, "%s data does not fit in memory | inSamples = %d, inChannels = %d", testPatternString,
                    currPrm.numSamples, currPrm.numChannels);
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
         TI_align_free(pWet);
         TI_align_free(pDry);

      } // end repetitions
   } // end idat test cases

   TI_align_free(handle);
   /* Close results CSV */
   fclose(fpOutputCSV);
   return fail;
}

int test_main(uint32_t *pProfile)
{
#if !defined(_HOST_BUILD)
   if (TI_cache_init()) {
      TI_memError("AUDIOLIB_effectBlend");
      return 1;
   }
   else
#else
   printf("_HOST_BUILD is defined.\n");
#endif
   {
      return AUDIOLIB_effectBlend_d(&pProfile[0], 0);
   }
}

/* Geometry of the behaviour tests (coverage cases 1011-1016). */
#define AUDIOLIB_EFFECTBLEND_TEST_SAMPLES (16U)
#define AUDIOLIB_EFFECTBLEND_TEST_CHANNELS (4U)

/* One-pole coefficient for smoothingTime (ms) at 48 kHz, as AUDIOLIB_effectBlend_set computes it. */
static float AUDIOLIB_effectBlend_testAlpha(float smoothingTime)
{
   float alpha = 0.0f;

   if (smoothingTime > 0.0f) {
      alpha = (float) exp(-1.0 / (48000.0 * ((double) smoothingTime / 1000.0)));
   }
   else {
      /* Nothing to do here */
   }
   return alpha;
}

/* Checks one frame against the per-sample gain recursion and advances the model gains.
   Returns 1 if any output differs from dry * gDry + wet * gWet by more than 1e-5. */
static int32_t AUDIOLIB_effectBlend_checkFrame(const float *pDry,
                                               const float *pWet,
                                               const float *pOut,
                                               uint8_t      isInterleaved,
                                               float        alpha,
                                               float        targetDry,
                                               float        targetWet,
                                               float       *pGainDry,
                                               float       *pGainWet)
{
   int32_t  mismatch = 0;
   float    gainDry  = *pGainDry;
   float    gainWet  = *pGainWet;
   uint32_t n, c;

   for (n = 0; n < AUDIOLIB_EFFECTBLEND_TEST_SAMPLES; n++) {
      gainDry = (alpha * gainDry) + ((1.0f - alpha) * targetDry);
      gainWet = (alpha * gainWet) + ((1.0f - alpha) * targetWet);
      for (c = 0; c < AUDIOLIB_EFFECTBLEND_TEST_CHANNELS; c++) {
         const uint32_t idx      = (isInterleaved != 0U) ? ((n * AUDIOLIB_EFFECTBLEND_TEST_CHANNELS) + c)
                                                         : ((c * AUDIOLIB_EFFECTBLEND_TEST_SAMPLES) + n);
         const float    expected = (pDry[idx] * gainDry) + (pWet[idx] * gainWet);
         if (fabsf(expected - pOut[idx]) > 1e-5f) {
            mismatch = 1;
         }
      }
   }
   *pGainDry = gainDry;
   *pGainWet = gainWet;
   return mismatch;
}

/* Ramps from all dry toward all wet, then retargets mid-ramp to a constant-energy mix with a
   different smoothing time: the gains must continue from their running values without a jump. */
static int32_t AUDIOLIB_effectBlend_testRetarget(AUDIOLIB_kernelHandle handle,
                                                 uint8_t               isInterleaved,
                                                 float                *pDry,
                                                 float                *pWet,
                                                 float                *pOut)
{
   AUDIOLIB_effectBlend_InitArgs initArgs;
   AUDIOLIB_effectBlend_SetArgs  setArgs;
   AUDIOLIB_bufParams2D_t        bufParams;
   AUDIOLIB_STATUS               status;
   int32_t                       mismatch = 0;
   float                         gainDry  = 1.0f;
   float                         gainWet  = 0.0f;

   initArgs.funcStyle     = AUDIOLIB_FUNCTION_NATC;
   initArgs.samplingRate  = 48000.0f;
   initArgs.isInterleaved = isInterleaved;

   bufParams.data_type = AUDIOLIB_FLOAT32;
   bufParams.dim_x     = (isInterleaved != 0U) ? AUDIOLIB_EFFECTBLEND_TEST_CHANNELS : AUDIOLIB_EFFECTBLEND_TEST_SAMPLES;
   bufParams.dim_y     = (isInterleaved != 0U) ? AUDIOLIB_EFFECTBLEND_TEST_SAMPLES : AUDIOLIB_EFFECTBLEND_TEST_CHANNELS;
   bufParams.stride_y  = bufParams.dim_x * AUDIOLIB_sizeof(bufParams.data_type);

   status = AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, &bufParams, &initArgs);

   /* Frame 1: tau = 1 ms (48 samples), so a 16-sample frame ends mid-ramp. */
   setArgs.mix           = 1.0f;
   setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE;
   setArgs.smoothingTime = 1.0f;
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_effectBlend_set(handle, &setArgs);
   }
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_effectBlend_exec(handle, pDry, pWet, pOut);
   }
   mismatch |= AUDIOLIB_effectBlend_checkFrame(pDry, pWet, pOut, isInterleaved,
                                               AUDIOLIB_effectBlend_testAlpha(setArgs.smoothingTime), 0.0f, 1.0f,
                                               &gainDry, &gainWet);
   /* The frame must really have ended mid-ramp, or the retarget below proves nothing. */
   if ((gainWet < 0.1f) || (gainWet > 0.9f)) {
      mismatch = 1;
   }

   /* Frame 2: new target and smoothing time while ramping. */
   setArgs.mix           = 0.25f;
   setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY;
   setArgs.smoothingTime = 0.5f;
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_effectBlend_set(handle, &setArgs);
   }
   if (status == AUDIOLIB_SUCCESS) {
      status = AUDIOLIB_effectBlend_exec(handle, pDry, pWet, pOut);
   }
   mismatch |= AUDIOLIB_effectBlend_checkFrame(pDry, pWet, pOut, isInterleaved,
                                               AUDIOLIB_effectBlend_testAlpha(setArgs.smoothingTime),
                                               (float) sqrt(1.0 - 0.25), (float) sqrt(0.25), &gainDry, &gainWet);

   return ((mismatch != 0) || (status != AUDIOLIB_SUCCESS)) ? 1 : 0;
}

int coverage_test_main()
{
   int32_t                       testNum         = 1000;
   int32_t                       currentTestFail = 0;
   AUDIOLIB_effectBlend_InitArgs kerInitArgs;

   kerInitArgs.funcStyle     = AUDIOLIB_FUNCTION_OPTIMIZED;
   kerInitArgs.samplingRate  = 48000.0f;
   kerInitArgs.isInterleaved = 0;

   int32_t               handleSize = AUDIOLIB_effectBlend_getHandleSize(&kerInitArgs);
   AUDIOLIB_kernelHandle handle     = TI_memalign(AUDIOLIB_L2DATA_ALIGNMENT, handleSize);

   AUDIOLIB_STATUS status_a;
   AUDIOLIB_STATUS status_b;
   AUDIOLIB_STATUS status_c;

   AUDIOLIB_effectBlend_SetArgs setArgs;
   AUDIOLIB_bufParams2D_t       bufParams, bufParamsTemp;

   int   fail = 0;
   void *pDry, *pWet, *pOut;

   bufParams.data_type = AUDIOLIB_FLOAT32;
   bufParams.dim_x     = 16;
   bufParams.dim_y     = 4;
   bufParams.stride_y  = bufParams.dim_x * AUDIOLIB_sizeof(bufParams.data_type);

   uint32_t bufSize = bufParams.stride_y * bufParams.dim_y;

   pDry = (void *) malloc(bufSize);
   pWet = (void *) malloc(bufSize);
   pOut = (void *) malloc(bufSize);
   {
      uint32_t i;
      for (i = 0; i < (AUDIOLIB_EFFECTBLEND_TEST_SAMPLES * AUDIOLIB_EFFECTBLEND_TEST_CHANNELS); i++) {
         ((float *) pDry)[i] = 1.0f + (0.01f * (float) i);
         ((float *) pWet)[i] = -2.0f + (0.03f * (float) i);
      }
   }
   AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);

   while (testNum <= 1016) {

      switch (testNum) {
      case 1000:
         /* init_checkParams(): NULL handle, NULL dry descriptor, NULL init args. */
         status_a = AUDIOLIB_effectBlend_init_checkParams(NULL, &bufParams, &bufParams, &bufParams, &kerInitArgs);
         status_b = AUDIOLIB_effectBlend_init_checkParams(handle, NULL, &bufParams, &bufParams, &kerInitArgs);
         status_c = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParams, NULL);
         currentTestFail = ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER) ||
                            (status_c != AUDIOLIB_ERR_NULL_POINTER));
         break;

      case 1001:
         /* init_checkParams(): NULL wet descriptor, NULL output descriptor. */
         status_a        = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, NULL, &bufParams, &kerInitArgs);
         status_b        = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, NULL, &kerInitArgs);
         currentTestFail = ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER));
         break;

      case 1002:
         /* init_checkParams(): unsupported data type (int32), wet type differs from dry. */
         bufParamsTemp           = bufParams;
         bufParamsTemp.data_type = AUDIOLIB_INT32;
         status_a      = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParamsTemp, &bufParamsTemp, &bufParamsTemp,
                                                               &kerInitArgs);
         bufParamsTemp = bufParams;
         bufParamsTemp.data_type = AUDIOLIB_FLOAT64;
         bufParamsTemp.stride_y  = bufParamsTemp.dim_x * AUDIOLIB_sizeof(bufParamsTemp.data_type);
         status_b = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParamsTemp, &bufParams, &kerInitArgs);
         currentTestFail = ((status_a != AUDIOLIB_ERR_INVALID_TYPE) || (status_b != AUDIOLIB_ERR_INVALID_TYPE));
         break;

      case 1003:
         /* init_checkParams(): zero sampling rate, out-of-range isInterleaved. */
         kerInitArgs.samplingRate = 0.0f;
         status_a = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);
         kerInitArgs.samplingRate  = 48000.0f;
         kerInitArgs.isInterleaved = 2;
         status_b = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);
         kerInitArgs.isInterleaved = 0;
         currentTestFail = ((status_a != AUDIOLIB_ERR_INVALID_VALUE) || (status_b != AUDIOLIB_ERR_INVALID_VALUE));
         break;

      case 1004:
         /* init_checkParams(): zero width, zero height, dry stride shorter than one row. */
         bufParamsTemp       = bufParams;
         bufParamsTemp.dim_x = 0;
         status_a      = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParamsTemp, &bufParamsTemp, &bufParamsTemp,
                                                               &kerInitArgs);
         bufParamsTemp       = bufParams;
         bufParamsTemp.dim_y = 0;
         status_c      = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParamsTemp, &bufParamsTemp, &bufParamsTemp,
                                                               &kerInitArgs);
         bufParamsTemp = bufParams;
         bufParamsTemp.stride_y = bufParams.stride_y - 4;
         status_b = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParamsTemp, &bufParams, &bufParams, &kerInitArgs);
         currentTestFail =
             ((status_a != AUDIOLIB_ERR_INVALID_DIMENSION) || (status_b != AUDIOLIB_ERR_INVALID_DIMENSION) ||
              (status_c != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;

      case 1005:
         /* init_checkParams(): wet height and output width differ from dry; output stride too short. */
         bufParamsTemp       = bufParams;
         bufParamsTemp.dim_y = bufParams.dim_y + 1;
         status_a = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParamsTemp, &bufParams, &kerInitArgs);
         bufParamsTemp       = bufParams;
         bufParamsTemp.dim_x = bufParams.dim_x - 1;
         status_b = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParamsTemp, &kerInitArgs);
         bufParamsTemp          = bufParams;
         bufParamsTemp.stride_y = bufParams.stride_y - 4;
         status_c = AUDIOLIB_effectBlend_init_checkParams(handle, &bufParams, &bufParams, &bufParamsTemp, &kerInitArgs);
         currentTestFail =
             ((status_a != AUDIOLIB_ERR_INVALID_DIMENSION) || (status_b != AUDIOLIB_ERR_INVALID_DIMENSION) ||
              (status_c != AUDIOLIB_ERR_INVALID_DIMENSION));
         break;

      case 1006:
         /* set(): NULL handle, NULL set args. */
         setArgs.mix           = 0.5f;
         setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE;
         setArgs.smoothingTime = 10.0f;
         status_a              = AUDIOLIB_effectBlend_set(NULL, &setArgs);
         status_b              = AUDIOLIB_effectBlend_set(handle, NULL);
         currentTestFail       = ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER));
         break;

      case 1007:
         /* set(): mix above 1, mix below 0, mixType out of range. */
         setArgs.mix           = 1.5f;
         setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE;
         setArgs.smoothingTime = 10.0f;
         status_a              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         setArgs.mix           = -0.1f;
         status_b              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         setArgs.mix           = 0.5f;
         setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_MAX + 1;
         status_c              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         currentTestFail = ((status_a != AUDIOLIB_ERR_INVALID_VALUE) || (status_b != AUDIOLIB_ERR_INVALID_VALUE) ||
                            (status_c != AUDIOLIB_ERR_INVALID_VALUE));
         break;

      case 1008:
         /* set(): negative smoothingTime, smoothingTime above 1000, then valid args with get() round trip. */
         setArgs.mix           = 0.5f;
         setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY;
         setArgs.smoothingTime = -1.0f;
         status_a              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         setArgs.smoothingTime = 1000.5f;
         status_b              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         setArgs.smoothingTime = 1000.0f;
         status_c              = AUDIOLIB_effectBlend_set(handle, &setArgs);
         {
            AUDIOLIB_effectBlend_SetArgs getArgs;
            AUDIOLIB_STATUS              status_get = AUDIOLIB_effectBlend_get(handle, &getArgs);
            currentTestFail =
                ((status_a != AUDIOLIB_ERR_INVALID_VALUE) || (status_b != AUDIOLIB_ERR_INVALID_VALUE) ||
                 (status_c != AUDIOLIB_SUCCESS) || (status_get != AUDIOLIB_SUCCESS) || (getArgs.mix != setArgs.mix) ||
                 (getArgs.mixType != setArgs.mixType) || (getArgs.smoothingTime != setArgs.smoothingTime));
         }
         break;

      case 1009:
         /* get(): NULL handle, NULL set args. */
         status_a        = AUDIOLIB_effectBlend_get(NULL, &setArgs);
         status_b        = AUDIOLIB_effectBlend_get(handle, NULL);
         currentTestFail = ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER));
         break;

      case 1010:
         /* exec_checkParams(): NULL handle, NULL dry, NULL wet, NULL output. */
         status_a = AUDIOLIB_effectBlend_exec_checkParams(NULL, pDry, pWet, pOut);
         status_b = AUDIOLIB_effectBlend_exec_checkParams(handle, NULL, pWet, pOut);
         status_c = AUDIOLIB_effectBlend_exec_checkParams(handle, pDry, NULL, pOut);
         currentTestFail =
             ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER) ||
              (status_c != AUDIOLIB_ERR_NULL_POINTER) ||
              (AUDIOLIB_effectBlend_exec_checkParams(handle, pDry, pWet, NULL) != AUDIOLIB_ERR_NULL_POINTER));
         break;

      case 1011:
         /* exec(), planar: retarget mid-ramp; gains continue from their running values. */
         currentTestFail = AUDIOLIB_effectBlend_testRetarget(handle, 0, (float *) pDry, (float *) pWet, (float *) pOut);
         break;

      case 1012:
         /* init() after a ramp resets to all dry and get() returns the defaults. */
         kerInitArgs.funcStyle = AUDIOLIB_FUNCTION_NATC;
         status_a              = AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, &bufParams, &kerInitArgs);
         status_b              = AUDIOLIB_effectBlend_exec(handle, pDry, pWet, pOut);
         status_c              = AUDIOLIB_effectBlend_get(handle, &setArgs);
         currentTestFail =
             ((status_a != AUDIOLIB_SUCCESS) || (status_b != AUDIOLIB_SUCCESS) || (status_c != AUDIOLIB_SUCCESS) ||
              (memcmp(pOut, pDry, bufSize) != 0) || (setArgs.mix != 0.0f) ||
              (setArgs.mixType != AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_AMPLITUDE) || (setArgs.smoothingTime != 0.0f));
         break;

      case 1013:
         /* exec(): smoothingTime 0 applies the constant-energy targets from the first sample. */
         {
            float gainDry         = 1.0f;
            float gainWet         = 0.0f;
            setArgs.mix           = 0.3f;
            setArgs.mixType       = AUDIOLIB_EFFECTBLEND_MIX_TYPE_CONSTANT_ENERGY;
            setArgs.smoothingTime = 0.0f;
            status_a              = AUDIOLIB_effectBlend_set(handle, &setArgs);
            status_b              = AUDIOLIB_effectBlend_exec(handle, pDry, pWet, pOut);
            currentTestFail =
                ((status_a != AUDIOLIB_SUCCESS) || (status_b != AUDIOLIB_SUCCESS) ||
                 (AUDIOLIB_effectBlend_checkFrame((float *) pDry, (float *) pWet, (float *) pOut, 0, 0.0f,
                                                  (float) sqrt(1.0 - (double) setArgs.mix),
                                                  (float) sqrt((double) setArgs.mix), &gainDry, &gainWet) != 0));
         }
         break;

      case 1014:
         /* init(): unsupported data type is rejected (init_checkParams not called first). */
         bufParamsTemp           = bufParams;
         bufParamsTemp.data_type = AUDIOLIB_INT32;
         status_a = AUDIOLIB_effectBlend_init(handle, &bufParamsTemp, &bufParamsTemp, &bufParamsTemp, &kerInitArgs);
         currentTestFail = (status_a != AUDIOLIB_ERR_INVALID_TYPE);
         break;

      case 1015:
         /* exec(), interleaved: retarget mid-ramp; one gain per sample row across all channels. */
         currentTestFail = AUDIOLIB_effectBlend_testRetarget(handle, 1, (float *) pDry, (float *) pWet, (float *) pOut);
         break;

      case 1016:
         /* init(): each NULL argument is rejected before it is dereferenced. */
         status_a = AUDIOLIB_effectBlend_init(NULL, &bufParams, &bufParams, &bufParams, &kerInitArgs);
         status_b = AUDIOLIB_effectBlend_init(handle, NULL, &bufParams, &bufParams, &kerInitArgs);
         status_c = AUDIOLIB_effectBlend_init(handle, &bufParams, NULL, &bufParams, &kerInitArgs);
         currentTestFail =
             ((status_a != AUDIOLIB_ERR_NULL_POINTER) || (status_b != AUDIOLIB_ERR_NULL_POINTER) ||
              (status_c != AUDIOLIB_ERR_NULL_POINTER) ||
              (AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, NULL, &kerInitArgs) !=
               AUDIOLIB_ERR_NULL_POINTER) ||
              (AUDIOLIB_effectBlend_init(handle, &bufParams, &bufParams, &bufParams, NULL) !=
               AUDIOLIB_ERR_NULL_POINTER));
         break;

      default:
         break;
      }

      fail = ((fail == 1) || (currentTestFail == 1)) ? 1 : 0;

      sprintf(desc, "%s", "COVERAGE TEST");
      TI_profile_add_test(testNum++, 0, 0, 0, currentTestFail, desc);
   }
   free(pDry);
   free(pWet);
   free(pOut);
   TI_align_free(handle);

#if defined(ENABLE_LDRA_COVERAGE)
   /* For every call of AUDIOLIB_effectBlend_getHandleSize() the execution history is pushed
      as this function is the anchor point for LDRA in .cpp kernel files.
      Therefore calling AUDIOLIB_effectBlend_getHandleSize() to push the execution history
      at the end of coverage test cases. */
   int32_t handleSize_LDRA = AUDIOLIB_effectBlend_getHandleSize(&kerInitArgs);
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

/* ======================================================================== */
/*  End of file:  AUDIOLIB_effectBlend_d.c                                  */
/* ======================================================================== */
