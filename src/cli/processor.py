"""
FujiCore-CLI - RAW Processor

High-level Python interface for the C++ processing engine.
Handles batch processing, parallel execution, and progress reporting.
"""

import os
import sys
import logging
from pathlib import Path
from typing import Optional, List, Callable, Dict, Any
from dataclasses import dataclass
from concurrent.futures import ProcessPoolExecutor, as_completed
import multiprocessing

from .recipe import Recipe

logger = logging.getLogger(__name__)

# Try to import native engine
try:
    from . import fujicore_native as native
    NATIVE_AVAILABLE = True
except ImportError:
    try:
        import fujicore_native as native
        NATIVE_AVAILABLE = True
    except ImportError:
        NATIVE_AVAILABLE = False
        logger.warning("Native engine not available, using fallback mode")


@dataclass
class ProcessingOptions:
    """Options for RAW processing"""
    output_format: str = "tiff"         # tiff, jpeg
    output_bits: int = 16               # 8 or 16 (for TIFF)
    jpeg_quality: int = 95              # 1-100
    preserve_metadata: bool = True      # Copy EXIF to output
    overwrite: bool = False             # Overwrite existing files
    suffix: str = ""                    # Output filename suffix


@dataclass
class ProcessingResult:
    """Result of processing a single file"""
    input_path: str
    output_path: str
    success: bool
    error_message: str = ""
    processing_time_ms: float = 0.0
    metadata: Optional[Dict[str, Any]] = None


ProgressCallback = Callable[[str, str, float], None]


