/**
 * FujiCore-CLI - 3D LUT Processor
 *
 * High-performance 3D LUT application engine with support for:
 * - .cube format (Adobe/Resolve standard)
 * - HaldCLUT format (.png identity files from RawTherapee/RawPedia)
 *
 * Processing in ProPhoto RGB color space with 32-bit precision
 */

#ifndef FUJICORE_LUT_PROCESSOR_HPP
#define FUJICORE_LUT_PROCESSOR_HPP

#include "../common/types.hpp"
#include <vector>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>

#ifdef __SSE2__
#include <emmintrin.h>
#endif

#ifdef __AVX2__
#include <immintrin.h>
#endif

namespace fujicore {
namespace lut {

/**
 * 3D LUT data structure
 */
struct LUT3D {
    std::vector<RGBPixel> data;
    int size;           // LUT dimension (e.g., 33 for 33x33x33)
    float domain_min[3];
    float domain_max[3];

    LUT3D() : size(0) {
        domain_min[0] = domain_min[1] = domain_min[2] = 0.0f;
        domain_max[0] = domain_max[1] = domain_max[2] = 1.0f;
    }

    /**
     * Get linear index from 3D coordinates
     */
    size_t getIndex(int r, int g, int b) const {
        return static_cast<size_t>(b * size * size + g * size + r);
    }

    /**
     * Get pixel value at integer coordinates
     */
    const RGBPixel& at(int r, int g, int b) const {
        return data[getIndex(r, g, b)];
    }
};

/**
 * LUT file loader
 */
class LUTLoader {
public:
    /**
     * Load LUT from .cube file (Adobe standard format)
     */
    static bool loadCubeFile(const std::string& path, LUT3D& lut) {
        std::ifstream file(path);
        if (!file.is_open()) {
            return false;
        }

        std::string line;
        int lut_size = 0;
        std::vector<RGBPixel> lut_data;

        while (std::getline(file, line)) {
            // Skip empty lines and comments
            if (line.empty() || line[0] == '#') {
                continue;
            }

            // Trim whitespace
            size_t start = line.find_first_not_of(" \t");
            if (start == std::string::npos) continue;
            line = line.substr(start);

            // Parse header keywords
            if (line.find("LUT_3D_SIZE") == 0) {
                std::istringstream iss(line);
                std::string keyword;
                iss >> keyword >> lut_size;
                lut_data.reserve(lut_size * lut_size * lut_size);
            } else if (line.find("DOMAIN_MIN") == 0) {
                std::istringstream iss(line);
                std::string keyword;
                iss >> keyword >> lut.domain_min[0] >> lut.domain_min[1] >> lut.domain_min[2];
            } else if (line.find("DOMAIN_MAX") == 0) {
                std::istringstream iss(line);
                std::string keyword;
                iss >> keyword >> lut.domain_max[0] >> lut.domain_max[1] >> lut.domain_max[2];
            } else if (line.find("TITLE") == 0 || line.find("LUT_1D_SIZE") == 0) {
                // Skip 1D LUT size and title
                continue;
            } else {
                // Parse RGB data line
                std::istringstream iss(line);
                float r, g, b;
                if (iss >> r >> g >> b) {
                    lut_data.emplace_back(r, g, b);
                }
            }
        }

        if (lut_size <= 0 || lut_data.size() != static_cast<size_t>(lut_size * lut_size * lut_size)) {
            return false;
        }

        lut.size = lut_size;
        lut.data = std::move(lut_data);
        return true;
    }

