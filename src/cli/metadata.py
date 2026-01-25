"""
FujiCore-CLI - Metadata Management

Handles EXIF metadata extraction and preservation using exiftool.
Preserves original shooting data when exporting processed images.
"""

import subprocess
import json
import logging
import shutil
from typing import Optional, Dict, Any, List
from pathlib import Path

logger = logging.getLogger(__name__)


class MetadataManager:
    """
    Manages image metadata using exiftool

    Provides functionality to:
    - Extract metadata from RAW files
    - Copy metadata to processed outputs
    - Read/write specific EXIF tags
    """

    def __init__(self, exiftool_path: Optional[str] = None):
        """
        Initialize metadata manager

        Args:
            exiftool_path: Path to exiftool executable (auto-detected if not provided)
        """
        if exiftool_path:
            self.exiftool_path = exiftool_path
        else:
            self.exiftool_path = shutil.which("exiftool")

        if not self.exiftool_path:
            logger.warning("exiftool not found in PATH, metadata operations will be limited")

    @property
    def available(self) -> bool:
        """Check if exiftool is available"""
        return self.exiftool_path is not None

    def extract_metadata(self, file_path: str) -> Optional[Dict[str, Any]]:
        """
        Extract all metadata from a file

        Args:
            file_path: Path to image file

        Returns:
            Dictionary of metadata, or None if extraction failed
        """
        if not self.available:
            logger.warning("exiftool not available, cannot extract metadata")
            return None

        try:
            result = subprocess.run(
                [self.exiftool_path, "-json", "-all", file_path],
                capture_output=True,
                text=True,
                check=True
            )

            data = json.loads(result.stdout)
            if data and len(data) > 0:
                return data[0]
            return None

        except subprocess.CalledProcessError as e:
            logger.error(f"exiftool failed: {e.stderr}")
            return None
        except json.JSONDecodeError as e:
            logger.error(f"Failed to parse exiftool output: {e}")
            return None

    def extract_shooting_data(self, file_path: str) -> Optional[Dict[str, Any]]:
        """
        Extract essential shooting data (camera, lens, exposure settings)

        Args:
            file_path: Path to image file

        Returns:
            Dictionary with shooting data
        """
        if not self.available:
            return None

        tags = [
            "Make", "Model", "LensModel", "LensInfo",
            "ExposureTime", "FNumber", "ISO", "FocalLength",
            "DateTimeOriginal", "ExposureCompensation",
            "WhiteBalance", "MeteringMode", "ExposureProgram",
            "Flash", "FocusMode", "ShutterSpeedValue", "ApertureValue"
        ]

        try:
            cmd = [self.exiftool_path, "-json"] + [f"-{tag}" for tag in tags] + [file_path]
            result = subprocess.run(cmd, capture_output=True, text=True, check=True)

            data = json.loads(result.stdout)
            if data and len(data) > 0:
                return data[0]
            return None

        except Exception as e:
            logger.error(f"Failed to extract shooting data: {e}")
            return None

    def copy_metadata(
        self,
        source_path: str,
        dest_path: str,
        exclude_tags: Optional[List[str]] = None
    ) -> bool:
        """
        Copy metadata from source to destination file

        Args:
            source_path: Source file with metadata
            dest_path: Destination file to receive metadata
            exclude_tags: List of tags to exclude from copy

        Returns:
            True if successful
        """
        if not self.available:
            logger.warning("exiftool not available, cannot copy metadata")
            return False

        try:
            cmd = [
                self.exiftool_path,
                "-overwrite_original",
                "-TagsFromFile", source_path
            ]

            # Exclude certain tags (e.g., thumbnail, preview)
            default_excludes = [
                "Thumbnail*", "Preview*", "ThumbnailImage", "PreviewImage"
            ]
            excludes = exclude_tags or default_excludes

            for tag in excludes:
                cmd.append(f"-{tag}=")

            cmd.append("-all:all")
            cmd.append(dest_path)

            result = subprocess.run(cmd, capture_output=True, text=True, check=True)
            return True

        except subprocess.CalledProcessError as e:
            logger.error(f"Failed to copy metadata: {e.stderr}")
            return False

    def write_processing_info(
        self,
        file_path: str,
        recipe_name: str,
        software_version: str = "FujiCore-CLI 1.0"
    ) -> bool:
        """
        Write processing information to file metadata

        Args:
            file_path: Path to processed file
            recipe_name: Name of recipe used
            software_version: Software version string

        Returns:
            True if successful
        """
        if not self.available:
            return False

        try:
            cmd = [
                self.exiftool_path,
                "-overwrite_original",
                f"-Software={software_version}",
                f"-ProcessingSoftware={software_version}",
                f"-UserComment=Processed with FujiCore-CLI recipe: {recipe_name}",
                file_path
            ]

            subprocess.run(cmd, capture_output=True, text=True, check=True)
            return True

        except Exception as e:
            logger.error(f"Failed to write processing info: {e}")
            return False

    def get_camera_model(self, file_path: str) -> Optional[str]:
        """Get camera model from file metadata"""
        if not self.available:
            return None

        try:
            result = subprocess.run(
                [self.exiftool_path, "-Model", "-s", "-s", "-s", file_path],
                capture_output=True,
                text=True,
                check=True
            )
            return result.stdout.strip() or None

        except Exception:
            return None

    def is_fujifilm_xtrans(self, file_path: str) -> bool:
        """
        Check if file is from a Fujifilm X-Trans sensor camera

        Args:
            file_path: Path to RAW file

        Returns:
            True if from X-Trans camera
        """
        model = self.get_camera_model(file_path)
        if not model:
            return False

        # X-Trans III cameras
        xtrans_iii_models = [
            "X-T20", "X-T2", "X-Pro2", "X-E3", "X100F", "X-T30", "X-T3"
        ]

        # X-Trans IV cameras
        xtrans_iv_models = [
            "X-T4", "X-T40", "X-Pro3", "X-S10", "X100V", "X-E4"
        ]

        # X-Trans V cameras
        xtrans_v_models = [
            "X-T5", "X-H2", "X-H2S", "X100VI"
        ]

        all_xtrans = xtrans_iii_models + xtrans_iv_models + xtrans_v_models

        model_upper = model.upper()
        for xtrans_model in all_xtrans:
            if xtrans_model.upper() in model_upper:
                return True

        # Also check for Fujifilm make with X- prefix
        if "FUJI" in model_upper and "X-" in model_upper:
            return True

        return False

    def get_white_balance_info(self, file_path: str) -> Optional[Dict[str, Any]]:
        """
        Extract white balance information from RAW file

        Args:
            file_path: Path to RAW file

        Returns:
            Dictionary with white balance data
        """
        if not self.available:
            return None

        try:
            result = subprocess.run(
                [
                    self.exiftool_path, "-json",
                    "-WhiteBalance", "-ColorTemperature",
                    "-WB_RBLevels", "-WB_RGBLevels",
                    "-RedBalance", "-BlueBalance",
                    file_path
                ],
                capture_output=True,
                text=True,
                check=True
            )

            data = json.loads(result.stdout)
            if data and len(data) > 0:
                return data[0]
            return None

        except Exception as e:
            logger.error(f"Failed to get white balance info: {e}")
            return None


