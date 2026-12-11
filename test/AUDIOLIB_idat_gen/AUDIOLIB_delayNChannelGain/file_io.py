# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

from __future__ import print_function
from subprocess import call
from sys import platform

import numpy as np
import os


def write_attributes(f, attributes, stringToWrite):
    f.write("#ifdef WIN32\n")
    f.write(stringToWrite)
    f.write("#else\n")
    f.write(attributes + stringToWrite)
    f.write("#endif\n")
    f.write("{\n")


def write_frames(f, buff, testCase):
    """Writes a frame-major buffer: interleaved (numExecReps * numSamples, numChannels),
    de-interleaved (numChannels, numExecReps * numSamples), one frame after the other."""
    numChannels = testCase["numChannels"]
    numSamples = testCase["numSamples"]
    numExecReps = testCase["numExecReps"]
    if testCase["interleave"]:
        for frame in range(0, numExecReps):
            print("\t// Frame: ", frame, file=f)
            for dimY in range(frame * numSamples, (frame + 1) * numSamples):
                for dimX in range(0, numChannels):
                    print("{:>2}".format(buff[dimY, dimX]), file=f, end=", ")
                print(" ", file=f)
    else:
        for frame in range(0, numExecReps):
            print("\t// Frame: ", frame, file=f)
            for dimY in range(0, numChannels):
                for dimX in range(frame * numSamples, (frame + 1) * numSamples):
                    print("{:>2}".format(buff[dimY, dimX]), file=f, end=", ")
                print(" ", file=f)


def write_rows(f, buff):
    """Writes a 2D buffer row by row."""
    for dimY in range(0, buff.shape[0]):
        for dimX in range(0, buff.shape[1]):
            print("{:>2}".format(buff[dimY, dimX]), file=f, end=", ")
        print(" ", file=f)


def write_header_file(
    in0, delaySize, gain, gainStart, output_buffer, updated_state_buffer, updated_gain_start, testCase, headerFileName
):
    testId = testCase["ID"]
    dType = testCase["dType"]

    attributes = '__attribute__((section(".staticData"))) static '
    outputDir = "../../AUDIOLIB_delayNChannelGain/test_data/"

    # Create directory if it doesn't exist
    os.makedirs(outputDir, exist_ok=True)

    with open(outputDir + headerFileName, "w") as f:
        write_attributes(f, attributes, dType + " " + "staticRefInCase" + str(testId) + "[]=\n")
        write_frames(f, in0, testCase)
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, "uint32_t" + " " + "staticDelaySizeCase" + str(testId) + "[]=\n")
        write_rows(f, np.reshape(delaySize, (1, -1)))
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticGainCase" + str(testId) + "[]=\n")
        write_rows(f, gain)
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticGainStartCase" + str(testId) + "[]=\n")
        write_rows(f, np.reshape(gainStart, (1, -1)))
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticRefOutCase" + str(testId) + "[]=\n")
        write_frames(f, output_buffer, testCase)
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticUpdatedDelayCase" + str(testId) + "[]=\n")
        write_rows(f, updated_state_buffer)
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticUpdatedGainStartCase" + str(testId) + "[]=\n")
        write_rows(f, np.reshape(updated_gain_start, (1, -1)))
        f.write("\n};")
        f.write("\n\n")

    if platform == "linux" or platform == "linux2":
        call(["indent", "-nut", "-i3", "-l100", outputDir + headerFileName])
        call(["rm", "-f", outputDir + headerFileName + "~"])  # remove backup file
