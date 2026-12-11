# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

"""
AUDIOLIB_smoothedDelayMixer kernel module initialization.
This module exposes the class API for the AUDIOLIB_smoothedDelayMixer kernel.
"""

# Import the class API
from .smoothedDelayMixer import AUDIOLIB_smoothedDelayMixer

# Define what should be imported when using "from AUDIOLIB_smoothedDelayMixer import *"
__all__ = ["AUDIOLIB_smoothedDelayMixer"]
