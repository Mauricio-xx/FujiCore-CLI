/**
 * FujiCore-CLI - Python Bindings
 *
 * pybind11 wrapper for the C++ processing engine
 */

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/numpy.h>

#include "fujicore_processor.hpp"
#include "common/types.hpp"
#include "lut/lut_processor.hpp"
#include "grain/grain_engine.hpp"

namespace py = pybind11;

PYBIND11_MODULE(fujicore_native, m) {
    m.doc() = "FujiCore native processing engine for Fujifilm X-Trans RAW files";

    // Enums
    py::enum_<fujicore::GrainStrength>(m, "GrainStrength")
        .value("WEAK", fujicore::GrainStrength::WEAK)
        .value("WEAK_LARGE", fujicore::GrainStrength::WEAK_LARGE)
        .value("STRONG", fujicore::GrainStrength::STRONG)
        .value("STRONG_LARGE", fujicore::GrainStrength::STRONG_LARGE)
        .export_values();

    // GrainParams
    py::class_<fujicore::GrainParams>(m, "GrainParams")
        .def(py::init<>())
        .def_readwrite("enabled", &fujicore::GrainParams::enabled)
        .def_readwrite("strength", &fujicore::GrainParams::strength)
        .def_readwrite("size", &fujicore::GrainParams::size)
        .def_readwrite("seed", &fujicore::GrainParams::seed);

    // WhiteBalance
    py::class_<fujicore::WhiteBalance>(m, "WhiteBalance")
        .def(py::init<>())
        .def(py::init<float, float, float>(),
             py::arg("temperature"), py::arg("red_shift"), py::arg("blue_shift"))
        .def_readwrite("temperature", &fujicore::WhiteBalance::temperature)
        .def_readwrite("red_shift", &fujicore::WhiteBalance::red_shift)
        .def_readwrite("blue_shift", &fujicore::WhiteBalance::blue_shift);

    // ToneCurve
    py::class_<fujicore::ToneCurve>(m, "ToneCurve")
        .def(py::init<>())
        .def_readwrite("highlight_tone", &fujicore::ToneCurve::highlight_tone)
        .def_readwrite("shadow_tone", &fujicore::ToneCurve::shadow_tone)
        .def_readwrite("contrast", &fujicore::ToneCurve::contrast);

    // Recipe
    py::class_<fujicore::Recipe>(m, "Recipe")
        .def(py::init<>())
        .def_readwrite("name", &fujicore::Recipe::name)
        .def_readwrite("base_emulation", &fujicore::Recipe::base_emulation)
        .def_readwrite("lut_path", &fujicore::Recipe::lut_path)
        .def_readwrite("white_balance", &fujicore::Recipe::white_balance)
        .def_readwrite("saturation", &fujicore::Recipe::saturation)
        .def_readwrite("tone_curve", &fujicore::Recipe::tone_curve)
        .def_readwrite("grain", &fujicore::Recipe::grain)
        .def_readwrite("color_red", &fujicore::Recipe::color_red)
        .def_readwrite("color_orange", &fujicore::Recipe::color_orange)
        .def_readwrite("color_yellow", &fujicore::Recipe::color_yellow)
        .def_readwrite("color_green", &fujicore::Recipe::color_green)
        .def_readwrite("color_cyan", &fujicore::Recipe::color_cyan)
        .def_readwrite("color_blue", &fujicore::Recipe::color_blue)
        .def_readwrite("color_purple", &fujicore::Recipe::color_purple);

    // RAWMetadata
    py::class_<fujicore::RAWMetadata>(m, "RAWMetadata")
        .def(py::init<>())
        .def_readonly("camera_model", &fujicore::RAWMetadata::camera_model)
        .def_readonly("lens_model", &fujicore::RAWMetadata::lens_model)
        .def_readonly("iso", &fujicore::RAWMetadata::iso)
        .def_readonly("shutter_speed", &fujicore::RAWMetadata::shutter_speed)
        .def_readonly("aperture", &fujicore::RAWMetadata::aperture)
        .def_readonly("focal_length", &fujicore::RAWMetadata::focal_length)
        .def_readonly("date_time", &fujicore::RAWMetadata::date_time);

    // ProcessingResult
    py::class_<fujicore::ProcessingResult>(m, "ProcessingResult")
        .def(py::init<>())
        .def_readonly("success", &fujicore::ProcessingResult::success)
        .def_readonly("error_message", &fujicore::ProcessingResult::error_message)
        .def_readonly("metadata", &fujicore::ProcessingResult::metadata)
        .def_readonly("processing_time_ms", &fujicore::ProcessingResult::processing_time_ms);

    // ImageBuffer - expose as numpy array
    py::class_<fujicore::ImageBuffer>(m, "ImageBuffer")
        .def(py::init<>())
        .def(py::init<int, int, int>())
        .def_readonly("width", &fujicore::ImageBuffer::width)
        .def_readonly("height", &fujicore::ImageBuffer::height)
        .def_readonly("channels", &fujicore::ImageBuffer::channels)
        .def("to_numpy", [](const fujicore::ImageBuffer& self) {
            return py::array_t<float>(
                {self.height, self.width, self.channels},
                {self.width * self.channels * sizeof(float),
                 self.channels * sizeof(float),
                 sizeof(float)},
                self.data.data()
            );
        });

    // Main processor class
    py::class_<fujicore::FujiCoreProcessor>(m, "FujiCoreProcessor")
        .def(py::init<>())
        .def("load_raw", &fujicore::FujiCoreProcessor::loadRAW,
             py::arg("path"),
             "Load a RAW file (.RAF for Fujifilm)")
        .def("set_recipe", &fujicore::FujiCoreProcessor::setRecipe,
             py::arg("recipe"),
             "Set the processing recipe")
        .def("load_lut", &fujicore::FujiCoreProcessor::loadLUT,
             py::arg("path"),
             "Load a 3D LUT from .cube file")
        .def("set_progress_callback", &fujicore::FujiCoreProcessor::setProgressCallback,
             py::arg("callback"),
             "Set progress callback function(stage: str, progress: float)")
        .def("process", &fujicore::FujiCoreProcessor::process,
             "Process the loaded image with current recipe")
        .def("export_tiff", &fujicore::FujiCoreProcessor::exportTIFF,
             py::arg("path"), py::arg("bits_per_sample") = 16,
             "Export to TIFF file")
        .def("export_jpeg", &fujicore::FujiCoreProcessor::exportJPEG,
             py::arg("path"), py::arg("quality") = 95,
             "Export to JPEG file")
        .def("get_processed_image", &fujicore::FujiCoreProcessor::getProcessedImage,
             py::return_value_policy::reference_internal,
             "Get the processed image buffer")
        .def("get_metadata", &fujicore::FujiCoreProcessor::getMetadata,
             py::return_value_policy::reference_internal,
             "Get extracted RAW metadata");

    // LUT utilities
    m.def("create_identity_lut", [](int size) {
        fujicore::lut::LUT3D lut;
        fujicore::lut::LUTLoader::createIdentityLUT(lut, size);
        return lut;
    }, py::arg("size") = 33, "Create an identity (pass-through) LUT");

    // Version info
    m.attr("__version__") = "1.0.0";
    m.attr("__author__") = "FujiCore Team";
}
