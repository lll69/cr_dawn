# Copyright 2024 The Dawn & Tint Authors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice, this
#    list of conditions and the following disclaimer.
#
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# 3. Neither the name of the copyright holder nor the names of its
#    contributors may be used to endorse or promote products derived from
#    this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

cmake_policy(SET CMP0048 NEW)
project(webgpu VERSION 1.1.0 LANGUAGES CXX)

cmake_minimum_required(VERSION 3.22.1)

# Hide non-public symbols; set before dawn subdirectory is imported.
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

set(DAWN_BUILD_MONOLITHIC_LIBRARY STATIC)

# Explicitly force disable unused backends and validation before Dawn CMake import
set(ENABLE_SPIRV_VALIDATION OFF CACHE BOOL "" FORCE)
set(DAWN_ENABLE_SPIRV_VALIDATION OFF CACHE BOOL "" FORCE)
set(DAWN_ENABLE_OPENGLES OFF CACHE BOOL "" FORCE)
set(DAWN_ENABLE_DESKTOP_GL OFF CACHE BOOL "" FORCE)
set(DAWN_ENABLE_NULL OFF CACHE BOOL "" FORCE)
set(DAWN_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(DAWN_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(DAWN_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(DAWN_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(DAWN_BUILD_PROTOBUF OFF CACHE BOOL "" FORCE)

set(TINT_ENABLE_IR_DUMPING OFF CACHE BOOL "" FORCE)
set(TINT_ENABLE_IR_VALIDATION_ASSERTS OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_GLSL_VALIDATOR OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_CMD_TOOLS OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_IR_BINARY OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_HLSL_WRITER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_MSL_WRITER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_GLSL_WRITER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_NULL_WRITER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_SPV_READER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_WGSL_WRITER OFF CACHE BOOL "" FORCE)
set(TINT_BUILD_SYNTAX_TREE_WRITER OFF CACHE BOOL "" FORCE)
set(SPIRV_TOOLS_BUILD_STATIC ON CACHE BOOL "" FORCE)

set(DAWN_DIR "${webgpu_SOURCE_DIR}/../../../../../..")
add_subdirectory(${DAWN_DIR} dawn)
if(TARGET dawn_proc)
    set_target_properties(dawn_proc PROPERTIES
            C_VISIBILITY_PRESET default
            CXX_VISIBILITY_PRESET default
    )
    target_compile_definitions(dawn_proc PRIVATE WGPU_IMPLEMENTATION)
    target_compile_definitions(dawn_proc PUBLIC WGPU_SHARED_LIBRARY)
endif()

if(TARGET webgpu_dawn_objects)
    set_target_properties(webgpu_dawn_objects PROPERTIES
            C_VISIBILITY_PRESET default
            CXX_VISIBILITY_PRESET default
    )
    target_compile_definitions(webgpu_dawn_objects PRIVATE WGPU_IMPLEMENTATION)
    target_compile_definitions(webgpu_dawn_objects PUBLIC WGPU_SHARED_LIBRARY)
endif()

list(INSERT CMAKE_MODULE_PATH 0 "${DAWN_DIR}/src/cmake")
include(DawnCompilerChecks)

# Make the library exposing both Dawn's API and the JNI methods.
find_package(Python3 REQUIRED)
DawnJSONGenerator(
    TARGET "jni"
    PRINT_NAME "Dawn JNI binding"
    OUTPUT_SOURCES WEBGPU_JNI_SOURCES
    OUTPUT_HEADERS WEBGPU_JNI_HEADERS
)

# 1. Thin JNI shared library for WebView-backed runtime mode
add_library(webgpu_jni SHARED)
target_sources(webgpu_jni PRIVATE
    ${WEBGPU_JNI_SOURCES}
    ${WEBGPU_JNI_HEADERS}
    GPUImportedAHB.cpp
    JNIContext.cpp
    JNIContext.h
    Util.cpp
    WebViewDawnProcMapper.cpp
)
target_compile_definitions(webgpu_jni PRIVATE WGPU_IMPLEMENTATION=1 WEBGPU_ALLOW_EXPERIMENTAL_APIS=1 WEBGPU_ALLOW_CONDITIONAL_APIS=1)
target_include_directories(webgpu_jni PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/include
    ${DAWN_DIR}/include
)
target_link_libraries(webgpu_jni PRIVATE android sync
        -Wl,--whole-archive
        dawn_proc
        -Wl,--no-whole-archive
        dawn_common dawn_internal_config log)
target_compile_options(webgpu_jni PRIVATE "-Os" "-flto" "-fvisibility=hidden" "-fvisibility-inlines-hidden" "-fno-exceptions" "-fno-rtti")
target_link_options(webgpu_jni PRIVATE
    "-Wl,-z,max-page-size=16384"
    "-Wl,-Bsymbolic"
    "-flto"
    "-Wl,--icf=all"
    "-Wl,--gc-sections"
    "-Wl,--undefined-version"
    "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/webgpu.map"
)

# 2. Unified monolithic shared library for standalone Bundled Dawn mode (matching official Jetpack libwebgpu_c_bundled.so)
add_library(webgpu_c_bundled SHARED)
target_sources(webgpu_c_bundled PRIVATE
    ${WEBGPU_JNI_SOURCES}
    ${WEBGPU_JNI_HEADERS}
    GPUImportedAHB.cpp
    JNIContext.cpp
    JNIContext.h
    Util.cpp
    WebViewDawnProcMapper.cpp
)
target_compile_definitions(webgpu_c_bundled PRIVATE WEBGPU_C_BUNDLED=1 WGPU_IMPLEMENTATION=1 WEBGPU_ALLOW_EXPERIMENTAL_APIS=1 WEBGPU_ALLOW_CONDITIONAL_APIS=1)
target_include_directories(webgpu_c_bundled PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/include
    ${DAWN_DIR}/include
)
target_link_libraries(webgpu_c_bundled PRIVATE android sync
        -Wl,--whole-archive
        webgpu_dawn
        -Wl,--no-whole-archive
        dawn_common dawn_internal_config log)
target_compile_options(webgpu_c_bundled PRIVATE "-Os" "-flto" "-fvisibility=hidden" "-fvisibility-inlines-hidden" "-fno-exceptions" "-fno-rtti")
target_link_options(webgpu_c_bundled PRIVATE
    "-Wl,-z,max-page-size=16384"
    "-Wl,-Bsymbolic"
    "-flto"
    "-Wl,--gc-sections"
    "-Wl,--icf=all"
    "-Wl,--undefined-version"
    "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/webgpu.map"
)

# Copy headers for webgpu_jni and webgpu_c_bundled over.
add_custom_target(copy_webgpu_header
                   DEPENDS ${WEBGPU_JNI_HEADERS}
                   COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_SOURCE_DIR}/gen"
                   COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/gen/include/webgpu
                   COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/gen/include/dawn
                   COMMAND ${CMAKE_COMMAND} -E copy
                           ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp/webgpu.h
                           ${CMAKE_SOURCE_DIR}/gen/include/webgpu/webgpu.h
                   COMMAND ${CMAKE_COMMAND} -E copy
                           ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp/webgpu_android.h
                           ${CMAKE_SOURCE_DIR}/gen/include/webgpu/webgpu_android.h
                   COMMAND ${CMAKE_COMMAND} -E copy
                           ${DAWN_DIR}/include/dawn/webgpu.h
                           ${CMAKE_SOURCE_DIR}/gen/include/dawn/webgpu.h
                   COMMAND ${CMAKE_COMMAND} -E copy
                           ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp/webgpu_android.h
                           ${CMAKE_SOURCE_DIR}/gen/include/dawn/webgpu_android.h)

# Make both libraries depend on header generation
add_dependencies(webgpu_jni copy_webgpu_header)
add_dependencies(webgpu_c_bundled copy_webgpu_header)

# Ensure the copy waits for Dawn to generate the header
add_dependencies(copy_webgpu_header dawn_proc)
