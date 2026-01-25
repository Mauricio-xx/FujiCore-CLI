/**
 * FujiCore-CLI - Main RAW Processor Implementation
 *
 * This file contains the LibRaw integration and file I/O operations
 */

#include "fujicore_processor.hpp"

#include <libraw/libraw.h>
#include <cstring>
#include <chrono>
#include <cmath>
#include <algorithm>

// Optional: TIFF support
#ifdef HAVE_TIFF
#include <tiffio.h>
#endif

// Optional: JPEG support
#ifdef HAVE_JPEG
extern "C" {
#include <jpeglib.h>
}
#endif

namespace fujicore {

bool FujiCoreProcessor::loadRAW(const std::string& path) {
    impl_->reportProgress("Loading RAW", 0.0f);

    LibRaw raw_processor;

    // Open the file
    int ret = raw_processor.open_file(path.c_str());
    if (ret != LIBRAW_SUCCESS) {
        return false;
    }

    impl_->reportProgress("Loading RAW", 0.2f);

    // Unpack the data
    ret = raw_processor.unpack();
    if (ret != LIBRAW_SUCCESS) {
        return false;
    }

    impl_->reportProgress("Loading RAW", 0.5f);

    // Extract metadata
    impl_->metadata.camera_model = raw_processor.imgdata.idata.model;
    impl_->metadata.iso = raw_processor.imgdata.other.iso_speed;
    impl_->metadata.shutter_speed = raw_processor.imgdata.other.shutter;
    impl_->metadata.aperture = raw_processor.imgdata.other.aperture;
    impl_->metadata.focal_length = raw_processor.imgdata.other.focal_len;

    // Get white balance multipliers
    impl_->metadata.wb_red_multiplier = raw_processor.imgdata.color.cam_mul[0];
    impl_->metadata.wb_green_multiplier = raw_processor.imgdata.color.cam_mul[1];
    impl_->metadata.wb_blue_multiplier = raw_processor.imgdata.color.cam_mul[2];

    // Normalize WB multipliers
    float wb_max = std::max({
        impl_->metadata.wb_red_multiplier,
        impl_->metadata.wb_green_multiplier,
        impl_->metadata.wb_blue_multiplier
    });

    if (wb_max > 0) {
        impl_->metadata.wb_red_multiplier /= wb_max;
        impl_->metadata.wb_green_multiplier /= wb_max;
        impl_->metadata.wb_blue_multiplier /= wb_max;
    }

    impl_->reportProgress("Loading RAW", 0.7f);

    // Get image dimensions
    impl_->width = raw_processor.imgdata.sizes.raw_width;
    impl_->height = raw_processor.imgdata.sizes.raw_height;

    // Copy raw data
    size_t pixel_count = static_cast<size_t>(impl_->width) * impl_->height;
    impl_->raw_data.resize(pixel_count);

    // Access the raw image data
    if (raw_processor.imgdata.rawdata.raw_image) {
        // Bayer/X-Trans data as single channel
        std::memcpy(impl_->raw_data.data(),
                    raw_processor.imgdata.rawdata.raw_image,
                    pixel_count * sizeof(uint16_t));
    } else {
        return false;
    }

    impl_->raw_loaded = true;
    impl_->processed = false;

    impl_->reportProgress("Loading RAW", 1.0f);
    return true;
}

ProcessingResult FujiCoreProcessor::process() {
    ProcessingResult result;

    if (!impl_->raw_loaded) {
        result.error_message = "No RAW file loaded";
        return result;
    }

    auto start_time = std::chrono::high_resolution_clock::now();

    try {
        // Stage 1: Demosaicing
        impl_->reportProgress("Demosaicing", 0.0f);
        impl_->demosaic_engine.demosaic(
            impl_->raw_data,
            impl_->width,
            impl_->height,
            impl_->demosaiced_image
        );
        impl_->reportProgress("Demosaicing", 1.0f);

        // Copy to processed image
        impl_->processed_image = impl_->demosaiced_image;

        // Stage 2: Apply white balance
        impl_->reportProgress("White Balance", 0.0f);
        applyWhiteBalance();
        impl_->reportProgress("White Balance", 1.0f);

        // Stage 3: Color space transformation
        impl_->reportProgress("Color Transform", 0.0f);
        applyColorTransform();
        impl_->reportProgress("Color Transform", 1.0f);

        // Stage 4: Apply saturation adjustment
        impl_->reportProgress("Color Adjustments", 0.0f);
        applySaturation();
        impl_->reportProgress("Color Adjustments", 1.0f);

        // Stage 5: Apply 3D LUT
        impl_->reportProgress("Applying LUT", 0.0f);
        impl_->lut_processor.process(impl_->processed_image);
        impl_->reportProgress("Applying LUT", 1.0f);

        // Stage 6: Apply tone curve
        impl_->reportProgress("Tone Curve", 0.0f);
        impl_->tone_processor.process(
            impl_->processed_image,
            impl_->current_recipe.tone_curve.contrast
        );
        impl_->reportProgress("Tone Curve", 1.0f);

        // Stage 7: Apply grain
        impl_->reportProgress("Film Grain", 0.0f);
        impl_->grain_engine.process(impl_->processed_image);
        impl_->reportProgress("Film Grain", 1.0f);

        impl_->processed = true;
        result.success = true;
        result.metadata = impl_->metadata;

    } catch (const std::exception& e) {
        result.error_message = e.what();
        return result;
    }

    auto end_time = std::chrono::high_resolution_clock::now();
    result.processing_time_ms = std::chrono::duration<double, std::milli>(
        end_time - start_time
    ).count();

    return result;
}

void FujiCoreProcessor::applyWhiteBalance() {
    const Recipe& recipe = impl_->current_recipe;
    ImageBuffer& img = impl_->processed_image;

    // Calculate WB multipliers from recipe settings
    float temp_shift = (recipe.white_balance.temperature - 5500.0f) / 5500.0f;
    float red_mult = 1.0f + recipe.white_balance.red_shift * 0.05f + temp_shift * 0.1f;
    float blue_mult = 1.0f + recipe.white_balance.blue_shift * 0.05f - temp_shift * 0.1f;

    // Combine with camera WB
    red_mult *= impl_->metadata.wb_red_multiplier;
    blue_mult *= impl_->metadata.wb_blue_multiplier;

    #pragma omp parallel for schedule(dynamic, 16)
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            RGBPixel pixel = img.getPixel(x, y);
            pixel.r *= red_mult;
            pixel.b *= blue_mult;
            img.setPixel(x, y, pixel);
        }
    }
}

