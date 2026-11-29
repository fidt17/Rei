if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    cmake_minimum_required(VERSION 4.2)
    project(ReiJolt LANGUAGES CXX)
endif()

include(FetchContent)

set(jolt_archive "https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/refs/tags/v5.6.0")
if(DEFINED ENV{REI_JOLT_ARCHIVE} AND NOT "$ENV{REI_JOLT_ARCHIVE}" STREQUAL "")
    file(TO_CMAKE_PATH "$ENV{REI_JOLT_ARCHIVE}" jolt_archive)
endif()

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

FetchContent_Declare(
    jolt
    URL "${jolt_archive}"
    URL_HASH SHA256=6e069ee0172478cc78182047aac87e5310ba14a67a53348ae14cc37801fd3f8e
    TLS_VERIFY TRUE
    SOURCE_SUBDIR Build
)

# Match Rei's DLL CRT and keep the CPU build compatible with baseline x64.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
set(JPH_BUILD_SHARED_LIBS OFF)
set(INTERPROCEDURAL_OPTIMIZATION OFF)
set(ENABLE_INSTALL OFF)
set(ENABLE_ALL_WARNINGS OFF)
set(JPH_USE_DX12 OFF)
set(JPH_USE_VK OFF)
set(JPH_USE_MTL OFF)
set(JPH_USE_CPU_COMPUTE OFF)
foreach(feature SSE4_1 SSE4_2 AVX AVX2 AVX512 LZCNT TZCNT F16C FMADD)
    set(USE_${feature} OFF)
endforeach()

option(REI_JOLT_OPTIMIZE_DEBUG "Optimize Jolt in the MSVC Debug configuration" OFF)
if(MSVC AND REI_JOLT_OPTIMIZE_DEBUG)
    # Keep Debug symbols and CRT, while replacing Jolt's /Od /Ob0 /RTC1 flags.
    set(OVERRIDE_CXX_FLAGS OFF)
    set(CMAKE_CXX_FLAGS_DEBUG "/GS /O2 /Ob2")
endif()

FetchContent_MakeAvailable(jolt)
if(MSVC AND REI_JOLT_OPTIMIZE_DEBUG)
    set_property(TARGET Jolt PROPERTY MSVC_RUNTIME_CHECKS "")
endif()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set_target_properties(Jolt PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>")

    # The checked-in MSBuild project consumes the same header defines as CMake.
    set(definitions "$<FILTER:$<TARGET_PROPERTY:Jolt,INTERFACE_COMPILE_DEFINITIONS>,INCLUDE,^JPH_>")
    set(macros "$<LIST:TRANSFORM,${definitions},REPLACE,=, >")
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/$<CONFIG>/ReiJoltConfig.h"
        CONTENT "#pragma once\n#define $<JOIN:${macros},\n#define >\n$<$<CONFIG:Release>:#define JPH_NO_DEBUG\n>"
    )
endif()