def format_exposure(shutter_speed: float) -> str:
    """
    Format shutter speed as fraction or decimal

    Args:
        shutter_speed: Shutter speed in seconds

    Returns:
        Formatted string (e.g., "1/250" or "2.0s")
    """
    if shutter_speed >= 1:
        return f"{shutter_speed:.1f}s"
    else:
        return f"1/{int(1/shutter_speed)}"


def format_metadata_summary(metadata: Dict[str, Any]) -> str:
    """
    Format metadata as human-readable summary

    Args:
        metadata: Metadata dictionary from extract_shooting_data

    Returns:
        Formatted string summary
    """
    lines = []

    # Camera
    make = metadata.get("Make", "Unknown")
    model = metadata.get("Model", "Unknown")
    lines.append(f"Camera: {make} {model}")

    # Lens
    lens = metadata.get("LensModel") or metadata.get("LensInfo", "Unknown")
    lines.append(f"Lens: {lens}")

    # Exposure
    iso = metadata.get("ISO", "?")
    aperture = metadata.get("FNumber", "?")
    shutter = metadata.get("ExposureTime", 0)
    if isinstance(shutter, (int, float)) and shutter > 0:
        shutter_str = format_exposure(shutter)
    else:
        shutter_str = str(shutter)

    lines.append(f"Exposure: {shutter_str} @ f/{aperture}, ISO {iso}")

    # Focal length
    focal = metadata.get("FocalLength", "?")
    lines.append(f"Focal Length: {focal}")

    # Date
    date = metadata.get("DateTimeOriginal", "Unknown")
    lines.append(f"Date: {date}")

    return "\n".join(lines)
