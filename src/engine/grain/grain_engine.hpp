/**
 * FujiCore-CLI - Film Grain Engine
 *
 * Procedural film grain generator based on luminosity
 * Emulates the grain characteristics of analog film stocks
 *
 * Inspired by grain implementations in RawTherapee and Darktable
 */

#ifndef FUJICORE_GRAIN_ENGINE_HPP
#define FUJICORE_GRAIN_ENGINE_HPP

#include "../common/types.hpp"
#include <cmath>
#include <random>
#include <algorithm>

namespace fujicore {
namespace grain {

/**
 * Perlin-like noise generator for organic grain patterns
 */
class NoiseGenerator {
public:
    explicit NoiseGenerator(uint32_t seed = 12345) : rng_(seed) {
        initPermutation();
        initGradients();
    }

    void setSeed(uint32_t seed) {
        rng_.seed(seed);
        initPermutation();
        initGradients();
    }

    /**
     * 2D Perlin noise
     */
    float noise2D(float x, float y) const {
        int xi = static_cast<int>(std::floor(x)) & 255;
        int yi = static_cast<int>(std::floor(y)) & 255;

        float xf = x - std::floor(x);
        float yf = y - std::floor(y);

        float u = fade(xf);
        float v = fade(yf);

        int aa = perm_[(perm_[xi] + yi) & 255];
        int ab = perm_[(perm_[xi] + yi + 1) & 255];
        int ba = perm_[(perm_[(xi + 1) & 255] + yi) & 255];
        int bb = perm_[(perm_[(xi + 1) & 255] + yi + 1) & 255];

        float x1 = lerp(
            grad(aa, xf, yf),
            grad(ba, xf - 1, yf),
            u
        );
        float x2 = lerp(
            grad(ab, xf, yf - 1),
            grad(bb, xf - 1, yf - 1),
            u
        );

        return (lerp(x1, x2, v) + 1.0f) * 0.5f;
    }

    /**
     * Fractional Brownian motion for more natural grain
     */
    float fbm(float x, float y, int octaves = 3, float lacunarity = 2.0f,
              float persistence = 0.5f) const {
        float value = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float max_value = 0.0f;

        for (int i = 0; i < octaves; ++i) {
            value += amplitude * noise2D(x * frequency, y * frequency);
            max_value += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return value / max_value;
    }

private:
    std::mt19937 rng_;
    std::array<int, 512> perm_;
    std::array<float, 256> gradients_x_;
    std::array<float, 256> gradients_y_;

    void initPermutation() {
        std::array<int, 256> p;
        for (int i = 0; i < 256; ++i) {
            p[i] = i;
        }
        std::shuffle(p.begin(), p.end(), rng_);

        for (int i = 0; i < 256; ++i) {
            perm_[i] = p[i];
            perm_[i + 256] = p[i];
        }
    }

    void initGradients() {
        std::uniform_real_distribution<float> dist(0.0f, 2.0f * 3.14159265f);
        for (int i = 0; i < 256; ++i) {
            float angle = dist(rng_);
            gradients_x_[i] = std::cos(angle);
            gradients_y_[i] = std::sin(angle);
        }
    }

    static float fade(float t) {
        return t * t * t * (t * (t * 6 - 15) + 10);
    }

    static float lerp(float a, float b, float t) {
        return a + t * (b - a);
    }

    float grad(int hash, float x, float y) const {
        int idx = hash & 255;
        return gradients_x_[idx] * x + gradients_y_[idx] * y;
    }
};

/**
 * Film grain engine with luminosity-based intensity
 */
class GrainEngine {
public:
    GrainEngine() : enabled_(false), strength_(0.05f), size_(1.0f), seed_(42) {}

    void setParameters(const GrainParams& params) {
        enabled_ = params.enabled;
        seed_ = params.seed;
        size_ = params.size;

        switch (params.strength) {
            case GrainStrength::WEAK:
                strength_ = 0.02f;
                break;
            case GrainStrength::WEAK_LARGE:
                strength_ = 0.02f;
                size_ *= 1.5f;
                break;
            case GrainStrength::STRONG:
                strength_ = 0.05f;
                break;
            case GrainStrength::STRONG_LARGE:
                strength_ = 0.05f;
                size_ *= 1.5f;
                break;
        }

        noise_.setSeed(seed_);
    }