class RAWProcessor:
    """
    High-level RAW file processor

    Wraps the native C++ engine and provides:
    - Single file processing
    - Batch processing with parallelism
    - Progress callbacks
    - Metadata preservation
    """

    SUPPORTED_EXTENSIONS = {".raf", ".dng", ".raw", ".arw", ".cr2", ".cr3", ".nef"}

    def __init__(self, recipe: Optional[Recipe] = None):
        """
        Initialize processor

        Args:
            recipe: Optional recipe to use for processing
        """
        self.recipe = recipe
        self._progress_callback: Optional[ProgressCallback] = None

        if NATIVE_AVAILABLE:
            self._native_processor = native.FujiCoreProcessor()
        else:
            self._native_processor = None

    def set_recipe(self, recipe: Recipe) -> None:
        """Set the processing recipe"""
        self.recipe = recipe

        if self._native_processor and NATIVE_AVAILABLE:
            # Convert Python recipe to native format
            native_recipe = self._convert_recipe_to_native(recipe)
            self._native_processor.set_recipe(native_recipe)

            # Load LUT if specified
            if recipe.lut_path and os.path.exists(recipe.lut_path):
                self._native_processor.load_lut(recipe.lut_path)

    def set_progress_callback(self, callback: ProgressCallback) -> None:
        """
        Set progress callback

        Args:
            callback: Function(filename, stage, progress) called during processing
        """
        self._progress_callback = callback

    def _convert_recipe_to_native(self, recipe: Recipe) -> "native.Recipe":
        """Convert Python Recipe to native Recipe object"""
        if not NATIVE_AVAILABLE:
            raise RuntimeError("Native engine not available")

        nr = native.Recipe()
        nr.name = recipe.recipe_name
        nr.base_emulation = recipe.base_emulation
        nr.lut_path = recipe.lut_path or ""
        nr.saturation = recipe.saturation

        # White balance
        nr.white_balance = native.WhiteBalance(
            float(recipe.white_balance.kelvin),
            float(recipe.white_balance.red_shift),
            float(recipe.white_balance.blue_shift)
        )

        # Tone curve
        nr.tone_curve = native.ToneCurve()
        nr.tone_curve.highlight_tone = float(recipe.tone_curve.highlight_tone)
        nr.tone_curve.shadow_tone = float(recipe.tone_curve.shadow_tone)
        nr.tone_curve.contrast = float(recipe.tone_curve.contrast)

        # Grain
        nr.grain = native.GrainParams()
        nr.grain.enabled = recipe.grain.enabled

        strength_map = {
            "weak": native.GrainStrength.WEAK,
            "weak_large": native.GrainStrength.WEAK_LARGE,
            "strong": native.GrainStrength.STRONG,
            "strong_large": native.GrainStrength.STRONG_LARGE
        }
        nr.grain.strength = strength_map.get(
            recipe.grain.strength.lower(),
            native.GrainStrength.WEAK
        )

        # Color channels
        nr.color_red = float(recipe.color_channels.red)
        nr.color_orange = float(recipe.color_channels.orange)
        nr.color_yellow = float(recipe.color_channels.yellow)
        nr.color_green = float(recipe.color_channels.green)
        nr.color_cyan = float(recipe.color_channels.cyan)
        nr.color_blue = float(recipe.color_channels.blue)
        nr.color_purple = float(recipe.color_channels.purple)

        return nr

    def process_file(
        self,
        input_path: str,
        output_path: Optional[str] = None,
        options: Optional[ProcessingOptions] = None
    ) -> ProcessingResult:
        """
        Process a single RAW file

        Args:
            input_path: Path to input RAW file
            output_path: Optional output path (auto-generated if not provided)
            options: Processing options

        Returns:
            ProcessingResult with status and metadata
        """
        if options is None:
            options = ProcessingOptions()

        # Validate input
        input_path = os.path.abspath(input_path)
        if not os.path.exists(input_path):
            return ProcessingResult(
                input_path=input_path,
                output_path="",
                success=False,
                error_message=f"Input file not found: {input_path}"
            )

        # Check extension
        ext = Path(input_path).suffix.lower()
        if ext not in self.SUPPORTED_EXTENSIONS:
            return ProcessingResult(
                input_path=input_path,
                output_path="",
                success=False,
                error_message=f"Unsupported file format: {ext}"
            )

        # Generate output path if not provided
        if output_path is None:
            output_ext = ".tiff" if options.output_format == "tiff" else ".jpg"
            stem = Path(input_path).stem
            if options.suffix:
                stem = f"{stem}_{options.suffix}"
            output_path = str(Path(input_path).parent / f"{stem}{output_ext}")

        # Check if output exists
        if os.path.exists(output_path) and not options.overwrite:
            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=False,
                error_message=f"Output file exists: {output_path}"
            )

        # Check if recipe is set
        if self.recipe is None:
            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=False,
                error_message="No recipe set"
            )

        # Process using native engine
        if self._native_processor and NATIVE_AVAILABLE:
            return self._process_native(input_path, output_path, options)
        else:
            return self._process_fallback(input_path, output_path, options)

    def _process_native(
        self,
        input_path: str,
        output_path: str,
        options: ProcessingOptions
    ) -> ProcessingResult:
        """Process file using native C++ engine"""
        filename = Path(input_path).name

        try:
            # Set up progress callback
            if self._progress_callback:
                def native_callback(stage: str, progress: float):
                    self._progress_callback(filename, stage, progress)
                self._native_processor.set_progress_callback(native_callback)

            # Load RAW file
            if not self._native_processor.load_raw(input_path):
                return ProcessingResult(
                    input_path=input_path,
                    output_path=output_path,
                    success=False,
                    error_message="Failed to load RAW file"
                )

            # Process
            result = self._native_processor.process()

            if not result.success:
                return ProcessingResult(
                    input_path=input_path,
                    output_path=output_path,
                    success=False,
                    error_message=result.error_message
                )

            # Export
            if options.output_format == "tiff":
                success = self._native_processor.export_tiff(
                    output_path, options.output_bits
                )
            else:
                success = self._native_processor.export_jpeg(
                    output_path, options.jpeg_quality
                )

            if not success:
                return ProcessingResult(
                    input_path=input_path,
                    output_path=output_path,
                    success=False,
                    error_message="Failed to export file"
                )

            # Get metadata
            metadata = self._native_processor.get_metadata()
            meta_dict = {
                "camera_model": metadata.camera_model,
                "iso": metadata.iso,
                "shutter_speed": metadata.shutter_speed,
                "aperture": metadata.aperture,
                "focal_length": metadata.focal_length
            }

            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=True,
                processing_time_ms=result.processing_time_ms,
                metadata=meta_dict
            )

        except Exception as e:
            logger.exception(f"Error processing {input_path}")
            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=False,
                error_message=str(e)
            )

    def _process_fallback(
        self,
        input_path: str,
        output_path: str,
        options: ProcessingOptions
    ) -> ProcessingResult:
        """
        Fallback processing using rawpy/numpy

        Used when native engine is not available.
        """
        try:
            import rawpy
            import numpy as np
            from PIL import Image

            filename = Path(input_path).name

            if self._progress_callback:
                self._progress_callback(filename, "Loading RAW", 0.0)

            # Load RAW with rawpy
            with rawpy.imread(input_path) as raw:
                if self._progress_callback:
                    self._progress_callback(filename, "Demosaicing", 0.3)

                # Process to RGB
                rgb = raw.postprocess(
                    demosaic_algorithm=rawpy.DemosaicAlgorithm.AHD,
                    output_bps=16,
                    use_camera_wb=True,
                    no_auto_bright=True
                )

            if self._progress_callback:
                self._progress_callback(filename, "Applying recipe", 0.6)

            # Apply basic recipe adjustments
            rgb_float = rgb.astype(np.float32) / 65535.0

            # Saturation
            if self.recipe and self.recipe.saturation != 1.0:
                lum = 0.2126 * rgb_float[:,:,0] + 0.7152 * rgb_float[:,:,1] + 0.0722 * rgb_float[:,:,2]
                lum = lum[:,:,np.newaxis]
                rgb_float = lum + (rgb_float - lum) * self.recipe.saturation

            # Clamp and convert
            rgb_float = np.clip(rgb_float, 0, 1)

            if self._progress_callback:
                self._progress_callback(filename, "Exporting", 0.9)

            # Export
            if options.output_format == "tiff" and options.output_bits == 16:
                rgb_out = (rgb_float * 65535).astype(np.uint16)
            else:
                rgb_out = (rgb_float * 255).astype(np.uint8)

            img = Image.fromarray(rgb_out)

            if options.output_format == "jpeg":
                img.save(output_path, "JPEG", quality=options.jpeg_quality)
            else:
                img.save(output_path, "TIFF")

            if self._progress_callback:
                self._progress_callback(filename, "Complete", 1.0)

            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=True,
                processing_time_ms=0.0
            )

        except ImportError as e:
            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=False,
                error_message=f"Missing dependency: {e}"
            )
        except Exception as e:
            return ProcessingResult(
                input_path=input_path,
                output_path=output_path,
                success=False,
                error_message=str(e)
            )

    def process_batch(
        self,
        input_paths: List[str],
        output_dir: Optional[str] = None,
        options: Optional[ProcessingOptions] = None,
        max_workers: Optional[int] = None
    ) -> List[ProcessingResult]:
        """
        Process multiple RAW files in parallel

        Args:
            input_paths: List of input file paths
            output_dir: Optional output directory (uses input dir if not provided)
            options: Processing options
            max_workers: Maximum parallel workers (defaults to CPU count)

        Returns:
            List of ProcessingResult for each file
        """
        if options is None:
            options = ProcessingOptions()

        if max_workers is None:
            max_workers = multiprocessing.cpu_count()

        results = []

        # Prepare output paths
        tasks = []
        for input_path in input_paths:
            if output_dir:
                ext = ".tiff" if options.output_format == "tiff" else ".jpg"
                stem = Path(input_path).stem
                if options.suffix:
                    stem = f"{stem}_{options.suffix}"
                output_path = os.path.join(output_dir, f"{stem}{ext}")
            else:
                output_path = None

            tasks.append((input_path, output_path))

        # Process in parallel
        # Note: For true parallelism with the native engine,
        # each worker would need its own FujiCoreProcessor instance
        with ProcessPoolExecutor(max_workers=max_workers) as executor:
            futures = {}

            for input_path, output_path in tasks:
                future = executor.submit(
                    self._process_single_task,
                    input_path,
                    output_path,
                    self.recipe,
                    options
                )
                futures[future] = input_path

            for future in as_completed(futures):
                input_path = futures[future]
                try:
                    result = future.result()
                    results.append(result)
                except Exception as e:
                    results.append(ProcessingResult(
                        input_path=input_path,
                        output_path="",
                        success=False,
                        error_message=str(e)
                    ))

        return results

    @staticmethod
    def _process_single_task(
        input_path: str,
        output_path: Optional[str],
        recipe: Recipe,
        options: ProcessingOptions
    ) -> ProcessingResult:
        """Static method for parallel processing"""
        processor = RAWProcessor(recipe)
        return processor.process_file(input_path, output_path, options)

    def find_raw_files(self, directory: str, recursive: bool = True) -> List[str]:
        """
        Find all RAW files in a directory

        Args:
            directory: Directory to search
            recursive: Search subdirectories

        Returns:
            List of RAW file paths
        """
        files = []
        path = Path(directory)

        pattern = "**/*" if recursive else "*"
        for ext in self.SUPPORTED_EXTENSIONS:
            files.extend(str(p) for p in path.glob(f"{pattern}{ext}"))
            files.extend(str(p) for p in path.glob(f"{pattern}{ext.upper()}"))

        return sorted(files)
