# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

import os

import numpy as np

OUTPUT_DIR = "../../AUDIOLIB_effectBlend/test_data/"
ATTRIBUTES = '__attribute__((section(".staticData"))) static '


def _write_array(f, cType, name, data, testCase, frames):
    """Write one flat frame-major array as a C definition, one buffer row per line."""
    inSamples = testCase["inSamples"]
    inChannels = testCase["inChannels"]
    isInterleaved = testCase["isInterleaved"]
    rowLength = inChannels if isInterleaved else inSamples
    rowsPerFrame = inSamples if isInterleaved else inChannels
    fmt = "{:.9e}f" if np.asarray(data).dtype == np.float32 else "{:.17e}"
    layout = "[s0_ch0, s0_ch1, ...]" if isInterleaved else "[ch0_s0, ch0_s1, ..., ch1_s0, ...]"
    declaration = f"{cType} {name}[{len(data)}] =\n"

    f.write("#ifdef WIN32\n")
    f.write(declaration)
    f.write("#else\n")
    f.write(ATTRIBUTES + declaration)
    f.write("#endif\n")
    f.write("{\n")
    f.write(
        f"    /* {frames} frames, {inChannels} channels, {inSamples} samples per channel per frame, "
        f"{'interleaved' if isInterleaved else 'planar'}: {layout} */\n"
    )
    for frame in range(frames):
        f.write(f"    /* Frame {frame} */\n")
        for row in range(rowsPerFrame):
            start = (frame * rowsPerFrame + row) * rowLength
            line = ", ".join(fmt.format(x) for x in data[start:start + rowLength])
            f.write(f"    {line},\n")
    f.write("};\n\n")


def write_header_file(dry_data, wet_data, out_data, testCase, headerFileName, frames):
    """Write the dry input, wet input and expected output of one test case to a C header file.

    Args:
        dry_data (np.ndarray): Flattened dry input, frame-major, in the buffer layout.
        wet_data (np.ndarray): Flattened wet input, frame-major, in the buffer layout.
        out_data (np.ndarray): Flattened expected output, frame-major, in the buffer layout.
        testCase (dict): Test case parameters.
        headerFileName (str): Name of the header file to write.
        frames (int): Number of execution frames.
    """
    testId = testCase["ID"]
    cType = testCase["dType"]

    if not os.path.exists(OUTPUT_DIR):
        os.makedirs(OUTPUT_DIR)

    with open(os.path.join(OUTPUT_DIR, headerFileName), "w") as f:
        _write_array(f, cType, f"staticRefDryCase{testId}", dry_data, testCase, frames)
        _write_array(f, cType, f"staticRefWetCase{testId}", wet_data, testCase, frames)
        _write_array(f, cType, f"staticRefOutCase{testId}", out_data, testCase, frames)
