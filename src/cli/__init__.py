"""
FujiCore-CLI - High-performance RAW processor for Fujifilm X-T20

This package provides film simulation injection for X-Trans III sensor
RAW files, supporting modern film looks like Classic Negative on
older camera hardware.
"""

__version__ = "1.0.0"
__author__ = "FujiCore Team"

from .recipe import Recipe, RecipeManager
from .processor import RAWProcessor
from .metadata import MetadataManager

__all__ = [
    "Recipe",
    "RecipeManager",
    "RAWProcessor",
    "MetadataManager",
    "__version__",
]
