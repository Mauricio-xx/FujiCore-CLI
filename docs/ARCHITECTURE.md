# FujiCore-CLI Architecture

## Overview

FujiCore-CLI is designed as a hybrid C++/Python application that maximizes performance for computationally intensive RAW processing while providing a user-friendly Python CLI.

## System Components

### 1. C++ Processing Engine (`src/engine/`)

The core processing engine is implemented in C++ for maximum performance.

#### 1.1 Common Types (`common/types.hpp`)

Defines the fundamental data structures:
- `RGBPixel`: 32-bit float RGB values
- `ImageBuffer`: Pixel data storage with accessors
- `XTransColor`: X-Trans CFA color enumeration
- `Recipe`: Complete processing recipe structure
- `RAWMetadata`: Extracted EXIF data

#### 1.2 Color Profiles (`common/color_profiles.hpp`)

Implements camera-specific color transformations:
- Camera RGB to XYZ matrices for X-T20
- XYZ to ProPhoto RGB conversion
- ProPhoto RGB to sRGB output conversion
- Film simulation base characteristics

#### 1.3 RCD Demosaicing Engine (`demosaic/rcd_demosaic.hpp`)

Implements Ratio Coherent Demosaicing for X-Trans III:

```
Input: Raw 16-bit sensor data (single channel)
       │
       ▼
┌─────────────────────────────────────┐
│  Extract CFA Values                 │
│  (R/G/B separated by pattern)       │
└─────────────────────────────────────┘
       │
       ▼
┌─────────────────────────────────────┐
│  Interpolate Green Channel          │
│  (Directional gradient-based)       │
└─────────────────────────────────────┘
       │
       ▼
┌─────────────────────────────────────┐
│  Interpolate Red/Blue               │
│  (Using color ratios to green)      │
└─────────────────────────────────────┘
       │
       ▼
┌─────────────────────────────────────┐
│  Refine Colors                      │
│  (Local ratio averaging)            │
└─────────────────────────────────────┘
       │
       ▼
Output: 32-bit float RGB image
```

Key optimizations:
- Vectorizable inner loops
- Cache-friendly memory access patterns
- Minimal temporary allocations

#### 1.4 3D LUT Processor (`lut/lut_processor.hpp`)

High-performance LUT application:

- Trilinear interpolation for smooth color transitions
- SIMD-optimized paths (SSE2/AVX2 when available)
- Support for .cube file format
- Tone curve processor with sigmoid contrast

The trilinear interpolation:
```
For each pixel (r, g, b):
  1. Normalize to LUT domain [0, 1]
  2. Scale to LUT coordinates
  3. Find 8 surrounding cube vertices
  4. Interpolate along R axis (4 lerps)
  5. Interpolate along G axis (2 lerps)
  6. Interpolate along B axis (1 lerp)
```

#### 1.5 Grain Engine (`grain/grain_engine.hpp`)

Procedural film grain generation:

- Perlin noise base for organic patterns
- Fractional Brownian motion (FBM) for multi-scale detail
- Luminosity-based intensity modulation:
  - Grain strongest in midtones
  - Reduced in shadows and highlights
  - Matches real film behavior

Film presets based on community research:
- Kodak Gold 200: Fine, low intensity
- Kodak Tri-X: Strong, medium size
- Fuji Acros: Very fine B&W grain
- Ilford HP5: Prominent, large

### 2. Python CLI Layer (`src/cli/`)

#### 2.1 Recipe Management (`recipe.py`)

`Recipe` dataclass with:
- White balance settings (Kelvin, red/blue shift)
- Tone curve parameters
- Grain configuration
- Color channel adjustments
- JSON serialization/deserialization

`RecipeManager`:
- Loads recipes from JSON files
- Provides built-in recipe collection
- Search by name/description
- .dtstyle parser (Darktable format)

#### 2.2 Processor (`processor.py`)

`RAWProcessor` class:
- Wraps native C++ engine via pybind11
- Fallback to rawpy when native unavailable
- Batch processing with ProcessPoolExecutor
- Progress callback system

Processing flow:
```python
processor = RAWProcessor(recipe)
processor.set_progress_callback(callback)
result = processor.process_file(input_path, output_path, options)
```

#### 2.3 Metadata Management (`metadata.py`)

`MetadataManager`:
- exiftool integration
- Extract shooting data from RAW
- Copy metadata to output files
- Write processing information

#### 2.4 CLI Interface (`main.py`)

argparse-based CLI with:
- Shorthand mode: `--src --recipe --out`
- Subcommands: `process`, `recipes`, `info`
- Progress bar display
- Parallel worker configuration

### 3. Build System

#### CMake (`CMakeLists.txt`)

C++ build configuration:
- LibRaw integration (required)
- libtiff/libjpeg (optional)
- OpenMP parallelization
- pybind11 Python bindings
- SIMD feature detection

#### Python (`setup.py`, `pyproject.toml`)

Python package configuration:
- Custom CMakeBuild command
- Optional native engine build
- Entry point for `fujicore` command

## Data Flow

```
┌───────────────┐
│   .RAF File   │
└───────┬───────┘
        │
        ▼
┌───────────────┐
│    LibRaw     │ ─── Extract metadata
└───────┬───────┘
        │ Raw sensor data (16-bit)
        ▼
┌───────────────┐
│ RCD Demosaic  │ ─── X-Trans pattern aware
└───────┬───────┘
        │ RGB (32-bit float)
        ▼
┌───────────────┐
│ White Balance │ ─── Recipe WB + camera WB
└───────┬───────┘
        │
        ▼
┌───────────────┐
│ Color Profile │ ─── Camera RGB → ProPhoto RGB
└───────┬───────┘
        │
        ▼
┌───────────────┐
│  Saturation   │ ─── Luminance-preserving
└───────┬───────┘
        │
        ▼
┌───────────────┐
│   3D LUT      │ ─── Film emulation
└───────┬───────┘
        │
        ▼
┌───────────────┐
│  Tone Curve   │ ─── Sigmoid contrast
└───────┬───────┘
        │
        ▼
┌───────────────┐
│  Film Grain   │ ─── Luminosity-based
└───────┬───────┘
        │
        ▼
┌───────────────┐
│ Color Output  │ ─── ProPhoto → sRGB + gamma
└───────┬───────┘
        │
        ▼
┌───────────────┐
│ TIFF / JPEG   │ ─── With metadata
└───────────────┘
```

## Threading Model

- **Native engine**: OpenMP for image processing loops
- **Python batch**: ProcessPoolExecutor for file-level parallelism
- Each worker process has its own FujiCoreProcessor instance

## Extension Points

### Adding New Film Simulations

1. Create .cube LUT file (e.g., from Darktable/RawTherapee)
2. Add JSON recipe in `recipes/`
3. Define grain and tone characteristics

### Adding New Demosaic Algorithms

1. Implement in `src/engine/demosaic/`
2. Follow `RCDDemosaicEngine` interface
3. Register in processor

### Adding New Output Formats

1. Implement export method in `fujicore_processor.cpp`
2. Add format option to CLI
3. Handle in processor.py

## Performance Considerations

### Memory Usage

- One image buffer per processing stage
- Peak: ~3x raw file size for 24MP image
- Batch processing: memory per worker process

### CPU Optimization

- SIMD for LUT interpolation
- OpenMP for parallel pixel processing
- Cache-friendly access patterns

### I/O Optimization

- LibRaw memory-mapped file reading
- Streaming TIFF writing (row by row)
