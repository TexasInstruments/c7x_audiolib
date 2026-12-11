# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import numpy as np

# Smallest circular ring in bytes: the streaming engine's smallest circular block
RING_MIN_BYTES = 512


class AUDIOLIB_delayNChannelGain:
    def __init__(
        self,
        dType=None,
        mode=0,
        interleave=0,
        numChannels=1,
        numSamples=1,
        numExecReps=1,
        delaySize=None,
    ):
        """Initialize the AUDIOLIB_delayNChannelGain class with parameters

        Args:
            dType (str): Data type ('float', 'double')
            mode (int): 0 linear delay rows, 1 circular rings
            interleave (int): Interleave flag (0 or 1)
            numChannels (int): Number of channels
            numSamples (int): Number of samples per channel in one frame
            numExecReps (int): Number of frames
            delaySize (numpy.ndarray): Delay of each channel in samples
        """
        self.__dType = dType
        self.__mode = mode
        self.__interleave = interleave
        self.__numChannels = numChannels
        self.__numSamples = numSamples
        self.__numExecReps = numExecReps
        self.__delaySize = [int(d) for d in delaySize]
        self.__maxDelay = max(self.__delaySize)

    def delayBuffSize(self):
        """Row stride of the delay buffer in elements: D_max + N (linear), or the smallest power-of-two ring of at
        least 512 bytes holding D_max + N samples (circular)."""
        elemSize = 8 if self.__dType == "double" else 4
        if self.__mode == 0:
            return self.__maxDelay + self.__numSamples
        ring = RING_MIN_BYTES // elemSize
        while ring < (self.__maxDelay + self.__numSamples):
            ring *= 2
        return ring

    def exec(self, inputBuff, gainBuff, gainStart):
        """Execute the delay and the ramped gain on every frame

        Args:
            inputBuff (numpy.ndarray): (numExecReps * numSamples, numChannels) interleaved, else
                                       (numChannels, numExecReps * numSamples)
            gainBuff (numpy.ndarray): (numExecReps, numChannels), the gain each frame reaches at its last sample
            gainStart (numpy.ndarray): (numChannels,), the ramp start of the first frame

        Returns:
            tuple: (output, delay buffer, ramp start after the last frame)
        """
        dtype = np.float64 if self.__dType == "double" else np.float32
        N = self.__numSamples
        C = self.__numChannels
        L = self.delayBuffSize()
        maxDelay = self.__maxDelay

        x = inputBuff.T if self.__interleave == 1 else inputBuff
        delayBuff = np.zeros((C, L), dtype=dtype)
        outBuff = np.zeros((C, self.__numExecReps * N), dtype=dtype)
        start = np.array(gainStart, dtype=dtype).copy()

        # The ramp (n + 1) / N, computed in double and rounded once to the data type
        ramp = ((np.arange(N, dtype=np.float64) + 1.0) / float(N)).astype(dtype)

        # Write position: D_max for linear rows (fixed), the ring position for circular rows (starts at 0)
        writeIdx = maxDelay if self.__mode == 0 else 0
        mask = (L - 1) if self.__mode == 1 else None

        for frame in range(self.__numExecReps):
            cols = np.arange(N)
            for ch in range(C):
                writeCols = (writeIdx + cols) if mask is None else ((writeIdx + cols) & mask)
                delayBuff[ch, writeCols] = x[ch, frame * N : (frame + 1) * N]

                readStart = writeIdx - self.__delaySize[ch]
                readCols = (readStart + cols) if mask is None else ((readStart + cols) & mask)
                delayed = delayBuff[ch, readCols]

                step = dtype(dtype(gainBuff[frame, ch]) - start[ch])
                gain = (start[ch] + step * ramp).astype(dtype)
                outBuff[ch, frame * N : (frame + 1) * N] = (delayed * gain).astype(dtype)
                start[ch] = dtype(start[ch] + step)

                if self.__mode == 0:
                    # The newest maxDelay samples become the history at the start of the row
                    delayBuff[ch, 0:maxDelay] = delayBuff[ch, N : N + maxDelay].copy()

            if self.__mode == 1:
                writeIdx = (writeIdx + N) & mask

        if self.__interleave == 1:
            outBuff = np.ascontiguousarray(outBuff.T)

        return outBuff, delayBuff, start
