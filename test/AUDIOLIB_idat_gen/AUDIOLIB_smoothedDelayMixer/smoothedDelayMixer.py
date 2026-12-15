# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import numpy as np

# Old delay's weight at or below which the smoothing ends (end of that frame); a float literal in C
FADE_DONE_THRESHOLD = np.float32(1.0e-5)


class AUDIOLIB_smoothedDelayMixer:
    def __init__(
        self,
        dType=None,
        mode=0,
        interleave=0,
        inChannels=1,
        outChannels=1,
        numSamples=1,
        numExecReps=1,
        delaySize=None,
        maxDelay=0,
        targetDelay=None,
        gainInit=None,
        targetGain=None,
        smoothingTimeDelay=0.0,
        smoothingTimeGain=0.0,
        samplingRate=48000,
    ):
        """Initialize the AUDIOLIB_smoothedDelayMixer class with parameters

        Path p = m * inChannels + i is input i feeding output m; the delay and the gain of every
        path are separate arrays of inChannels * outChannels values:
            y_m[n] = sum_i gain[m, i][n] * x_i[n - delay[m, i]]

        Args:
            dType (str): Data type ('float', 'double')
            mode (int): Mode of operation (0 linear, 1 circular)
            interleave (int): Interleave flag (0 or 1)
            inChannels (int): Number of input channels (N)
            outChannels (int): Number of output channels (M)
            numSamples (int): Number of samples per channel
            numExecReps (int): Number of execution repetitions
            delaySize (numpy.ndarray): Delay of each path at the start (CSV initialDelay)
            maxDelay (int): Maximum delay (CSV maxDelay); determines the delay buffer's allocation size
            targetDelay (numpy.ndarray): Delay of each path from the first frame on (CSV delay)
            gainInit (numpy.ndarray): Gain of each path at the start (CSV initialGain)
            targetGain (numpy.ndarray): Gain of each path from the first frame on (CSV gain)
            smoothingTimeDelay (float): Delay smoothing time in ms; > 0 cross-fades from delaySize to
                                        targetDelay, 0 switches to targetDelay directly
            smoothingTimeGain (float): Gain smoothing time in ms; > 0 moves the gain one-pole from
                                       gainInit to targetGain, 0 switches to targetGain directly
            samplingRate (int): Sampling rate in Hz
        """
        self.__dType = dType
        self.__mode = mode
        self.__interleave = interleave
        self.__inChannels = inChannels
        self.__outChannels = outChannels
        self.__numSamples = numSamples
        self.__numExecReps = numExecReps

        self.__delaySize = delaySize
        self.__maxDelay = maxDelay
        self.__targetDelay = targetDelay
        self.__gainInit = gainInit
        self.__targetGain = targetGain

        # Smoothing coefficient: 1 - exp(-1 / (fs * T)); time is float, rate is int32 in C
        samplingRate = float(int(samplingRate))
        self.__coeffDelay = self.__onePole(smoothingTimeDelay, samplingRate)
        self.__coeffGain = self.__onePole(smoothingTimeGain, samplingRate)
        self.__smoothDelay = float(np.float32(smoothingTimeDelay)) > 0

    @staticmethod
    def __onePole(timeMs, samplingRate):
        """One-pole coefficient of a time constant in ms; 0 ms gives 1, i.e. no smoothing."""
        timeMs = float(np.float32(timeMs))
        if timeMs > 0:
            return 1.0 - np.exp(-1.0 / (samplingRate * timeMs / 1000.0))
        return 1.0

    @staticmethod
    def __delayStep(dtype, tapOf, delayNew, delayOld, fading, w):
        """Step 1: the path's delayed samples. Steady: one tap. Fading: blend old tap into new tap."""
        tapNew = tapOf(delayNew)
        if not fading:
            return tapNew
        tapOld = tapOf(delayOld)
        return (tapNew + (w * (tapOld - tapNew)).astype(dtype)).astype(dtype)

    @staticmethod
    def __gainMixStep(dtype, acc, gain, sample):
        """Step 2: multiply by the path's gain (smoothed or direct) and add into the output sum.
        acc is None for the first path of an output: it starts the sum, no zero fill."""
        product = (gain * sample).astype(dtype)
        if acc is None:
            return product
        return (acc + product).astype(dtype)

    def exec(self, inputBuff, delayBuff=None):
        """Execute the smoothedDelayMixer algorithm

        Args:
            inputBuff (numpy.ndarray): Input buffer. If interleaved, shape should be (numExecReps * numSamples, inChannels).
                                      If not interleaved, shape should be (inChannels, numExecReps * numSamples).
            delayBuff (numpy.ndarray, optional): Delay buffer, one row per input channel. If None, a new buffer will be created.

        Returns:
            tuple: (output_data, delay_buffer, delay_buffer_size) - The output data, updated delay buffer, and delay buffer size
                   Output shape: (numExecReps * numSamples, outChannels) if interleaved, else (outChannels, numExecReps * numSamples)
        """
        # Create delay buffer based on mode if not provided
        if self.__mode == 0:
            delayBuffSize = self.__numSamples + self.__maxDelay
        elif self.__mode == 1:
            if (self.__numSamples + self.__maxDelay) < 512:
                delayBuffSize = 512
            else:
                delayBuffSize = 2 ** int(np.ceil(np.log2(self.__numSamples + self.__maxDelay)))
        if delayBuff is None:
            delayBuff = np.zeros((self.__inChannels, delayBuffSize), dtype=inputBuff.dtype)

        # Create output buffer
        outBuff = np.empty(
            (self.__outChannels, self.__numExecReps * self.__numSamples),
            dtype=inputBuff.dtype,
        )

        # Transpose input buffer if interleaved
        if self.__interleave == 1:
            inputBuff = inputBuff.T

        dtype = inputBuff.dtype.type
        N = self.__numSamples
        maxDelay = self.__maxDelay
        numPaths = self.__inChannels * self.__outChannels

        # Delay of each path: prevDelay is faded out, delay is faded in
        delay = list(self.__delaySize)
        prevDelay = list(self.__delaySize)
        fading = False
        oldWeight = dtype(0.0)
        oneMinusCoeff = dtype(dtype(1.0) - dtype(self.__coeffDelay))

        # Gain of each path: one-pole from the running gain to the target, every sample
        gain = np.array(self.__gainInit, dtype=dtype)
        targetGain = np.array(self.__targetGain, dtype=dtype)
        oneMinusCoeffGain = dtype(dtype(1.0) - dtype(self.__coeffGain))
        targetTimesCoeffGain = (targetGain * dtype(self.__coeffGain)).astype(dtype)

        # Circular mode: write index of each input channel, starting at 0. The delays are run-time
        # parameters (set()), so the history buffer must not depend on them, only on maxDelay.
        writeIdx = [0] * self.__inChannels

        for numExecRep in range(self.__numExecReps):
            # Delay change: smoothed if smoothingTimeDelay > 0, direct otherwise
            if numExecRep == 0:
                prevDelay = list(delay)
                delay = list(self.__targetDelay)
                if self.__smoothDelay:
                    fading = True
                    oldWeight = dtype(1.0)

            # Weight of the old delay for every sample of this frame: w = w * (1 - coeff)
            w = np.zeros(N, dtype=dtype)
            if fading:
                for i in range(N):
                    oldWeight = dtype(oldWeight * oneMinusCoeff)
                    w[i] = oldWeight

            # Gain of every path for every sample of this frame: g = g * (1 - coeff) + target * coeff
            g = np.empty((numPaths, N), dtype=dtype)
            for i in range(N):
                gain = (gain * oneMinusCoeffGain).astype(dtype) + targetTimesCoeffGain
                g[:, i] = gain

            # Delay taps of every input channel, read before this frame is stored (linear)
            # or after (circular): tapOf[ch](d) is the input delayed by d samples
            frameIn = inputBuff[:, numExecRep * N : (numExecRep + 1) * N]
            tapOf = []
            for ch in range(self.__inChannels):
                if self.__mode == 0:
                    # Read: delayBuff[ch, 0:maxDelay] holds the last maxDelay input samples
                    ext = np.concatenate((delayBuff[ch, :maxDelay], frameIn[ch]))
                    tapOf.append(lambda d, ext=ext: ext[maxDelay - d : maxDelay - d + N])

                    # Update Delay Buffer with the last maxDelay input samples
                    delayBuff[ch, :maxDelay] = ext[ext.size - maxDelay :]
                elif self.__mode == 1:
                    # Write Delay Buffer
                    frameWriteIdx = writeIdx[ch]
                    for i in range(N):
                        delayBuff[ch, (frameWriteIdx + i) % delayBuffSize] = frameIn[ch, i]
                    writeIdx[ch] = (frameWriteIdx + N) % delayBuffSize

                    # Read Delay Buffer: delay samples behind where this frame was written
                    tapOf.append(
                        lambda d, ch=ch, fw=frameWriteIdx: delayBuff[ch, (fw - d + np.arange(N)) % delayBuffSize]
                    )

            # Output, two steps per path: 1) delay (steady tap, or old -> new cross-fade), 2) gain and add
            for m in range(self.__outChannels):
                acc = None
                for i in range(self.__inChannels):
                    p = m * self.__inChannels + i
                    sample = self.__delayStep(dtype, tapOf[i], delay[p], prevDelay[p], fading, w)
                    acc = self.__gainMixStep(dtype, acc, g[p], sample)
                outBuff[m, numExecRep * N : (numExecRep + 1) * N] = acc

            # Smoothing ends at the end of the frame in which the old weight died out
            if fading and oldWeight <= dtype(FADE_DONE_THRESHOLD):
                fading = False
                prevDelay = list(delay)

        # Transpose output buffer if interleaved
        if self.__interleave == 1:
            outBuff = outBuff.T

        return outBuff, delayBuff, delayBuffSize
