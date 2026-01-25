/**
 * FujiCore-CLI - Common Types and Definitions
 *
 * Core data structures for RAW processing pipeline.
 * Designed for Fujifilm X-Trans III sensor (X-T20).
 */

#ifndef FUJICORE_TYPES_HPP
#define FUJICORE_TYPES_HPP

#include <cstdint>
#include <vector>
#include <array>
#include <string>
#include <memory>

namespace fujicore {

// Processing precision - 32-bit float for linear color operations
using PixelValue = float;
using Pixel16 = uint16_t;

/**
 * RGB Pixel in linear color space (ProPhoto RGB)
 */
struct RGBPixel {
    PixelValue r;
    PixelValue g;
    PixelValue b;

    RGBPixel() : r(0), g(0), b(0) {}
    RGBPixel(PixelValue r_, PixelValue g_, PixelValue b_) : r(r_), g(g_), b(b_) {}

    RGBPixel operator*(PixelValue scale) const {
        return RGBPixel(r * scale, g * scale, b * scale);
    }

    RGBPixel operator+(const RGBPixel& other) const {
        return RGBPixel(r + other.r, g + other.g, b + other.b);
    }
};

/**
 * Image buffer for 32-bit linear processing
 */
struct ImageBuffer {
    std::vector<PixelValue> data;
    int width;
    int height;
    int channels;

    ImageBuffer() : width(0), height(0), channels(0) {}
    ImageBuffer(int w, int h, int c) : width(w), height(h), channels(c) {
        data.resize(static_cast<size_t>(w) * h * c, 0.0f);
    }

    PixelValue& at(int x, int y, int c) {
        return data[static_cast<size_t>(y * width + x) * channels + c];
    }

    const PixelValue& at(int x, int y, int c) const {
        return data[static_cast<size_t>(y * width + x) * channels + c];
    }

    RGBPixel getPixel(int x, int y) const {
        size_t idx = static_cast<size_t>(y * width + x) * channels;
        return RGBPixel(data[idx], data[idx + 1], data[idx + 2]);
    }

    void setPixel(int x, int y, const RGBPixel& pixel) {
        size_t idx = static_cast<size_t>(y * width + x) * channels;
        data[idx] = pixel.r;
        data[idx + 1] = pixel.g;
        data[idx + 2] = pixel.b;
    }
};

/**
 * X-Trans III CFA Pattern (6x6 repeating pattern)
 * Used by Fujifilm X-T20 and similar cameras
 *
 * Pattern layout:
 * G B G G R G
 * R G R B G B
 * G B G G R G
 * G R G G B G
 * B G B R G R
 * G R G G B G
 */
enum class XTransColor : uint8_t {
    RED = 0,
    GREEN = 1,
    BLUE = 2
};

constexpr std::array<std::array<XTransColor, 6>, 6> XTRANS_PATTERN = {{
    {XTransColor::GREEN, XTransColor::BLUE,  XTransColor::GREEN, XTransColor::GREEN, XTransColor::RED,   XTransColor::GREEN},
    {XTransColor::RED,   XTransColor::GREEN, XTransColor::RED,   XTransColor::BLUE,  XTransColor::GREEN, XTransColor::BLUE},
    {XTransColor::GREEN, XTransColor::BLUE,  XTransColor::GREEN, XTransColor::GREEN, XTransColor::RED,   XTransColor::GREEN},
    {XTransColor::GREEN, XTransColor::RED,   XTransColor::GREEN, XTransColor::GREEN, XTransColor::BLUE,  XTransColor::GREEN},
    {XTransColor::BLUE,  XTransColor::GREEN, XTransColor::BLUE,  XTransColor::RED,   XTransColor::GREEN, XTransColor::RED},
    {XTransColor::GREEN, XTransColor::RED,   XTransColor::GREEN, XTransColor::GREEN, XTransColor::BLUE,  XTransColor::GREEN}
}};

/**
 * Color matrix for camera-specific color calibration
 * Maps camera RGB to ProPhoto RGB color space
 */
struct ColorMatrix {
    std::array<std::array<PixelValue, 3>, 3> matrix;

    ColorMatrix() {
        // Identity matrix as default
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                matrix[i][j] = (i == j) ? 1.0f : 0.0f;
            }
        }
    }

    RGBPixel apply(const RGBPixel& pixel) const {
        return RGBPixel(
            matrix[0][0] * pixel.r + matrix[0][1] * pixel.g + matrix[0][2] * pixel.b,
            matrix[1][0] * pixel.r + matrix[1][1] * pixel.g + matrix[1][2] * pixel.b,
            matrix[2][0] * pixel.r + matrix[2][1] * pixel.g + matrix[2][2] * pixel.b
        );
    }
};

/**
 * White balance parameters
 */
struct WhiteBalance {
    PixelValue temperature;     // Kelvin
    PixelValue red_shift;       // -9 to +9
    PixelValue blue_shift;      // -9 to +9

    WhiteBalance() : temperature(5500.0f), red_shift(0.0f), blue_shift(0.0f) {}
    WhiteBalance(PixelValue temp, PixelValue red, PixelValue blue)
        : temperature(temp), red_shift(red), blue_shift(blue) {}
};

/**
 * Grain simulation parameters
 */
enum class GrainStrength {
    WEAK,
    WEAK_LARGE,
    STRONG,
    STRONG_LARGE
};

struct GrainParams {
    bool enabled;
    GrainStrength strength;
    PixelValue size;        // Grain particle size multiplier
    uint32_t seed;          // Random seed for reproducibility

    GrainParams() : enabled(false), strength(GrainStrength::WEAK), size(1.0f), seed(0) {}
};

/**
 * Tone curve parameters for sigmoid contrast
 */
struct ToneCurve {
    PixelValue highlight_tone;  // -2 to +4
    PixelValue shadow_tone;     // -2 to +4
    PixelValue contrast;        // Base contrast adjustment

    ToneCurve() : highlight_tone(0.0f), shadow_tone(0.0f), contrast(1.0f) {}
};

/**
 * Complete recipe configuration
 */
struct Recipe {
    std::string name;
    std::string base_emulation;
    std::string lut_path;

    WhiteBalance white_balance;
    PixelValue saturation;
    ToneCurve tone_curve;
    GrainParams grain;

    // Color channel adjustments
    PixelValue color_red;
    PixelValue color_orange;
    PixelValue color_yellow;
    PixelValue color_green;
    PixelValue color_cyan;
    PixelValue color_blue;
    PixelValue color_purple;

    Recipe() : saturation(1.0f),
               color_red(0.0f), color_orange(0.0f), color_yellow(0.0f),
               color_green(0.0f), color_cyan(0.0f), color_blue(0.0f),
               color_purple(0.0f) {}
};

/**
 * RAW file metadata extracted from EXIF
 */
struct RAWMetadata {
    std::string camera_model;
    std::string lens_model;
    int iso;
    PixelValue shutter_speed;
    PixelValue aperture;
    PixelValue focal_length;
    std::string date_time;

    // Camera-recorded white balance
    PixelValue wb_red_multiplier;
    PixelValue wb_green_multiplier;
    PixelValue wb_blue_multiplier;

    RAWMetadata() : iso(0), shutter_speed(0), aperture(0), focal_length(0),
                    wb_red_multiplier(1.0f), wb_green_multiplier(1.0f),
                    wb_blue_multiplier(1.0f) {}
};

} // namespace fujicore

#endif // FUJICORE_TYPES_HPP
