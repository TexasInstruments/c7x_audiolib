# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import numpy as np


class AUDIOLIB_overwriteControl:
    def __init__(self, dType="float", isInterleave=0):
        """Reference model of AUDIOLIB_overwriteControl.

        Args:
            dType (str): "float" or "int32_t"
            isInterleave (int): 1 if the buffer is (samples, channels), 0 if (channels, samples)
        """
        self._dType = dType
        self._isInterleave = isInterleave

    def convert(self, value):
        """Convert the float32 value array to the data type of the buffers.

        Round half to even, saturate to int32, NaN and +-Inf give 0, the rules of the kernel.
        """
        if self._dType[0] == "f":
            return value.astype("float32")

        x = value.astype("float64")
        x = np.where(np.isfinite(x), x, 0.0)
        x = np.clip(x, -2147483648.0, 2147483647.0)
        return np.rint(x).astype("int32")

    def exec(self, in0, overwrite, value):
        """Copy in0 to the output, replacing the channels flagged in overwrite by the converted value.

        Args:
            in0: (channels, samples), or (samples, channels) if interleaved
            overwrite: (channels,) int32 flags, non-zero overwrites
            value: (channels,) float32 values
        """
        conv = self.convert(value)
        out = in0.copy()
        for c in range(len(overwrite)):
            if overwrite[c] != 0:
                if self._isInterleave:
                    out[:, c] = conv[c]
                else:
                    out[c, :] = conv[c]
        return out
