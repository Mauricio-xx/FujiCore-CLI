#!/usr/bin/env python3
"""
FujiCore-CLI Setup Script

Builds and installs the FujiCore-CLI package including:
- Python CLI and recipe orchestrator
- C++ native processing engine (optional, via CMake)

For development installation:
    pip install -e .[dev]

For full installation with all dependencies:
    pip install .[full]
"""

import os
import sys
import subprocess
from pathlib import Path

from setuptools import setup, find_packages
from setuptools.command.build_ext import build_ext
from setuptools.command.install import install


class CMakeBuild(build_ext):
    """Custom build command for CMake-based C++ extension"""

    def run(self):
        # Check for CMake
        try:
            subprocess.check_output(["cmake", "--version"])
        except OSError:
            print("WARNING: CMake not found, native engine will not be built")
            print("         Install CMake and LibRaw for native acceleration")
            return

        # Check for LibRaw
        try:
            subprocess.check_output(["pkg-config", "--exists", "libraw"])
        except (OSError, subprocess.CalledProcessError):
            print("WARNING: LibRaw not found, native engine will not be built")
            print("         Install libraw-dev for native acceleration")
            return

        # Build directory
        build_dir = Path(self.build_temp).resolve()
        build_dir.mkdir(parents=True, exist_ok=True)

        # Source directory
        source_dir = Path(__file__).parent.resolve()

        # CMake configure
        cmake_args = [
            f"-DCMAKE_BUILD_TYPE=Release",
            f"-DFUJICORE_BUILD_PYTHON=ON",
            f"-DPYTHON_EXECUTABLE={sys.executable}",
        ]

        # Configure
        subprocess.check_call(
            ["cmake", str(source_dir)] + cmake_args,
            cwd=build_dir
        )

        # Build
        subprocess.check_call(
            ["cmake", "--build", ".", "--config", "Release", "-j"],
            cwd=build_dir
        )

        # Find and copy the built module
        for pattern in ["fujicore_native*.so", "fujicore_native*.pyd"]:
            for module in build_dir.glob(f"**/{pattern}"):
                # Copy to source directory for development
                target = source_dir / "src" / "cli" / module.name
                if module != target:
                    import shutil
                    shutil.copy2(module, target)
                    print(f"Installed native module: {target}")
                break


class CustomInstall(install):
    """Custom install command that builds C++ extension first"""

    def run(self):
        # Try to build native extension
        self.run_command("build_ext")
        install.run(self)


# Read README for long description
readme_path = Path(__file__).parent / "README.md"
long_description = ""
if readme_path.exists():
    long_description = readme_path.read_text(encoding="utf-8")


setup(
    name="fujicore-cli",
    version="1.0.0",
    description="High-performance RAW processor for Fujifilm X-Trans III cameras",
    long_description=long_description,
    long_description_content_type="text/markdown",
    author="FujiCore Team",
    license="MIT",
    packages=find_packages(),
    package_dir={"": "."},
    python_requires=">=3.9",
    install_requires=[
        "numpy>=1.20.0",
        "Pillow>=9.0.0",
    ],
    extras_require={
        "dev": [
            "pytest>=7.0.0",
            "pytest-cov>=4.0.0",
            "black>=23.0.0",
            "mypy>=1.0.0",
        ],
        "fallback": [
            "rawpy>=0.18.0",
        ],
        "full": [
            "rawpy>=0.18.0",
            "imageio>=2.25.0",
            "tqdm>=4.65.0",
        ],
    },
    entry_points={
        "console_scripts": [
            "fujicore=src.cli.main:main",
        ],
    },
    cmdclass={
        "build_ext": CMakeBuild,
        "install": CustomInstall,
    },
    include_package_data=True,
    package_data={
        "": ["*.json", "*.cube", "*.png"],
    },
    classifiers=[
        "Development Status :: 4 - Beta",
        "Environment :: Console",
        "Intended Audience :: End Users/Desktop",
        "License :: OSI Approved :: MIT License",
        "Operating System :: POSIX :: Linux",
        "Programming Language :: Python :: 3",
        "Programming Language :: Python :: 3.9",
        "Programming Language :: Python :: 3.10",
        "Programming Language :: Python :: 3.11",
        "Programming Language :: C++",
        "Topic :: Multimedia :: Graphics :: Graphics Conversion",
    ],
)