    /**
     * Load HaldCLUT from PNG file
     * HaldCLUT is stored as a 2D image where level^2 x level^2 pixels
     * represent a level^3 3D LUT (e.g., 144x144 for level 12 = 12^3 = 1728 LUT)
     *
     * Note: Actual PNG reading requires external library (libpng/stb_image)
     * This is a placeholder for the interface
     */
    static bool loadHaldCLUT(const std::string& path, LUT3D& lut, int level = 12) {
        // Level 12 gives 12^3 = 1728 LUT entries, stored in 144x144 image
        // This requires PNG loading capability
        // For now, return false and let Python handle HaldCLUT conversion to .cube

        (void)path;  // Suppress unused parameter warning

        // Initialize identity LUT as fallback
        lut.size = level;
        lut.data.resize(level * level * level);

        float scale = 1.0f / (level - 1);
        for (int b = 0; b < level; ++b) {
            for (int g = 0; g < level; ++g) {
                for (int r = 0; r < level; ++r) {
                    lut.data[lut.getIndex(r, g, b)] = RGBPixel(
                        r * scale,
                        g * scale,
                        b * scale
                    );
                }
            }
        }

        return false;  // Not implemented - use Python preprocessor
    }

    /**
     * Create identity LUT (pass-through)
     */
    static void createIdentityLUT(LUT3D& lut, int size = 33) {
        lut.size = size;
        lut.data.resize(size * size * size);

        float scale = 1.0f / (size - 1);
        for (int b = 0; b < size; ++b) {
            for (int g = 0; g < size; ++g) {
                for (int r = 0; r < size; ++r) {
                    lut.data[lut.getIndex(r, g, b)] = RGBPixel(
                        r * scale,
                        g * scale,
                        b * scale
                    );
                }
            }
        }
    }
};

/**
 * High-performance LUT application engine
 * Uses trilinear interpolation for smooth results
 */
class LUTProcessor {
public:
    LUTProcessor() : lut_loaded_(false) {}

    /**
     * Load LUT from file
     */
    bool loadLUT(const std::string& path) {
        std::string ext = path.substr(path.find_last_of('.'));
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

        if (ext == ".cube") {
            lut_loaded_ = LUTLoader::loadCubeFile(path, lut_);
        } else if (ext == ".png") {
            lut_loaded_ = LUTLoader::loadHaldCLUT(path, lut_);
        } else {
            return false;
        }

        return lut_loaded_;
    }

    /**
     * Set LUT directly
     */
    void setLUT(const LUT3D& lut) {
        lut_ = lut;
        lut_loaded_ = true;
    }

    /**
     * Apply LUT to single pixel using trilinear interpolation
     */
    RGBPixel apply(const RGBPixel& input) const {
        if (!lut_loaded_) {
            return input;
        }

        // Normalize input to LUT domain
        float r = (input.r - lut_.domain_min[0]) /
                  (lut_.domain_max[0] - lut_.domain_min[0]);
        float g = (input.g - lut_.domain_min[1]) /
                  (lut_.domain_max[1] - lut_.domain_min[1]);
        float b = (input.b - lut_.domain_min[2]) /
                  (lut_.domain_max[2] - lut_.domain_min[2]);

        // Clamp to valid range
        r = std::max(0.0f, std::min(1.0f, r));
        g = std::max(0.0f, std::min(1.0f, g));
        b = std::max(0.0f, std::min(1.0f, b));

        // Scale to LUT coordinates
        float lut_scale = static_cast<float>(lut_.size - 1);
        float r_coord = r * lut_scale;
        float g_coord = g * lut_scale;
        float b_coord = b * lut_scale;

        // Get integer and fractional parts
        int r0 = static_cast<int>(r_coord);
        int g0 = static_cast<int>(g_coord);
        int b0 = static_cast<int>(b_coord);

        int r1 = std::min(r0 + 1, lut_.size - 1);
        int g1 = std::min(g0 + 1, lut_.size - 1);
        int b1 = std::min(b0 + 1, lut_.size - 1);

        float r_frac = r_coord - r0;
        float g_frac = g_coord - g0;
        float b_frac = b_coord - b0;

        // Trilinear interpolation
        // Get 8 corner values
        const RGBPixel& c000 = lut_.at(r0, g0, b0);
        const RGBPixel& c100 = lut_.at(r1, g0, b0);
        const RGBPixel& c010 = lut_.at(r0, g1, b0);
        const RGBPixel& c110 = lut_.at(r1, g1, b0);
        const RGBPixel& c001 = lut_.at(r0, g0, b1);
        const RGBPixel& c101 = lut_.at(r1, g0, b1);
        const RGBPixel& c011 = lut_.at(r0, g1, b1);
        const RGBPixel& c111 = lut_.at(r1, g1, b1);

        // Interpolate along R axis
        RGBPixel c00 = lerp(c000, c100, r_frac);
        RGBPixel c01 = lerp(c001, c101, r_frac);
        RGBPixel c10 = lerp(c010, c110, r_frac);
        RGBPixel c11 = lerp(c011, c111, r_frac);

        // Interpolate along G axis
        RGBPixel c0 = lerp(c00, c10, g_frac);
        RGBPixel c1 = lerp(c01, c11, g_frac);

        // Interpolate along B axis
        return lerp(c0, c1, b_frac);
    }

