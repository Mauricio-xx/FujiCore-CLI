/**
 * FujiCore-CLI - Main RAW Processor
 *
 * High-level API for the complete RAW processing pipeline:
 * 1. RAW file reading (via LibRaw)
 * 2. X-Trans demosaicing (RCD algorithm)
 * 3. Color space transformation (Camera RGB -> ProPhoto RGB)
 * 4. White balance and color adjustments
 * 5. 3D LUT application
 * 6. Tone curve (sigmoid contrast)
 * 7. Film grain
 * 8. Output (TIFF 16-bit)
 */

#ifndef FUJICORE_PROCESSOR_HPP
#define FUJICORE_PROCESSOR_HPP

#include "common/types.hpp"
#include "common/color_profiles.hpp"
#include "demosaic/rcd_demosaic.hpp"
#include "lut/lut_processor.hpp"
#include "grain/grain_engine.hpp"

#include <string>
#include <memory>
#include <functional>

namespace fujicore {

/**
 * Processing status callback
 */
using ProgressCallback = std::function<void(const std::string& stage, float progress)>;

/**
 * Processing result
 */
struct ProcessingResult {
    bool success;
    std::string error_message;
    RAWMetadata metadata;
    double processing_time_ms;

    ProcessingResult() : success(false), processing_time_ms(0) {}
};

/**
 * Main processor class
 */
class FujiCoreProcessor {
public:
    FujiCoreProcessor();
    ~FujiCoreProcessor();

    // Prevent copying
    FujiCoreProcessor(const FujiCoreProcessor&) = delete;
    FujiCoreProcessor& operator=(const FujiCoreProcessor&) = delete;

    /**
     * Load a RAW file (.RAF for Fujifilm)
     * @param path Path to RAW file
     * @return true if successful
     */
    bool loadRAW(const std::string& path);

    /**
     * Set the recipe to apply
     */
    void setRecipe(const Recipe& recipe);

    /**
     * Set 3D LUT from file
     */
    bool loadLUT(const std::string& path);

    /**
     * Set progress callback
     */
    void setProgressCallback(ProgressCallback callback);

    /**
     * Process the loaded image with current recipe
     * @return Processing result with status and metadata
     */
    ProcessingResult process();

    /**
     * Export to TIFF file
     * @param path Output path
     * @param bits_per_sample 8 or 16
     * @return true if successful
     */
    bool exportTIFF(const std::string& path, int bits_per_sample = 16);

    /**
     * Export to JPEG file
     * @param path Output path
     * @param quality JPEG quality (1-100)
     * @return true if successful
     */
    bool exportJPEG(const std::string& path, int quality = 95);

    /**
     * Get the processed image buffer (for preview)
     */
    const ImageBuffer& getProcessedImage() const;

    /**
     * Get extracted metadata
     */
    const RAWMetadata& getMetadata() const;

private:
    void applyWhiteBalance();
    void applyColorTransform();
    void applySaturation();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * Implementation details
 */
struct FujiCoreProcessor::Impl {
    // Sub-processors
    demosaic::RCDDemosaicEngine demosaic_engine;
    lut::LUTProcessor lut_processor;
    lut::ToneCurveProcessor tone_processor;
    grain::GrainEngine grain_engine;
    profiles::ColorProfile color_profile;

    // Image buffers
    std::vector<uint16_t> raw_data;
    ImageBuffer demosaiced_image;
    ImageBuffer processed_image;

    // State
    Recipe current_recipe;
    RAWMetadata metadata;
    int width;
    int height;
    bool raw_loaded;
    bool processed;

    // Callback
    ProgressCallback progress_callback;

    Impl() : width(0), height(0), raw_loaded(false), processed(false) {}

    void reportProgress(const std::string& stage, float progress) {
        if (progress_callback) {
            progress_callback(stage, progress);
        }
    }
};

// Implementation (would normally be in .cpp file)
inline FujiCoreProcessor::FujiCoreProcessor() : impl_(std::make_unique<Impl>()) {}
inline FujiCoreProcessor::~FujiCoreProcessor() = default;

inline void FujiCoreProcessor::setRecipe(const Recipe& recipe) {
    impl_->current_recipe = recipe;

    // Configure grain engine
    impl_->grain_engine.setParameters(recipe.grain);

    // Configure tone curve
    impl_->tone_processor.setParameters(
        recipe.tone_curve.highlight_tone,
        recipe.tone_curve.shadow_tone
    );
}

inline bool FujiCoreProcessor::loadLUT(const std::string& path) {
    return impl_->lut_processor.loadLUT(path);
}

inline void FujiCoreProcessor::setProgressCallback(ProgressCallback callback) {
    impl_->progress_callback = std::move(callback);
}

inline const ImageBuffer& FujiCoreProcessor::getProcessedImage() const {
    return impl_->processed_image;
}

inline const RAWMetadata& FujiCoreProcessor::getMetadata() const {
    return impl_->metadata;
}

// Note: loadRAW, process, exportTIFF, exportJPEG implementations
// require LibRaw and libtiff/libjpeg - provided in fujicore_processor.cpp

} // namespace fujicore

#endif // FUJICORE_PROCESSOR_HPP
