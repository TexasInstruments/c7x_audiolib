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


def write_frames(f, buff, testCase, numChannels):
    """Writes a frame-major buffer: interleaved (numExecReps * numSamples, numChannels),
    de-interleaved (numChannels, numExecReps * numSamples), one frame after the other."""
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


def write_path_array(f, attributes, ctype, name, values):
    """Writes one value per path (inChannels * outChannels, output-major)."""
    write_attributes(f, attributes, ctype + " " + name + "[]=\n")
    for value in values:
        print("{:>2}".format(value), file=f, end=", ")
    f.write("\n};")
    f.write("\n\n")


def write_header_file(
    in0,
    delaySize,
    targetDelay,
    gainInit,
    targetGain,
    output_buffer,
    updated_state_buffer,
    testCase,
    headerFileName,
    delayBuffSize,
):
    testId = testCase["ID"]
    inChannels = testCase["inChannels"]
    outChannels = testCase["outChannels"]
    dType = testCase["dType"]

    attributes = '__attribute__((section(".staticData"))) static '
    outputDir = "../../AUDIOLIB_smoothedDelayMixer/test_data/"

    # Create directory if it doesn't exist
    os.makedirs(outputDir, exist_ok=True)

    with open(outputDir + headerFileName, "w") as f:
        write_attributes(f, attributes, dType + " " + "staticRefInCase" + str(testId) + "[]=\n")
        write_frames(f, in0, testCase, inChannels)
        f.write("\n};")
        f.write("\n\n")

        write_path_array(f, attributes, "uint32_t", "staticDelaySizeCase" + str(testId), delaySize)
        write_path_array(f, attributes, "uint32_t", "staticTargetDelayCase" + str(testId), targetDelay)
        write_path_array(f, attributes, "float", "staticGainInitCase" + str(testId), gainInit)
        write_path_array(f, attributes, "float", "staticTargetGainCase" + str(testId), targetGain)

        write_attributes(f, attributes, dType + " " + "staticRefOutCase" + str(testId) + "[]=\n")
        write_frames(f, output_buffer, testCase, outChannels)
        f.write("\n};")
        f.write("\n\n")

        write_attributes(f, attributes, dType + " " + "staticUpdatedDelayCase" + str(testId) + "[]=\n")
        for dimY in range(0, inChannels):
            for dimX in range(0, delayBuffSize):
                print("{:>2}".format(updated_state_buffer[dimY, dimX]), file=f, end=", ")
            print(" ", file=f)
        f.write("\n};")
        f.write("\n\n")

    if platform == "linux" or platform == "linux2":
        call(["indent", "-nut", "-i3", "-l100", outputDir + headerFileName])
        call(["rm", "-f", outputDir + headerFileName + "~"])  # remove backup file