    /**
     * Apply LUT to entire image buffer
     */
    void process(ImageBuffer& image) const {
        if (!lut_loaded_) {
            return;
        }

        const int width = image.width;
        const int height = image.height;

        #pragma omp parallel for schedule(dynamic, 16)
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                RGBPixel pixel = image.getPixel(x, y);
                RGBPixel result = apply(pixel);
                image.setPixel(x, y, result);
            }
        }
    }

#ifdef __SSE2__
    /**
     * SIMD-optimized LUT application (processes 4 pixels at once)
     */
    void processSIMD(ImageBuffer& image) const {
        if (!lut_loaded_) {
            return;
        }

        const int width = image.width;
        const int height = image.height;
        const int total_pixels = width * height;
        const int simd_pixels = (total_pixels / 4) * 4;

        // Process 4 pixels at a time
        #pragma omp parallel for schedule(dynamic, 64)
        for (int i = 0; i < simd_pixels; i += 4) {
            // Load 4 pixels
            __m128 r_vec = _mm_setr_ps(
                image.data[i * 3 + 0],
                image.data[(i + 1) * 3 + 0],
                image.data[(i + 2) * 3 + 0],
                image.data[(i + 3) * 3 + 0]
            );
            __m128 g_vec = _mm_setr_ps(
                image.data[i * 3 + 1],
                image.data[(i + 1) * 3 + 1],
                image.data[(i + 2) * 3 + 1],
                image.data[(i + 3) * 3 + 1]
            );
            __m128 b_vec = _mm_setr_ps(
                image.data[i * 3 + 2],
                image.data[(i + 1) * 3 + 2],
                image.data[(i + 2) * 3 + 2],
                image.data[(i + 3) * 3 + 2]
            );

            // Normalize to LUT domain
            __m128 domain_min_r = _mm_set1_ps(lut_.domain_min[0]);
            __m128 domain_range_r = _mm_set1_ps(lut_.domain_max[0] - lut_.domain_min[0]);
            __m128 domain_min_g = _mm_set1_ps(lut_.domain_min[1]);
            __m128 domain_range_g = _mm_set1_ps(lut_.domain_max[1] - lut_.domain_min[1]);
            __m128 domain_min_b = _mm_set1_ps(lut_.domain_min[2]);
            __m128 domain_range_b = _mm_set1_ps(lut_.domain_max[2] - lut_.domain_min[2]);

            r_vec = _mm_div_ps(_mm_sub_ps(r_vec, domain_min_r), domain_range_r);
            g_vec = _mm_div_ps(_mm_sub_ps(g_vec, domain_min_g), domain_range_g);
            b_vec = _mm_div_ps(_mm_sub_ps(b_vec, domain_min_b), domain_range_b);

            // Clamp to [0, 1]
            __m128 zero = _mm_setzero_ps();
            __m128 one = _mm_set1_ps(1.0f);
            r_vec = _mm_max_ps(zero, _mm_min_ps(one, r_vec));
            g_vec = _mm_max_ps(zero, _mm_min_ps(one, g_vec));
            b_vec = _mm_max_ps(zero, _mm_min_ps(one, b_vec));

            // Apply LUT to each pixel (scalar fallback for interpolation)
            alignas(16) float r_arr[4], g_arr[4], b_arr[4];
            _mm_store_ps(r_arr, r_vec);
            _mm_store_ps(g_arr, g_vec);
            _mm_store_ps(b_arr, b_vec);

            for (int j = 0; j < 4; ++j) {
                RGBPixel input(r_arr[j], g_arr[j], b_arr[j]);
                RGBPixel result = apply(input);
                image.data[(i + j) * 3 + 0] = result.r;
                image.data[(i + j) * 3 + 1] = result.g;
                image.data[(i + j) * 3 + 2] = result.b;
            }
        }

        // Handle remaining pixels
        for (int i = simd_pixels; i < total_pixels; ++i) {
            int x = i % width;
            int y = i / width;
            RGBPixel pixel = image.getPixel(x, y);
            RGBPixel result = apply(pixel);
            image.setPixel(x, y, result);
        }
    }
#endif

private:
    LUT3D lut_;
    bool lut_loaded_;

