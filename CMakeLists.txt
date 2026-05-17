cmake_minimum_required(VERSION 3.16)
project(FujiCore VERSION 1.0.0 LANGUAGES CXX)

# C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -march=native")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -Wall -Wextra -Wpedantic")

# Options
option(FUJICORE_USE_OPENMP "Enable OpenMP parallelization" ON)
option(FUJICORE_USE_SIMD "Enable SIMD optimizations" ON)
option(FUJICORE_BUILD_PYTHON "Build Python bindings" ON)
option(FUJICORE_BUILD_TESTS "Build tests" OFF)

# Find required packages
find_package(PkgConfig REQUIRED)

# LibRaw for RAW file reading
pkg_check_modules(LIBRAW REQUIRED libraw)

# Optional: libtiff
pkg_check_modules(TIFF libtiff-4)
if(TIFF_FOUND)
    add_definitions(-DHAVE_TIFF)
endif()

# Optional: libjpeg
pkg_check_modules(JPEG libjpeg)
if(JPEG_FOUND)
    add_definitions(-DHAVE_JPEG)
endif()

# OpenMP
if(FUJICORE_USE_OPENMP)
    find_package(OpenMP)
    if(OpenMP_CXX_FOUND)
        add_definitions(-DHAVE_OPENMP)
    endif()
endif()

# SIMD flags
if(FUJICORE_USE_SIMD)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-msse2" COMPILER_SUPPORTS_SSE2)
    check_cxx_compiler_flag("-mavx2" COMPILER_SUPPORTS_AVX2)

    if(COMPILER_SUPPORTS_SSE2)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -msse2")
    endif()
    if(COMPILER_SUPPORTS_AVX2)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mavx2")
    endif()
endif()

# Source files
set(FUJICORE_SOURCES
    src/engine/fujicore_processor.cpp
)

set(FUJICORE_HEADERS
    src/engine/common/types.hpp
    src/engine/common/color_profiles.hpp
    src/engine/demosaic/rcd_demosaic.hpp
    src/engine/lut/lut_processor.hpp
    src/engine/grain/grain_engine.hpp
    src/engine/fujicore_processor.hpp
)

# Main library
add_library(fujicore_engine STATIC ${FUJICORE_SOURCES} ${FUJICORE_HEADERS})
set_target_properties(fujicore_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(fujicore_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
    ${LIBRAW_INCLUDE_DIRS}
)

target_link_libraries(fujicore_engine PUBLIC
    ${LIBRAW_LIBRARIES}
)

if(TIFF_FOUND)
    target_include_directories(fujicore_engine PUBLIC ${TIFF_INCLUDE_DIRS})
    target_link_libraries(fujicore_engine PUBLIC ${TIFF_LIBRARIES})
endif()

if(JPEG_FOUND)
    target_include_directories(fujicore_engine PUBLIC ${JPEG_INCLUDE_DIRS})
    target_link_libraries(fujicore_engine PUBLIC ${JPEG_LIBRARIES})
endif()

if(OpenMP_CXX_FOUND)
    target_link_libraries(fujicore_engine PUBLIC OpenMP::OpenMP_CXX)
endif()

# Python bindings using pybind11
if(FUJICORE_BUILD_PYTHON)
    find_package(Python3 COMPONENTS Interpreter Development REQUIRED)
    find_package(pybind11 QUIET)

    if(pybind11_FOUND)
        pybind11_add_module(fujicore_native
            src/engine/python_bindings.cpp
        )
        target_link_libraries(fujicore_native PRIVATE fujicore_engine)
        target_include_directories(fujicore_native PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
        )
    else()
        message(WARNING "pybind11 not found, Python bindings will not be built")
    endif()
endif()

# Test executable (for development)
if(FUJICORE_BUILD_TESTS)
    add_executable(fujicore_test
        tests/test_main.cpp
    )
    target_link_libraries(fujicore_test PRIVATE fujicore_engine)
    target_include_directories(fujicore_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
    )
endif()

# Install rules
install(TARGETS fujicore_engine
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

install(DIRECTORY src/engine/
    DESTINATION include/fujicore
    FILES_MATCHING PATTERN "*.hpp"
)

# Print configuration summary
message(STATUS "")
message(STATUS "FujiCore Configuration Summary:")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  OpenMP: ${OpenMP_CXX_FOUND}")
message(STATUS "  TIFF support: ${TIFF_FOUND}")
message(STATUS "  JPEG support: ${JPEG_FOUND}")
message(STATUS "  Python bindings: ${pybind11_FOUND}")
message(STATUS "")