    void setEnabled(bool enabled) { enabled_ = enabled; }
    void setStrength(float strength) { strength_ = strength; }
    void setSize(float size) { size_ = size; }
    void setSeed(uint32_t seed) {
        seed_ = seed;
        noise_.setSeed(seed);
    }

    /**
     * Apply film grain to image
     *
     * Grain intensity is modulated by luminosity:
     * - Stronger in midtones
     * - Reduced in deep shadows and bright highlights
     * - This matches real film behavior where grain is most visible
     *   in developed silver halide crystals at mid-exposure levels
     */
    void process(ImageBuffer& image) const {
        if (!enabled_) {
            return;
        }

        const int width = image.width;
        const int height = image.height;

        // Scale factor for grain size
        // Base scale assumes ~4000px wide image
        float base_scale = 4000.0f / std::max(width, height);
        float scale = (base_scale / size_) * 50.0f;

        #pragma omp parallel for schedule(dynamic, 16)
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                RGBPixel pixel = image.getPixel(x, y);

                // Calculate luminosity
                float lum = 0.2126f * pixel.r + 0.7152f * pixel.g + 0.0722f * pixel.b;

                // Grain intensity curve - bell-shaped, peaks at midtones
                // f(x) = 4x(1-x) gives maximum at x=0.5
                float intensity = 4.0f * lum * (1.0f - lum);
                intensity = std::max(0.0f, intensity);

                // Generate grain value using fractal noise
                float grain_r = noise_.fbm(x * scale + 0.0f, y * scale, 3) - 0.5f;
                float grain_g = noise_.fbm(x * scale + 100.0f, y * scale, 3) - 0.5f;
                float grain_b = noise_.fbm(x * scale + 200.0f, y * scale, 3) - 0.5f;

                // Apply grain with luminosity-based intensity
                float grain_amount = strength_ * intensity;
                pixel.r += grain_r * grain_amount;
                pixel.g += grain_g * grain_amount;
                pixel.b += grain_b * grain_amount;

                // Clamp to valid range
                pixel.r = std::max(0.0f, std::min(1.0f, pixel.r));
                pixel.g = std::max(0.0f, std::min(1.0f, pixel.g));
                pixel.b = std::max(0.0f, std::min(1.0f, pixel.b));

                image.setPixel(x, y, pixel);
            }
        }
    }

    /**
     * Generate grain overlay (for preview purposes)
     * Returns a grayscale grain pattern
     */
    void generateOverlay(ImageBuffer& overlay, int width, int height) const {
        overlay = ImageBuffer(width, height, 1);

        float scale = 50.0f / size_;

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                float grain = noise_.fbm(x * scale, y * scale, 3);
                overlay.at(x, y, 0) = grain;
            }
        }
    }

private:
    NoiseGenerator noise_;
    bool enabled_;
    float strength_;
    float size_;
    uint32_t seed_;
};

/**
 * Film-specific grain presets based on community research
 * Characteristics derived from t3mujinpack profiles
 */
namespace presets {

inline GrainParams createKodakGold200Grain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::WEAK;
    params.size = 0.8f;  // Fine grain
    return params;
}

inline GrainParams createKodakRoyalGold400Grain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::WEAK_LARGE;
    params.size = 1.2f;  // Slightly coarser
    return params;
}

inline GrainParams createFujiPro400HGrain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::WEAK;
    params.size = 0.9f;  // Fine, smooth grain
    return params;
}

inline GrainParams createKodakPortra400Grain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::WEAK;
    params.size = 1.0f;  // Moderate grain
    return params;
}

inline GrainParams createKodakTri-X400Grain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::STRONG;
    params.size = 1.3f;  // Classic B&W grain
    return params;
}

inline GrainParams createFujiAcrosGrain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::WEAK;
    params.size = 0.7f;  // Very fine B&W grain
    return params;
}

inline GrainParams createIlfordHP5Grain() {
    GrainParams params;
    params.enabled = true;
    params.strength = GrainStrength::STRONG_LARGE;
    params.size = 1.4f;  // Prominent grain
    return params;
}

} // namespace presets

} // namespace grain
} // namespace fujicore

#endif // FUJICORE_GRAIN_ENGINE_HPP
