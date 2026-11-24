# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

"""
AUDIOLIB_smoothedDelayNChannel kernel module initialization.
This module exposes the class API for the AUDIOLIB_smoothedDelayNChannel kernel.
"""

# Import the class API
from .smoothedDelayNChannel import AUDIOLIB_smoothedDelayNChannel

# Define what should be imported when using "from AUDIOLIB_smoothedDelayNChannel import *"
__all__ = ["AUDIOLIB_smoothedDelayNChannel"]
