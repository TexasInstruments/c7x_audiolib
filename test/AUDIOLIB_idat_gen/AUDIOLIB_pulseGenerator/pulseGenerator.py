# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import numpy as np


def msec_to_samples(timeMsec, samplingRate):
    """
    Convert a time in milliseconds to a sample count, rounded to nearest,
    using the same float32 operation order as the C kernel.

    Args:
        timeMsec (float): Time in milliseconds.
        samplingRate (int): Sampling rate in Hz.

    Returns:
        int: Number of samples.
    """
    f32 = np.float32
    return int(f32(f32(f32(timeMsec) * f32(samplingRate)) / f32(1000.0)) + f32(0.5))


def pulse_samples(period, onTime, samplingRate):
    """
    Convert the period and on-time to samples, as AUDIOLIB_pulseGenerator_set does.

    Args:
        period (float): Total period of the pulse in milliseconds.
        onTime (float): Duration of the 1.0 portion of the pulse in milliseconds.
        samplingRate (int): Sampling rate in Hz.

    Returns:
        (int, int): periodSamples (at least 1) and onTimeSamples.
    """
    periodSamples = max(msec_to_samples(period, samplingRate), 1)
    onTimeSamples = msec_to_samples(onTime, samplingRate)
    return periodSamples, onTimeSamples


def generate_pulse_frame(numSamples, periodSamples, onTimeSamples, isOn, count, dType="AUDIOLIB_FLOAT32"):
    """
    Generate one frame of the pulse, as AUDIOLIB_pulseGenerator_exec does.

    The output is 1.0 while the sample counter is below onTimeSamples and 0.0 for
    the rest of the period. When isOn is 0, the current period is completed and the
    output then stays at 0.0 with the counter held at 0.

    Args:
        numSamples (int): Number of samples in the frame.
        periodSamples (int): Total period of the pulse in samples.
        onTimeSamples (int): Duration of the 1.0 portion of the pulse in samples.
        isOn (int): 1 to run the pulse, 0 to stop it after the current period.
        count (int): Sample counter at the start of the frame.
        dType (str): Data type ("AUDIOLIB_FLOAT32").

    Returns:
        (numpy.ndarray, int): The frame of numSamples outputs and the counter for the next frame.
    """
    target_dtype = np.float32 if dType == "AUDIOLIB_FLOAT32" else np.float64

    out = np.zeros(numSamples, dtype=target_dtype)

    for i in range(numSamples):
        # idle: isOn is cleared and the last period has finished
        if (isOn == 0) and (count == 0):
            out[i] = 0.0
        else:
            out[i] = 1.0 if count < onTimeSamples else 0.0
            count += 1
            if count >= periodSamples:
                count = 0

    return out, count