void FujiCoreProcessor::applyColorTransform() {
    ImageBuffer& img = impl_->processed_image;

    #pragma omp parallel for schedule(dynamic, 16)
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            RGBPixel camera_rgb = img.getPixel(x, y);
            RGBPixel prophoto = impl_->color_profile.cameraToProPhoto(camera_rgb);
            img.setPixel(x, y, prophoto);
        }
    }
}

void FujiCoreProcessor::applySaturation() {
    const Recipe& recipe = impl_->current_recipe;
    ImageBuffer& img = impl_->processed_image;
    float sat = recipe.saturation;

    if (std::abs(sat - 1.0f) < 0.001f) {
        return;  // No change needed
    }

    #pragma omp parallel for schedule(dynamic, 16)
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            RGBPixel pixel = img.getPixel(x, y);

            // Calculate luminance
            float lum = 0.2126f * pixel.r + 0.7152f * pixel.g + 0.0722f * pixel.b;

            // Apply saturation around luminance
            pixel.r = lum + (pixel.r - lum) * sat;
            pixel.g = lum + (pixel.g - lum) * sat;
            pixel.b = lum + (pixel.b - lum) * sat;

            // Clamp
            pixel.r = std::max(0.0f, pixel.r);
            pixel.g = std::max(0.0f, pixel.g);
            pixel.b = std::max(0.0f, pixel.b);

            img.setPixel(x, y, pixel);
        }
    }
}

