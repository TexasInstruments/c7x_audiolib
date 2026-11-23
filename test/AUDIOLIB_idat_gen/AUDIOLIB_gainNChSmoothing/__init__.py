# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

"""
AUDIOLIB_gainNChSmoothing kernel module initialization.
This module exposes the class API for the AUDIOLIB_gainNChSmoothing kernel.
"""

# Import the class API
from .gainNChSmoothing import AUDIOLIB_gainNChSmoothing

# Define what should be imported when using "from AUDIOLIB_gainNChSmoothing import *"
__all__ = ['AUDIOLIB_gainNChSmoothing']
