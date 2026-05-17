/**
 * FujiCore-CLI - RCD Demosaicing Engine
 *
 * Implementation of Ratio Coherent Demosaicing algorithm
 * Optimized for X-Trans III sensor pattern (Fujifilm X-T20)
 *
 * Based on research from Pixls.us community and RawTherapee implementation
 */

#ifndef FUJICORE_RCD_DEMOSAIC_HPP
#define FUJICORE_RCD_DEMOSAIC_HPP

#include "../common/types.hpp"
#include "../common/color_profiles.hpp"
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace fujicore {
namespace demosaic {

/**
 * RCD (Ratio Coherent Demosaicing) Engine
 *
 * Optimized for X-Trans CFA pattern which has:
 * - 6x6 repeating pattern (vs 2x2 Bayer)
 * - More green samples (20 of 36)
 * - Irregular red/blue placement
 */
class RCDDemosaicEngine {
public:
    RCDDemosaicEngine() = default;

    /**
     * Main demosaicing entry point
     *
     * @param raw_data Raw sensor data (single channel, 16-bit)
     * @param width Image width
     * @param height Image height
     * @param output Pre-allocated output buffer (3 channels, 32-bit float)
     */
    void demosaic(const std::vector<uint16_t>& raw_data,
                  int width, int height,
                  ImageBuffer& output) {
        // Validate dimensions
        if (width < 12 || height < 12) {
            throw std::runtime_error("Image too small for X-Trans demosaicing");
        }

        // Initialize output buffer
        output = ImageBuffer(width, height, 3);

        // Convert raw data to float (normalized to 0-1 range)
        std::vector<float> raw_float(raw_data.size());
        constexpr float norm_factor = 1.0f / 65535.0f;
        for (size_t i = 0; i < raw_data.size(); ++i) {
            raw_float[i] = static_cast<float>(raw_data[i]) * norm_factor;
        }

        // Create temporary buffers for each channel
        std::vector<float> red(width * height, 0.0f);
        std::vector<float> green(width * height, 0.0f);
        std::vector<float> blue(width * height, 0.0f);

        // Step 1: Extract known values from CFA
        extractCFAValues(raw_float, width, height, red, green, blue);

        // Step 2: Interpolate green channel first (most samples available)
        interpolateGreen(raw_float, width, height, green);

        // Step 3: Interpolate red and blue using green as guide
        interpolateRedBlue(raw_float, width, height, red, green, blue);

        // Step 4: Apply ratio-based refinement
        refineColors(width, height, red, green, blue);

        // Copy to output buffer
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                size_t idx = y * width + x;
                output.at(x, y, 0) = red[idx];
                output.at(x, y, 1) = green[idx];
                output.at(x, y, 2) = blue[idx];
            }
        }
    }

private:
    /**
     * Get X-Trans color at given position
     */
    static XTransColor getXTransColor(int x, int y) {
        return XTRANS_PATTERN[y % 6][x % 6];
    }

    /**
     * Extract known CFA values to their respective channels
     */
    void extractCFAValues(const std::vector<float>& raw,
                          int width, int height,
                          std::vector<float>& red,
                          std::vector<float>& green,
                          std::vector<float>& blue) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                size_t idx = y * width + x;
                float value = raw[idx];

                switch (getXTransColor(x, y)) {
                    case XTransColor::RED:
                        red[idx] = value;
                        break;
                    case XTransColor::GREEN:
                        green[idx] = value;
                        break;
                    case XTransColor::BLUE:
                        blue[idx] = value;
                        break;
                }
            }
        }
    }

    /**
     * Interpolate green channel using directional gradients
     * Green has the most samples in X-Trans, so we process it first
     */
    void interpolateGreen(const std::vector<float>& raw,
                          int width, int height,
                          std::vector<float>& green) {
        // Process non-green pixels
        for (int y = 3; y < height - 3; ++y) {
            for (int x = 3; x < width - 3; ++x) {
                if (getXTransColor(x, y) == XTransColor::GREEN) {
                    continue;  // Already have green value
                }

                size_t idx = y * width + x;

                // Calculate directional gradients
                float grad_h = std::abs(green[(y) * width + (x - 2)] -
                                       green[(y) * width + (x + 2)]);
                float grad_v = std::abs(green[(y - 2) * width + (x)] -
                                       green[(y + 2) * width + (x)]);

                // Interpolate based on gradient direction
                float green_h = 0.0f, green_v = 0.0f;
                int count_h = 0, count_v = 0;

                // Horizontal neighbors
                for (int dx = -2; dx <= 2; ++dx) {
                    if (dx == 0) continue;
                    int nx = x + dx;
                    if (getXTransColor(nx, y) == XTransColor::GREEN) {
                        green_h += green[y * width + nx];
                        count_h++;
                    }
                }

                // Vertical neighbors
                for (int dy = -2; dy <= 2; ++dy) {
                    if (dy == 0) continue;
                    int ny = y + dy;
                    if (getXTransColor(x, ny) == XTransColor::GREEN) {
                        green_v += green[ny * width + x];
                        count_v++;
                    }
                }

                // Weighted average based on gradients
                if (count_h > 0) green_h /= count_h;
                if (count_v > 0) green_v /= count_v;

                float weight_h = 1.0f / (1.0f + grad_h);
                float weight_v = 1.0f / (1.0f + grad_v);
                float total_weight = weight_h + weight_v;

                green[idx] = (green_h * weight_h + green_v * weight_v) / total_weight;
            }
        }

        // Handle borders with simple averaging
        handleBordersGreen(width, height, green);
    }

    /**
     * Interpolate red and blue channels using green as a guide
     * This is the key to RCD - using color ratios for interpolation
     */
    void interpolateRedBlue(const std::vector<float>& raw,
                            int width, int height,
                            std::vector<float>& red,
                            const std::vector<float>& green,
                            std::vector<float>& blue) {
        constexpr float epsilon = 1e-6f;

        for (int y = 3; y < height - 3; ++y) {
            for (int x = 3; x < width - 3; ++x) {
                size_t idx = y * width + x;
                XTransColor color = getXTransColor(x, y);

                if (color != XTransColor::RED) {
                    // Interpolate red using ratio to green
                    float ratio_sum = 0.0f;
                    int count = 0;

                    for (int dy = -2; dy <= 2; ++dy) {
                        for (int dx = -2; dx <= 2; ++dx) {
                            int nx = x + dx;
                            int ny = y + dy;
                            if (getXTransColor(nx, ny) == XTransColor::RED) {
                                size_t nidx = ny * width + nx;
                                float g = green[nidx];
                                if (g > epsilon) {
                                    ratio_sum += red[nidx] / g;
                                    count++;
                                }
                            }
                        }
                    }

                    if (count > 0) {
                        red[idx] = (ratio_sum / count) * green[idx];
                    }
                }

                if (color != XTransColor::BLUE) {
                    // Interpolate blue using ratio to green
                    float ratio_sum = 0.0f;
                    int count = 0;

                    for (int dy = -2; dy <= 2; ++dy) {
                        for (int dx = -2; dx <= 2; ++dx) {
                            int nx = x + dx;
                            int ny = y + dy;
                            if (getXTransColor(nx, ny) == XTransColor::BLUE) {
                                size_t nidx = ny * width + nx;
                                float g = green[nidx];
                                if (g > epsilon) {
                                    ratio_sum += blue[nidx] / g;
                                    count++;
                                }
                            }
                        }
                    }

                    if (count > 0) {
                        blue[idx] = (ratio_sum / count) * green[idx];
                    }
                }
            }
        }

        // Handle borders
        handleBordersRedBlue(width, height, red, green, blue);
    }

    /**
     * Refine colors using local color ratios for coherence
     */
    void refineColors(int width, int height,
                      std::vector<float>& red,
                      std::vector<float>& green,
                      std::vector<float>& blue) {
        constexpr float epsilon = 1e-6f;
        constexpr int passes = 2;  // Number of refinement passes

        std::vector<float> red_temp(width * height);
        std::vector<float> blue_temp(width * height);

        for (int pass = 0; pass < passes; ++pass) {
            // Copy current values
            red_temp = red;
            blue_temp = blue;

            for (int y = 2; y < height - 2; ++y) {
                for (int x = 2; x < width - 2; ++x) {
                    size_t idx = y * width + x;
                    float g = green[idx];

                    if (g < epsilon) continue;

                    // Local ratio averaging for red
                    float r_ratio = 0.0f;
                    float b_ratio = 0.0f;
                    int count = 0;

                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            size_t nidx = (y + dy) * width + (x + dx);
                            float ng = green[nidx];
                            if (ng > epsilon) {
                                r_ratio += red_temp[nidx] / ng;
                                b_ratio += blue_temp[nidx] / ng;
                                count++;
                            }
                        }
                    }

                    if (count > 0) {
                        // Blend original with averaged ratio result
                        float new_red = (r_ratio / count) * g;
                        float new_blue = (b_ratio / count) * g;

                        red[idx] = 0.7f * red_temp[idx] + 0.3f * new_red;
                        blue[idx] = 0.7f * blue_temp[idx] + 0.3f * new_blue;
                    }
                }
            }
        }
    }

    /**
     * Handle border pixels for green channel (simple average)
     */
    void handleBordersGreen(int width, int height, std::vector<float>& green) {
        // Top and bottom borders
        for (int x = 0; x < width; ++x) {
            for (int y = 0; y < 3; ++y) {
                if (getXTransColor(x, y) != XTransColor::GREEN) {
                    green[y * width + x] = green[3 * width + x];
                }
            }
            for (int y = height - 3; y < height; ++y) {
                if (getXTransColor(x, y) != XTransColor::GREEN) {
                    green[y * width + x] = green[(height - 4) * width + x];
                }
            }
        }

        // Left and right borders
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < 3; ++x) {
                if (getXTransColor(x, y) != XTransColor::GREEN) {
                    green[y * width + x] = green[y * width + 3];
                }
            }
            for (int x = width - 3; x < width; ++x) {
                if (getXTransColor(x, y) != XTransColor::GREEN) {
                    green[y * width + x] = green[y * width + (width - 4)];
                }
            }
        }
    }

    /**
     * Handle border pixels for red and blue channels
     */
    void handleBordersRedBlue(int width, int height,
                              std::vector<float>& red,
                              const std::vector<float>& green,
                              std::vector<float>& blue) {
        constexpr float epsilon = 1e-6f;

        auto copyBorder = [&](int x, int y, int src_x, int src_y) {
            size_t idx = y * width + x;
            size_t src_idx = src_y * width + src_x;

            float g = green[idx];
            float src_g = green[src_idx];

            if (g > epsilon && src_g > epsilon) {
                red[idx] = red[src_idx] * (g / src_g);
                blue[idx] = blue[src_idx] * (g / src_g);
            } else {
                red[idx] = red[src_idx];
                blue[idx] = blue[src_idx];
            }
        };

        // Top and bottom borders
        for (int x = 0; x < width; ++x) {
            for (int y = 0; y < 3; ++y) {
                copyBorder(x, y, x, 3);
            }
            for (int y = height - 3; y < height; ++y) {
                copyBorder(x, y, x, height - 4);
            }
        }

        // Left and right borders
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < 3; ++x) {
                copyBorder(x, y, 3, y);
            }
            for (int x = width - 3; x < width; ++x) {
                copyBorder(x, y, width - 4, y);
            }
        }
    }
};

} // namespace demosaic
} // namespace fujicore

#endif // FUJICORE_RCD_DEMOSAIC_HPP
