# Copyright (C) 2026 Texas Instruments Incorporated
#
# SPDX-License-Identifier: Apache-2.0

"""
AUDIOLIB_delayNChannelGain kernel module initialization.
This module exposes the class API for the AUDIOLIB_delayNChannelGain kernel.
"""

# Import the class API
from .delayNChannelGain import AUDIOLIB_delayNChannelGain

# Define what should be imported when using "from AUDIOLIB_delayNChannelGain import *"
__all__ = ["AUDIOLIB_delayNChannelGain"]
