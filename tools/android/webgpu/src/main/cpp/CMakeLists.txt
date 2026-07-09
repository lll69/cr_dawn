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

set(DAWN_DIR "${webgpu_SOURCE_DIR}/../../../../../..")
add_subdirectory(${DAWN_DIR} dawn)
if(TARGET dawn_proc)
    set_target_properties(dawn_proc PROPERTIES
            C_VISIBILITY_PRESET default
            CXX_VISIBILITY_PRESET default
    )

    # 2. Ensure WGPU_EXPORT expands to "default" visibility
    target_compile_definitions(dawn_proc PRIVATE WGPU_IMPLEMENTATION)
    target_compile_definitions(dawn_proc PUBLIC WGPU_SHARED_LIBRARY)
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

target_include_directories(webgpu_jni PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/include
)
target_link_libraries(webgpu_jni PRIVATE android sync
        -Wl,--whole-archive
        dawn_proc
        -Wl,--no-whole-archive
        dawn_common dawn_internal_config log)
target_link_options(webgpu_jni PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,-Bsymbolic")

# Build the bundled Dawn shared library
add_library(webgpu_dawn_shared SHARED BundledDawnWrapper.cpp)
target_link_libraries(webgpu_dawn_shared PRIVATE android
        -Wl,--whole-archive
        webgpu_dawn
        -Wl,--no-whole-archive
        dawn_common dawn_internal_config)
target_link_options(webgpu_dawn_shared PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,-Bsymbolic")

# Copy headers for webgpu_jni over.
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

# Make your library depend on this copy
add_dependencies(webgpu_jni copy_webgpu_header)

# Ensure the copy waits for Dawn to generate the header
add_dependencies(copy_webgpu_header dawn_proc)

# Add unit test build configuration
find_package(googletest REQUIRED CONFIG)
find_package(junit-gtest REQUIRED CONFIG)
add_library(webgpu_wrapper_tests SHARED ./../../androidTest/cpp/webgpu_wrapper_tests.cpp)
target_include_directories(webgpu_wrapper_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/cpp
    ${CMAKE_CURRENT_BINARY_DIR}/dawn/gen/include
)
target_link_libraries(webgpu_wrapper_tests
  PRIVATE
    webgpu_jni
    android
    atomic
    log
    googletest::gtest
    googletest::gmock
    junit-gtest::junit-gtest
)
target_link_options(webgpu_wrapper_tests PRIVATE "-Wl,-z,max-page-size=16384")