    /**
     * Linear interpolation between two pixels
     */
    static RGBPixel lerp(const RGBPixel& a, const RGBPixel& b, float t) {
        return RGBPixel(
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t
        );
    }
};

/**
 * Tone curve processor with sigmoid contrast
 * Emulates film-like highlight rolloff and shadow response
 */
class ToneCurveProcessor {
public:
    ToneCurveProcessor() : highlight_tone_(0), shadow_tone_(0) {}

    void setParameters(float highlight_tone, float shadow_tone) {
        highlight_tone_ = highlight_tone;
        shadow_tone_ = shadow_tone;
    }

    /**
     * Apply sigmoid tone curve
     * Models film's natural response to light
     */
    float applySigmoid(float value, float contrast = 1.0f) const {
        // Adjust for highlight/shadow settings (-2 to +4 range)
        float highlight_adj = 1.0f - (highlight_tone_ * 0.05f);
        float shadow_adj = 1.0f + (shadow_tone_ * 0.05f);

        // Apply sigmoid with adjustable contrast
        float x = value * 2.0f - 1.0f;  // Map to [-1, 1]

        // Sigmoid function with contrast control
        float sig = 1.0f / (1.0f + std::exp(-x * contrast * 4.0f));

        // Apply highlight and shadow adjustments
        if (value > 0.5f) {
            sig = 0.5f + (sig - 0.5f) * highlight_adj;
        } else {
            sig = 0.5f - (0.5f - sig) * shadow_adj;
        }

        return std::max(0.0f, std::min(1.0f, sig));
    }

    /**
     * Apply tone curve to entire image
     */
    void process(ImageBuffer& image, float contrast = 1.0f) const {
        const int width = image.width;
        const int height = image.height;

        #pragma omp parallel for schedule(dynamic, 16)
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                RGBPixel pixel = image.getPixel(x, y);

                // Apply sigmoid to luminance while preserving color ratios
                float lum = 0.2126f * pixel.r + 0.7152f * pixel.g + 0.0722f * pixel.b;

                if (lum > 1e-6f) {
                    float new_lum = applySigmoid(lum, contrast);
                    float ratio = new_lum / lum;

                    pixel.r *= ratio;
                    pixel.g *= ratio;
                    pixel.b *= ratio;
                }

                // Clamp to valid range
                pixel.r = std::max(0.0f, std::min(1.0f, pixel.r));
                pixel.g = std::max(0.0f, std::min(1.0f, pixel.g));
                pixel.b = std::max(0.0f, std::min(1.0f, pixel.b));

                image.setPixel(x, y, pixel);
            }
        }
    }

private:
    float highlight_tone_;
    float shadow_tone_;
};

} // namespace lut
} // namespace fujicore

#endif // FUJICORE_LUT_PROCESSOR_HPP
