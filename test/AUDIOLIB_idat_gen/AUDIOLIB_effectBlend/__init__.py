"""
AUDIOLIB_effectBlend kernel module initialization.
This module exposes the class API for the AUDIOLIB_effectBlend kernel.
"""

# Import the class API
from .effectBlend import AUDIOLIB_effectBlend

# Define what should be imported when using "from AUDIOLIB_effectBlend import *"
__all__ = ['AUDIOLIB_effectBlend']
