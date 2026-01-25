# FujiCore-CLI

High-performance RAW processor for Fujifilm X-Trans III sensor cameras (X-T20, X-T2, X-Pro2, etc.).

**Inject modern film simulations into older Fujifilm cameras** - apply looks like Classic Negative, which aren't natively available on X-Trans III hardware, through mathematical processing in a 32-bit linear color pipeline.

## Features

- **RCD Demosaicing**: Optimized Ratio Coherent Demosaicing algorithm specifically tuned for X-Trans III sensor pattern
- **Film Simulation Injection**: Apply Classic Negative, Eterna, and custom film looks to cameras that don't support them natively
- **3D LUT Processing**: Support for .cube and HaldCLUT formats in ProPhoto RGB color space
- **Authentic Film Grain**: Luminosity-based procedural grain engine matching real film characteristics
- **Sigmoid Tone Curves**: Film-like highlight rolloff and shadow response
- **Batch Processing**: Parallel processing using all available CPU cores
- **Metadata Preservation**: Full EXIF data preservation via exiftool integration

## Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                        FujiCore-CLI                             │
├─────────────────────────────────────────────────────────────────┤
│  Python CLI Layer                                               │
│  ├── Recipe Orchestrator (JSON-based recipes)                   │
│  ├── Batch Processing (multiprocessing)                         │
│  └── Metadata Management (exiftool integration)                 │
├─────────────────────────────────────────────────────────────────┤
│  C++ Processing Engine                                          │
│  ├── RCD Demosaic Engine (X-Trans III optimized)                │
│  ├── 3D LUT Processor (SIMD-optimized trilinear interpolation)  │
│  ├── Grain Engine (Perlin noise, luminosity-based)              │
│  └── Color Pipeline (32-bit float, ProPhoto RGB)                │
├─────────────────────────────────────────────────────────────────┤
│  LibRaw │ libtiff │ libjpeg │ OpenMP                            │
└─────────────────────────────────────────────────────────────────┘
```

## Installation

### Prerequisites

**Linux (Ubuntu/Debian)**:
```bash
sudo apt-get update
sudo apt-get install -y \
    build-essential cmake pkg-config \
    libraw-dev libtiff-dev libjpeg-dev \
    python3-dev python3-pip \
    exiftool
```

**Linux (Fedora/RHEL)**:
```bash
sudo dnf install -y \
    gcc-c++ cmake pkgconfig \
    LibRaw-devel libtiff-devel libjpeg-devel \
    python3-devel python3-pip \
    perl-Image-ExifTool
```

### Install FujiCore-CLI

```bash
# Clone the repository
git clone https://github.com/fujicore/fujicore-cli.git
cd fujicore-cli

# Install Python package (includes native engine build)
pip install -e .[full]

# Or for basic installation without optional dependencies
pip install -e .
```

### Manual C++ Build (Optional)

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

## Quick Start

### Process a Single File

```bash
fujicore --src photo.RAF --recipe kodak_gold_200 --out processed.tiff
```

### Batch Process a Directory

```bash
fujicore --src ~/photos/raw --recipe classic_cuban_negative --grain strong --out ~/exports
```

### List Available Recipes

```bash
fujicore recipes list
```

### Show Recipe Details

```bash
fujicore recipes show classic_cuban_negative
```

## Command Reference

```
fujicore [OPTIONS] [COMMAND]

Options:
  --src PATH            Source RAW file or directory
  --recipe NAME         Recipe name to apply
  --out PATH            Output file or directory
  --grain LEVEL         Override grain (off, weak, weak_large, strong, strong_large)
  --format FORMAT       Output format: tiff, jpeg (default: tiff)
  --bits N              Bits per sample for TIFF: 8, 16 (default: 16)
  --quality N           JPEG quality 1-100 (default: 95)
  --parallel N          Number of parallel workers
  --overwrite           Overwrite existing output files
  --no-metadata         Don't preserve original EXIF metadata
  -v, --verbose         Enable verbose output
  -q, --quiet           Suppress non-error output
  -V, --version         Show version

Commands:
  process               Process RAW files
  recipes list          List available recipes
  recipes show NAME     Show recipe details
  recipes export NAME   Export recipe to JSON file
  info FILE             Show RAW file metadata
