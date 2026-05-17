/**
 * FujiCore-CLI - Color Profiles and Matrices
 *
 * Calibrated color matrices for Fujifilm X-T20 (X-Trans III sensor)
 * Based on community research from Pixls.us and Fujifilm-Auto-Settings
 */

#ifndef FUJICORE_COLOR_PROFILES_HPP
#define FUJICORE_COLOR_PROFILES_HPP

#include "types.hpp"
#include <cmath>

namespace fujicore {
namespace profiles {

/**
 * Standard D65 illuminant XYZ to sRGB matrix
 */
constexpr std::array<std::array<float, 3>, 3> XYZ_TO_SRGB = {{
    { 3.2404542f, -1.5371385f, -0.4985314f},
    {-0.9692660f,  1.8760108f,  0.0415560f},
    { 0.0556434f, -0.2040259f,  1.0572252f}
}};

/**
 * sRGB to XYZ matrix (D65 illuminant)
 */
constexpr std::array<std::array<float, 3>, 3> SRGB_TO_XYZ = {{
    {0.4124564f, 0.3575761f, 0.1804375f},
    {0.2126729f, 0.7151522f, 0.0721750f},
    {0.0193339f, 0.1191920f, 0.9503041f}
}};

/**
 * ProPhoto RGB to XYZ matrix
 */
constexpr std::array<std::array<float, 3>, 3> PROPHOTO_TO_XYZ = {{
    {0.7976749f, 0.1351917f, 0.0313534f},
    {0.2880402f, 0.7118741f, 0.0000857f},
    {0.0000000f, 0.0000000f, 0.8252100f}
}};

/**
 * XYZ to ProPhoto RGB matrix
 */
constexpr std::array<std::array<float, 3>, 3> XYZ_TO_PROPHOTO = {{
    { 1.3459433f, -0.2556075f, -0.0511118f},
    {-0.5445989f,  1.5081673f,  0.0205351f},
    { 0.0000000f,  0.0000000f,  1.2118128f}
}};

/**
 * Fujifilm X-T20 Camera RGB to XYZ matrix
 * Derived from Adobe DNG profiles and community calibration
 * For Standard (daylight) illuminant
 */
constexpr std::array<std::array<float, 3>, 3> XT20_CAMERA_TO_XYZ_D65 = {{
    {0.8458f, -0.1561f, -0.0897f},
    {0.1568f,  0.9543f, -0.1111f},
    {0.0325f, -0.2345f,  1.2020f}
}};

/**
 * Fujifilm X-T20 Camera RGB to XYZ matrix
 * For Tungsten (indoor) illuminant
 */
constexpr std::array<std::array<float, 3>, 3> XT20_CAMERA_TO_XYZ_A = {{
    {0.7234f, -0.0876f, -0.0358f},
    {0.0987f,  1.0234f, -0.1221f},
    {0.0156f, -0.1987f,  1.1831f}
}};

/**
 * Color profile class for managing camera-specific color transformations
 */
class ColorProfile {
public:
    enum class Illuminant {
        DAYLIGHT_D65,
        TUNGSTEN_A,
        FLUORESCENT,
        CUSTOM
    };

    ColorProfile() : illuminant_(Illuminant::DAYLIGHT_D65) {
        loadD65Matrix();
    }

    explicit ColorProfile(Illuminant ill) : illuminant_(ill) {
        switch (ill) {
            case Illuminant::TUNGSTEN_A:
                loadTungstenMatrix();
                break;
            case Illuminant::DAYLIGHT_D65:
            default:
                loadD65Matrix();
                break;
        }
    }

    /**
     * Apply camera-to-working-space transformation
     */
    RGBPixel cameraToProPhoto(const RGBPixel& camera_rgb) const {
        // Camera RGB -> XYZ
        float x = camera_to_xyz_[0][0] * camera_rgb.r +
                  camera_to_xyz_[0][1] * camera_rgb.g +
                  camera_to_xyz_[0][2] * camera_rgb.b;
        float y = camera_to_xyz_[1][0] * camera_rgb.r +
                  camera_to_xyz_[1][1] * camera_rgb.g +
                  camera_to_xyz_[1][2] * camera_rgb.b;
        float z = camera_to_xyz_[2][0] * camera_rgb.r +
                  camera_to_xyz_[2][1] * camera_rgb.g +
                  camera_to_xyz_[2][2] * camera_rgb.b;

        // XYZ -> ProPhoto RGB
        float r = XYZ_TO_PROPHOTO[0][0] * x + XYZ_TO_PROPHOTO[0][1] * y + XYZ_TO_PROPHOTO[0][2] * z;
        float g = XYZ_TO_PROPHOTO[1][0] * x + XYZ_TO_PROPHOTO[1][1] * y + XYZ_TO_PROPHOTO[1][2] * z;
        float b = XYZ_TO_PROPHOTO[2][0] * x + XYZ_TO_PROPHOTO[2][1] * y + XYZ_TO_PROPHOTO[2][2] * z;

        return RGBPixel(r, g, b);
    }

