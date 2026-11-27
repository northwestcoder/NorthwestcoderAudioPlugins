cmake_minimum_required(VERSION 3.22)

if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal macOS binaries")
endif()

project(NorthwestcoderAudioPlugins VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Shared JUCE framework for all plugins in this repository
add_subdirectory(JUCE)

if(APPLE)
    set(PLUGIN_FORMATS AU VST3 Standalone)
else()
    set(PLUGIN_FORMATS VST3 Standalone)
endif()

if(DEFINED ENV{CI})
    set(COPY_PLUGIN_AFTER_BUILD_DEFAULT FALSE)
else()
    set(COPY_PLUGIN_AFTER_BUILD_DEFAULT TRUE)
endif()

# Automatically register every plugin under plugins/<PluginName>/CMakeLists.txt
file(GLOB PLUGIN_CMAKE_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*/CMakeLists.txt")

foreach(plugin_cmake ${PLUGIN_CMAKE_FILES})
    get_filename_component(plugin_dir "${plugin_cmake}" DIRECTORY)
    add_subdirectory("${plugin_dir}")
endforeach()
