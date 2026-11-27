# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import numpy as np

# Old delay's weight at or below which the smoothing ends (end of that frame); a float literal in C
FADE_DONE_THRESHOLD = np.float32(1.0e-5)


class AUDIOLIB_smoothedDelayNChannel:
    def __init__(
        self,
        dType=None,
        mode=0,
        interleave=0,
        numChannels=1,
        numSamples=1,
        numExecReps=1,
        delaySize=None,
        maxDelay=0,
        targetDelay=None,
        smoothingTime=0.0,
        samplingRate=48000,
    ):
        """Initialize the AUDIOLIB_smoothedDelayNChannel class with parameters

        Args:
            dType (str): Data type ('float', 'double')
            mode (int): Mode of operation (0 or 1)
            interleave (int): Interleave flag (0 or 1)
            numChannels (int): Number of channels
            numSamples (int): Number of samples per channel
            numExecReps (int): Number of execution repetitions
            delaySize (numpy.ndarray): Delay size for each channel at the start (CSV initialDelay)
            maxDelay (int): Maximum delay (CSV maxDelay); determines the delay buffer's allocation size
            targetDelay (numpy.ndarray): Delay for each channel from the first frame on (CSV delay)
            smoothingTime (float): Smoothing time in ms; > 0 cross-fades from delaySize to
                                   targetDelay, 0 switches to targetDelay directly
            samplingRate (int): Sampling rate in Hz
        """
        self.__dType = dType
        self.__mode = mode
        self.__interleave = interleave
        self.__numChannels = numChannels
        self.__numSamples = numSamples
        self.__numExecReps = numExecReps

        # Define min/max values for random generation
        if dType == "int8_t" or dType == "uint8_t":
            bits = 8
        elif dType == "int16_t" or dType == "uint16_t":
            bits = 16
        elif dType == "int32_t" or dType == "uint32_t":
            bits = 32
        else:
            bits = 32

        # unsigned integer
        if dType and dType[0] == "u":
            self.__minVal = 0
            self.__maxVal = (2**bits) - 1
        else:
            self.__minVal = -(2 ** (bits - 1))
            self.__maxVal = 2 ** (bits - 1)

        self.__delaySize = delaySize
        self.__maxDelay = maxDelay
        self.__targetDelay = targetDelay

        # Smoothing coefficient: 1 - exp(-1 / (fs * T)); time is float, rate is int32 in C
        self.__smoothingTime = float(np.float32(smoothingTime))
        samplingRate = float(int(samplingRate))
        if self.__smoothingTime > 0:
            self.__coeff = 1.0 - np.exp(-1.0 / (samplingRate * self.__smoothingTime / 1000.0))
        else:
            self.__coeff = 1.0

    def exec(self, inputBuff, delayBuff=None):
        """Execute the smoothedDelayNChannel algorithm

        Args:
            inputBuff (numpy.ndarray): Input buffer. If interleaved, shape should be (numExecReps * numSamples, numChannels).
                                      If not interleaved, shape should be (numChannels, numExecReps * numSamples).
            delayBuff (numpy.ndarray, optional): Delay buffer. If None, a new buffer will be created.

        Returns:
            tuple: (output_data, delay_buffer, delay_buffer_size) - The output data, updated delay buffer, and delay buffer size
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
            delayBuff = np.zeros((self.__numChannels, delayBuffSize), dtype=inputBuff.dtype)

        # Create output buffer
        outBuff = np.zeros(
            (self.__numChannels, self.__numExecReps * self.__numSamples),
            dtype=inputBuff.dtype,
        )

        # Transpose input buffer if interleaved
        if self.__interleave == 1:
            inputBuff = inputBuff.T

        dtype = inputBuff.dtype.type
        N = self.__numSamples
        maxDelay = self.__maxDelay

        # Delay of each channel: prevDelay is faded out, delay is faded in
        delay = list(self.__delaySize)
        prevDelay = list(self.__delaySize)
        fading = False
        oldWeight = dtype(0.0)
        oneMinusCoeff = dtype(dtype(1.0) - dtype(self.__coeff))

        # Circular mode: write index of each channel, starting at 0. The delays are run-time
        # parameters (set()), so the history buffer must not depend on them, only on maxDelay.
        writeIdx = [0] * self.__numChannels

        for numExecRep in range(self.__numExecReps):
            # Delay change: smoothed if smoothingTime > 0, direct otherwise
            if numExecRep == 0:
                prevDelay = list(delay)
                delay = list(self.__targetDelay)
                if self.__smoothingTime > 0:
                    fading = True
                    oldWeight = dtype(1.0)

            # Weight of the old delay for every sample of this frame: w = w * (1 - coeff)
            w = np.zeros(N, dtype=dtype)
            if fading:
                for i in range(N):
                    oldWeight = dtype(oldWeight * oneMinusCoeff)
                    w[i] = oldWeight

            for ch in range(self.__numChannels):
                tapNew = np.zeros(N, dtype=dtype)  # input delayed by delay[ch]
                tapOld = np.zeros(N, dtype=dtype)  # input delayed by prevDelay[ch]

                if self.__mode == 0:
                    # Read: delayBuff[ch, 0:maxDelay] holds the last maxDelay input samples
                    for i in range(N):
                        if i < delay[ch]:
                            tapNew[i] = delayBuff[ch, maxDelay - delay[ch] + i]
                        else:
                            tapNew[i] = inputBuff[ch, numExecRep * N + i - delay[ch]]
                        if i < prevDelay[ch]:
                            tapOld[i] = delayBuff[ch, maxDelay - prevDelay[ch] + i]
                        else:
                            tapOld[i] = inputBuff[ch, numExecRep * N + i - prevDelay[ch]]

                    # Update Delay Buffer with the last maxDelay input samples
                    if maxDelay < N:
                        for i in range(maxDelay):
                            delayBuff[ch, i] = inputBuff[ch, numExecRep * N + (N - maxDelay) + i]
                    else:
                        for i in range(maxDelay - N):
                            delayBuff[ch, i] = delayBuff[ch, N + i]
                        for i in range(N):
                            delayBuff[ch, (maxDelay - N) + i] = inputBuff[ch, numExecRep * N + i]

                elif self.__mode == 1:
                    # Write Delay Buffer
                    frameWriteIdx = writeIdx[ch]
                    writeSampleCnt1 = min((delayBuffSize - writeIdx[ch]), N)
                    writeSampleCnt2 = N - writeSampleCnt1
                    for i in range(writeSampleCnt1):
                        delayBuff[ch, writeIdx[ch] + i] = inputBuff[ch, numExecRep * N + i]
                    if (writeIdx[ch] + N) >= delayBuffSize:
                        writeIdx[ch] = 0
                    else:
                        writeIdx[ch] = writeIdx[ch] + N
                    if writeSampleCnt2 > 0:
                        for i in range(writeSampleCnt2):
                            delayBuff[ch, i] = inputBuff[ch, (numExecRep * N) + (writeSampleCnt1 - writeIdx[ch]) + i]
                        writeIdx[ch] = writeSampleCnt2

                    # Read Delay Buffer: delay samples behind where this frame was written
                    for i in range(N):
                        tapNew[i] = delayBuff[ch, (frameWriteIdx - delay[ch] + i) % delayBuffSize]
                        tapOld[i] = delayBuff[ch, (frameWriteIdx - prevDelay[ch] + i) % delayBuffSize]

                # Output: cross-fade old -> new while fading, else the delayed input
                for i in range(N):
                    if fading:
                        outBuff[ch, numExecRep * N + i] = tapNew[i] + w[i] * (tapOld[i] - tapNew[i])
                    else:
                        outBuff[ch, numExecRep * N + i] = tapNew[i]

            # Smoothing ends at the end of the frame in which the old weight died out
            if fading and oldWeight <= dtype(FADE_DONE_THRESHOLD):
                fading = False
                prevDelay = list(delay)

        # Transpose output buffer if interleaved
        if self.__interleave == 1:
            outBuff = outBuff.T

        return outBuff, delayBuff, delayBuffSize