bool FujiCoreProcessor::exportTIFF(const std::string& path, int bits_per_sample) {
#ifdef HAVE_TIFF
    if (!impl_->processed) {
        return false;
    }

    impl_->reportProgress("Exporting TIFF", 0.0f);

    TIFF* tif = TIFFOpen(path.c_str(), "w");
    if (!tif) {
        return false;
    }

    const ImageBuffer& img = impl_->processed_image;
    int width = img.width;
    int height = img.height;

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 3);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, bits_per_sample);
    TIFFSetField(tif, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_LZW);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, width * 3));

    if (bits_per_sample == 16) {
        std::vector<uint16_t> row_buffer(width * 3);

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                RGBPixel pixel = img.getPixel(x, y);

                // Convert to sRGB and apply gamma
                pixel = profiles::ColorProfile::proPhotoToSRGB(pixel);
                pixel.r = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.r)));
                pixel.g = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.g)));
                pixel.b = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.b)));

                row_buffer[x * 3 + 0] = static_cast<uint16_t>(pixel.r * 65535.0f);
                row_buffer[x * 3 + 1] = static_cast<uint16_t>(pixel.g * 65535.0f);
                row_buffer[x * 3 + 2] = static_cast<uint16_t>(pixel.b * 65535.0f);
            }

            TIFFWriteScanline(tif, row_buffer.data(), y, 0);

            if (y % 100 == 0) {
                impl_->reportProgress("Exporting TIFF", static_cast<float>(y) / height);
            }
        }
    } else {
        std::vector<uint8_t> row_buffer(width * 3);

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                RGBPixel pixel = img.getPixel(x, y);

                pixel = profiles::ColorProfile::proPhotoToSRGB(pixel);
                pixel.r = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.r)));
                pixel.g = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.g)));
                pixel.b = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.b)));

                row_buffer[x * 3 + 0] = static_cast<uint8_t>(pixel.r * 255.0f);
                row_buffer[x * 3 + 1] = static_cast<uint8_t>(pixel.g * 255.0f);
                row_buffer[x * 3 + 2] = static_cast<uint8_t>(pixel.b * 255.0f);
            }

            TIFFWriteScanline(tif, row_buffer.data(), y, 0);
        }
    }

    TIFFClose(tif);
    impl_->reportProgress("Exporting TIFF", 1.0f);
    return true;
#else
    (void)path;
    (void)bits_per_sample;
    return false;
#endif
}

bool FujiCoreProcessor::exportJPEG(const std::string& path, int quality) {
#ifdef HAVE_JPEG
    if (!impl_->processed) {
        return false;
    }

    impl_->reportProgress("Exporting JPEG", 0.0f);

    FILE* outfile = fopen(path.c_str(), "wb");
    if (!outfile) {
        return false;
    }

    const ImageBuffer& img = impl_->processed_image;

    struct jpeg_compress_struct cinfo;
    struct jpeg_error_mgr jerr;

    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, outfile);

    cinfo.image_width = img.width;
    cinfo.image_height = img.height;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;

    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    jpeg_start_compress(&cinfo, TRUE);

    std::vector<uint8_t> row_buffer(img.width * 3);
    JSAMPROW row_pointer[1];
    row_pointer[0] = row_buffer.data();

    while (cinfo.next_scanline < cinfo.image_height) {
        int y = cinfo.next_scanline;

        for (int x = 0; x < img.width; ++x) {
            RGBPixel pixel = img.getPixel(x, y);

            pixel = profiles::ColorProfile::proPhotoToSRGB(pixel);
            pixel.r = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.r)));
            pixel.g = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.g)));
            pixel.b = profiles::ColorProfile::sRGBGamma(std::max(0.0f, std::min(1.0f, pixel.b)));

            row_buffer[x * 3 + 0] = static_cast<uint8_t>(pixel.r * 255.0f);
            row_buffer[x * 3 + 1] = static_cast<uint8_t>(pixel.g * 255.0f);
            row_buffer[x * 3 + 2] = static_cast<uint8_t>(pixel.b * 255.0f);
        }

        jpeg_write_scanlines(&cinfo, row_pointer, 1);

        if (y % 100 == 0) {
            impl_->reportProgress("Exporting JPEG", static_cast<float>(y) / img.height);
        }
    }

    jpeg_finish_compress(&cinfo);
    fclose(outfile);
    jpeg_destroy_compress(&cinfo);

    impl_->reportProgress("Exporting JPEG", 1.0f);
    return true;
#else
    (void)path;
    (void)quality;
    return false;
#endif
}

} // namespace fujicore
