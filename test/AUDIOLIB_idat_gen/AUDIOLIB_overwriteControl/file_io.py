# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

from __future__ import print_function
from subprocess import call
from sys import platform
from shutil import which

import numpy as np


def write_attributes(f, attributes, stringToWrite):
    f.write("#ifdef WIN32\n")
    f.write(stringToWrite)
    f.write("#else\n")
    f.write(attributes + stringToWrite)
    f.write("#endif\n")
    f.write("{\n")


def format_value(val, dType):
    """Floats are written as exact hex-free decimals with 9 digits so float32 round-trips"""
    if dType[0] == "f":
        return "{:.9e}f".format(float(val))
    return "{:d}".format(int(val))


def write_array(f, attributes, name, arr, dType, rowLen):
    write_attributes(f, attributes, dType + " " + name + "[]=\n")
    flat = np.asarray(arr).reshape(-1)
    for i, v in enumerate(flat):
        print(format_value(v, dType), file=f, end=", ")
        if (i + 1) % rowLen == 0:
            print(" ", file=f)
    f.write("\n};")
    f.write("\n\n")


def write_header_file(in0, overwrite, value, out, testCase, headerFileName):
    testId = testCase["ID"]
    dType = testCase["dType"]
    inChannels = testCase["inChannels"]
    inSamples = testCase["inSamples"]
    isInterleave = testCase["isInterleave"]

    attributes = '__attribute__((section(".staticData"))) static '
    outputDir = "../../AUDIOLIB_overwriteControl/test_data/"
    rowLen = inChannels if isInterleave == 1 else inSamples

    with open(outputDir + headerFileName, "w") as f:
        write_array(f, attributes, "staticRefIn0Case" + str(testId), in0, dType, rowLen)
        write_array(f, attributes, "staticRefIn1Case" + str(testId), overwrite, "int32_t", inChannels)
        write_array(f, attributes, "staticRefIn2Case" + str(testId), value, "float", inChannels)
        write_array(f, attributes, "staticRefOutCase" + str(testId), out, dType, rowLen)

    # formatting is optional: skipped where indent is not installed
    if (platform == "linux" or platform == "linux2") and which("indent"):
        call(["indent", "-nut", "-i3", "-l100", outputDir + headerFileName])
        call(["rm", "-f", outputDir + headerFileName + "~"])