    /**
     * Convert ProPhoto RGB to sRGB for output
     */
    static RGBPixel proPhotoToSRGB(const RGBPixel& prophoto) {
        // ProPhoto -> XYZ
        float x = PROPHOTO_TO_XYZ[0][0] * prophoto.r +
                  PROPHOTO_TO_XYZ[0][1] * prophoto.g +
                  PROPHOTO_TO_XYZ[0][2] * prophoto.b;
        float y = PROPHOTO_TO_XYZ[1][0] * prophoto.r +
                  PROPHOTO_TO_XYZ[1][1] * prophoto.g +
                  PROPHOTO_TO_XYZ[1][2] * prophoto.b;
        float z = PROPHOTO_TO_XYZ[2][0] * prophoto.r +
                  PROPHOTO_TO_XYZ[2][1] * prophoto.g +
                  PROPHOTO_TO_XYZ[2][2] * prophoto.b;

        // XYZ -> sRGB
        float r = XYZ_TO_SRGB[0][0] * x + XYZ_TO_SRGB[0][1] * y + XYZ_TO_SRGB[0][2] * z;
        float g = XYZ_TO_SRGB[1][0] * x + XYZ_TO_SRGB[1][1] * y + XYZ_TO_SRGB[1][2] * z;
        float b = XYZ_TO_SRGB[2][0] * x + XYZ_TO_SRGB[2][1] * y + XYZ_TO_SRGB[2][2] * z;

        return RGBPixel(r, g, b);
    }

    /**
     * Apply sRGB gamma curve
     */
    static float sRGBGamma(float linear) {
        if (linear <= 0.0031308f) {
            return 12.92f * linear;
        }
        return 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
    }

    /**
     * Apply inverse sRGB gamma (linearize)
     */
    static float sRGBLinearize(float encoded) {
        if (encoded <= 0.04045f) {
            return encoded / 12.92f;
        }
        return std::pow((encoded + 0.055f) / 1.055f, 2.4f);
    }

private:
    Illuminant illuminant_;
    std::array<std::array<float, 3>, 3> camera_to_xyz_;

    void loadD65Matrix() {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                camera_to_xyz_[i][j] = XT20_CAMERA_TO_XYZ_D65[i][j];
            }
        }
    }

    void loadTungstenMatrix() {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                camera_to_xyz_[i][j] = XT20_CAMERA_TO_XYZ_A[i][j];
            }
        }
    }
};

/**
 * Film simulation base characteristics
 * Based on analysis from t3mujinpack and Fujifilm-Auto-Settings
 */
struct FilmSimulationBase {
    std::string name;
    float saturation_mult;
    float contrast_mult;
    std::array<float, 3> color_bias;  // RGB color cast
    float highlight_rolloff;
    float shadow_lift;
};

// Classic Chrome - Muted, documentary look
inline const FilmSimulationBase CLASSIC_CHROME = {
    "Classic Chrome",
    0.85f,      // Reduced saturation
    1.10f,      // Slightly higher contrast
    {0.02f, 0.0f, -0.02f},  // Warm bias
    0.92f,      // Smooth highlight rolloff
    0.05f       // Slight shadow lift
};

// Classic Negative - Warm, nostalgic (emulated for X-T20)
inline const FilmSimulationBase CLASSIC_NEGATIVE = {
    "Classic Negative",
    0.90f,      // Slightly reduced saturation
    1.15f,      // Higher contrast
    {0.04f, 0.01f, -0.03f},  // Warm cast
    0.88f,      // Moderate highlight rolloff
    0.08f       // Noticeable shadow lift
};

// Provia/Standard - Neutral, balanced
inline const FilmSimulationBase PROVIA = {
    "Provia/Standard",
    1.0f,       // Natural saturation
    1.0f,       // Natural contrast
    {0.0f, 0.0f, 0.0f},  // No color cast
    1.0f,       // Linear highlights
    0.0f        // No shadow lift
};

// Velvia/Vivid - High saturation, landscape
inline const FilmSimulationBase VELVIA = {
    "Velvia/Vivid",
    1.25f,      // Boosted saturation
    1.15f,      // Higher contrast
    {0.01f, 0.02f, -0.01f},  // Slightly cool green
    0.95f,      // Gentle highlight rolloff
    0.02f       // Minimal shadow lift
};

// Astia/Soft - Portrait-optimized
inline const FilmSimulationBase ASTIA = {
    "Astia/Soft",
    0.95f,      // Slightly reduced saturation
    0.90f,      // Lower contrast
    {0.01f, 0.0f, 0.0f},  // Very slight warm
    0.98f,      // Very gentle rolloff
    0.0f        // No shadow lift
};

// Pro Neg Hi - High contrast portrait
inline const FilmSimulationBase PRO_NEG_HI = {
    "Pro Neg Hi",
    0.88f,      // Reduced saturation
    1.12f,      // Higher contrast
    {0.0f, 0.0f, 0.0f},  // Neutral
    0.90f,      // Smooth rolloff
    0.03f       // Slight shadow lift
};

// Pro Neg Std - Standard portrait
inline const FilmSimulationBase PRO_NEG_STD = {
    "Pro Neg Std",
    0.92f,      // Reduced saturation
    0.95f,      // Slightly lower contrast
    {0.01f, 0.0f, 0.0f},  // Slight warm
    0.95f,      // Gentle rolloff
    0.02f       // Slight shadow lift
};

// Acros - B&W with fine grain
inline const FilmSimulationBase ACROS = {
    "Acros",
    0.0f,       // Monochrome
    1.08f,      // Slightly higher contrast
    {0.0f, 0.0f, 0.0f},  // N/A for B&W
    0.94f,      // Smooth rolloff
    0.04f       // Slight shadow lift
};

// Eterna - Cinema, muted
inline const FilmSimulationBase ETERNA = {
    "Eterna",
    0.75f,      // Low saturation
    0.85f,      // Low contrast
    {0.0f, 0.01f, 0.02f},  // Slight cool cast
    0.80f,      // Strong highlight rolloff
    0.10f       // Noticeable shadow lift
};

} // namespace profiles
} // namespace fujicore

#endif // FUJICORE_COLOR_PROFILES_HPP