```

## Recipes

### Built-in Film Simulations

| Recipe | Base | Description |
|--------|------|-------------|
| `classic_cuban_negative` | Classic Chrome | Warm nostalgic look, lifted shadows |
| `kodak_gold_200` | Provia | Consumer film, warm tones, fine grain |
| `kodak_royal_gold` | Velvia | High saturation, punchy colors |
| `fuji_pro_400h` | Astia | Professional portrait, soft pastels |
| `kodak_portra_400` | Pro Neg Std | Natural skin tones, professional |
| `eterna_cinema` | Eterna | Flat, muted, for color grading |
| `acros_street` | Acros | High contrast B&W, street photography |
| `classic_chrome_enhanced` | Classic Chrome | Enhanced with lifted shadows |

### Custom Recipes

Create custom recipes in JSON format:

```json
{
  "recipe_name": "My_Custom_Look",
  "base_emulation": "Classic_Chrome",
  "lut_path": "assets/luts/my_lut.cube",
  "color_adjustments": {
    "white_balance": {"kelvin": 6500, "red_shift": 2, "blue_shift": -3},
    "saturation": 1.1,
    "highlight_tone": -1,
    "shadow_tone": 2
  },
  "grain": {
    "enabled": true,
    "strength": "weak",
    "size": "small"
  }
}
```

Load custom recipes with:
```bash
fujicore --recipes-dir ~/my-recipes --src photo.RAF --recipe my_custom_look
```

## Sourcing LUTs and Profiles

The community maintains film emulation profiles in these repositories:

- **[t3mujinpack](https://github.com/t3mujinpack/t3mujinpack)**: Kodak Gold, Royal Gold, Fuji Pro 400H
- **[Fujifilm-Auto-Settings](https://github.com/bastibe/Fujifilm-Auto-Settings)**: Base color matrices, simulation analysis
- **[RawTherapee HaldCLUTs](https://rawpedia.rawtherapee.com/Film_Simulation)**: HaldCLUT .png files
- **[dtstyle.net](https://dtstyle.net)**: Darktable .dtstyle files (XML)
- **[Pixls.us](https://discuss.pixls.us)**: Community algorithms and research

## Technical Details

### Processing Pipeline

1. **RAW Loading**: LibRaw extracts raw sensor data and metadata
2. **Demosaicing**: RCD algorithm reconstructs full RGB from X-Trans CFA
3. **White Balance**: Camera WB + recipe adjustments applied
4. **Color Transform**: Camera RGB → ProPhoto RGB (wide gamut working space)
5. **Saturation**: Luminance-preserving saturation adjustment
6. **3D LUT**: Film emulation applied via trilinear interpolation
7. **Tone Curve**: Sigmoid contrast with highlight/shadow control
8. **Grain**: Luminosity-based procedural grain overlay
9. **Output**: ProPhoto → sRGB conversion with gamma, export to TIFF/JPEG

### Color Precision

- All processing in 32-bit float to prevent banding
- ProPhoto RGB working space preserves out-of-gamut film colors
- sRGB output with proper gamma curve for display

### X-Trans III Pattern

The X-Trans III sensor uses a 6x6 repeating CFA pattern (vs Bayer's 2x2):
```
G B G G R G
R G R B G B
G B G G R G
G R G G B G
B G B R G R
G R G G B G
```

This requires specialized demosaicing algorithms. FujiCore uses RCD (Ratio Coherent Demosaicing) which preserves fine texture detail.

## Supported Cameras

Optimized for X-Trans III:
- Fujifilm X-T20, X-T2, X-T3, X-T30
- Fujifilm X-Pro2, X-Pro3
- Fujifilm X-E3, X-E4
- Fujifilm X100F, X100V

Also works with (Bayer sensors, using standard demosaic):
- Other Fujifilm cameras
- Most RAW formats supported by LibRaw

## Performance

Typical processing times on modern hardware:
- 24MP X-Trans RAW: ~2-4 seconds
- With grain enabled: ~3-5 seconds
- Batch processing: Nearly linear scaling with CPU cores

## Development

### Running Tests

```bash
pip install -e .[dev]
pytest tests/
```

### Code Style

```bash
black src/
isort src/
mypy src/
```

## License

MIT License - see [LICENSE](LICENSE) for details.

## Acknowledgments

- **Pixls.us community** for X-Trans demosaicing research
- **t3mujinpack** for film emulation profiles
- **RawTherapee** for HaldCLUT reference implementations
- **Darktable** for color science inspiration
- **LibRaw** for RAW decoding
