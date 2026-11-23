# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0


import numpy as np

MAX = 0
MIN = 1
MAX_ABS = 2
MIN_ABS = 3
MEAN = 4
RMS = 5
STDDEV = 6
VARIANCE = 7
AVG_ENERGY = 8
SUM = 9
SUM_SQUARES = 10


def frameStatisticsProcess(src, statisticsType, dType=np.float32):
    """src: [numChannels, blockSize], planar (one channel per row).
    statisticsType: 0 max, 1 min, 2 maxAbs, 3 minAbs, 4 mean, 5 rms, 6 stdDev, 7 variance, 8 avgEnergy, 9 sum,
    10 sumSquares, one value across the channels at every sample time.
    The maximum and minimum statistics use strict compares in channel order, so ties keep the lowest channel and NaN
    is ignored; the other statistics have index 0. As in the natural C of the kernel, sums are taken in float64 with a
    two-pass population variance, then the result is cast to dType.
    Returns (out [blockSize] of dType, index [blockSize] of int32)."""
    srcLocal = np.asarray(src, dtype=dType)
    numChannels, blockSize = srcLocal.shape
    index = np.zeros(blockSize, dtype=np.int32)

    if statisticsType in (MAX, MIN, MAX_ABS, MIN_ABS):
        values = np.abs(srcLocal) if statisticsType in (MAX_ABS, MIN_ABS) else srcLocal
        isMax = statisticsType in (MAX, MAX_ABS)
        if statisticsType == MAX:
            start = -np.inf
        elif statisticsType == MAX_ABS:
            start = 0.0
        else:
            start = np.inf
        best = np.full(blockSize, start, dtype=dType)
        for ch in range(numChannels):
            with np.errstate(invalid="ignore"):
                better = (values[ch] > best) if isMax else (values[ch] < best)
            best = np.where(better, values[ch], best)
            index = np.where(better, ch, index).astype(np.int32)
        out = best.astype(np.float64)
    else:
        x = srcLocal.astype(np.float64)
        sumValues = np.sum(x, axis=0)
        sumSquares = np.sum(x * x, axis=0)
        mean = sumValues / numChannels
        variance = np.sum((x - mean) ** 2, axis=0) / numChannels
        out = {
            MEAN: mean,
            RMS: np.sqrt(sumSquares / numChannels),
            STDDEV: np.sqrt(variance),
            VARIANCE: variance,
            AVG_ENERGY: sumSquares / numChannels,
            SUM: sumValues,
            SUM_SQUARES: sumSquares,
        }[statisticsType]

    return out.astype(dType), index
