# Roomtone Studio (working name) - see docs/SPEC.md
cmake_minimum_required(VERSION 3.22)
project(Roomtone VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if (APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "" FORCE)
endif()

# The effects need nothing else: ROOMTONE_FX_ONLY builds just them and their tests (quick)
option(ROOMTONE_FX_ONLY "Build only the effects library and its tests" OFF)
add_subdirectory(Effects)
if (ROOMTONE_FX_ONLY)
    return()
endif()

include(FetchContent)
# JUCE: a local checkout (ROOMTONE_JUCE_DIR) or the pinned JUCE develop commit from GitHub
set(ROOMTONE_JUCE_DIR "" CACHE PATH "Local JUCE checkout (optional)")
if (ROOMTONE_JUCE_DIR)
    add_subdirectory(${ROOMTONE_JUCE_DIR} juce)
else()
    # Tracktion Engine follows JUCE develop: pinned to the commit it was tested with here
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG cf000cf4ec9129a73a7d9a40540b455c8d6914a6)
    FetchContent_MakeAvailable(juce)
endif()
# Tracktion Engine (GPLv3 / commercial): a local checkout or a pinned commit from GitHub
set(ROOMTONE_TE_DIR "" CACHE PATH "Local tracktion_engine checkout (optional)")
if (NOT ROOMTONE_TE_DIR)
    FetchContent_Declare(tracktion_engine GIT_REPOSITORY https://github.com/Tracktion/tracktion_engine.git
                         GIT_TAG f222a3b23ccf4d3ffd4abe1c5eea9ae5e75b76d2 GIT_SUBMODULES "")
    FetchContent_Populate(tracktion_engine)
    set(ROOMTONE_TE_DIR ${tracktion_engine_SOURCE_DIR})
endif()
add_subdirectory(${ROOMTONE_TE_DIR}/modules tracktion)

add_subdirectory(Engine)
add_subdirectory(App)
