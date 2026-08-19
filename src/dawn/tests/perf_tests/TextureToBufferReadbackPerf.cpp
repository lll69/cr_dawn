// Copyright 2026 The Dawn & Tint Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this
//    list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its
//    contributors may be used to endorse or promote products derived from
//    this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifdef UNSAFE_BUFFERS_BUILD
// TODO(crbug.com/40285824): Remove this and convert code to safer constructs.
#pragma allow_unsafe_buffers
#endif

#include <array>
#include <vector>

#include "src/dawn/tests/perf_tests/DawnPerfTest.h"
#include "src/dawn/utils/WGPUHelpers.h"

namespace dawn {
namespace {

constexpr unsigned int kNumIterations = 5;
constexpr unsigned int kBytesPerTexel = 4;

// Sample texture dimensions covering a range of copy/readback sizes.
enum class TextureSize {
    Size_64x64,
    Size_256x256,
    Size_512x512,
    Size_1024x1024,
    Size_4096x4096,
};

uint32_t GetTextureDimension(TextureSize size) {
    switch (size) {
        case TextureSize::Size_64x64:
            return 64;
        case TextureSize::Size_256x256:
            return 256;
        case TextureSize::Size_512x512:
            return 512;
        case TextureSize::Size_1024x1024:
            return 1024;
        case TextureSize::Size_4096x4096:
            return 4096;
    }
    DAWN_UNREACHABLE();
}

struct TextureToBufferReadbackParams : AdapterTestParam {
    TextureToBufferReadbackParams(const AdapterTestParam& param, TextureSize textureSize)
        : AdapterTestParam(param), textureSize(textureSize) {}

    TextureSize textureSize;
};

std::ostream& operator<<(std::ostream& ostream, const TextureToBufferReadbackParams& param) {
    ostream << static_cast<const AdapterTestParam&>(param);

    switch (param.textureSize) {
        case TextureSize::Size_64x64:
            ostream << "_Size_64x64";
            break;
        case TextureSize::Size_256x256:
            ostream << "_Size_256x256";
            break;
        case TextureSize::Size_512x512:
            ostream << "_Size_512x512";
            break;
        case TextureSize::Size_1024x1024:
            ostream << "_Size_1024x1024";
            break;
        case TextureSize::Size_4096x4096:
            ostream << "_Size_4096x4096";
            break;
    }

    return ostream;
}

// Test copying a texture to a buffer and then mapping the buffer for reading,
// |kNumIterations| times per step.
class TextureToBufferReadbackPerf
    : public DawnPerfTestWithParams<TextureToBufferReadbackParams> {
  public:
    TextureToBufferReadbackPerf()
        : DawnPerfTestWithParams(kNumIterations, 1),
          dimension(GetTextureDimension(GetParam().textureSize)) {}
    ~TextureToBufferReadbackPerf() override = default;

  protected:
    void SetUpPerfTest() override;

  private:
    void Step() override;

    void MapReadAndWait(const wgpu::Buffer& buffer, size_t size);

    uint32_t dimension;
    wgpu::Texture texture;
    std::array<wgpu::Buffer, kNumIterations> readbackBuffers;
    std::vector<uint8_t> readbackData;
};

void TextureToBufferReadbackPerf::SetUpPerfTest() {
    wgpu::TextureDescriptor textureDesc = {};
    textureDesc.dimension = wgpu::TextureDimension::e2D;
    textureDesc.size = {dimension, dimension, 1};
    textureDesc.format = wgpu::TextureFormat::RGBA8Unorm;
    textureDesc.usage = wgpu::TextureUsage::CopySrc | wgpu::TextureUsage::CopyDst |
                        wgpu::TextureUsage::RenderAttachment;
    texture = device.CreateTexture(&textureDesc);

    // Initialize the texture contents once so the readback copies real data.
    std::vector<uint8_t> initialData(static_cast<size_t>(dimension) * dimension *
                                     kBytesPerTexel);
    wgpu::TexelCopyTextureInfo texelCopyTextureInfo =
        utils::CreateTexelCopyTextureInfo(texture, 0, {0, 0, 0});
    wgpu::TexelCopyBufferLayout texelCopyBufferLayout =
        utils::CreateTexelCopyBufferLayout(0, dimension * kBytesPerTexel, dimension);
    wgpu::Extent3D copySize = {dimension, dimension, 1};
    queue.WriteTexture(&texelCopyTextureInfo, initialData.data(), initialData.size(),
                       &texelCopyBufferLayout, &copySize);

    readbackData.resize(initialData.size());
}

void TextureToBufferReadbackPerf::MapReadAndWait(const wgpu::Buffer& buffer, size_t size) {
    wgpu::Future future =
        buffer.MapAsync(wgpu::MapMode::Read, 0, size, wgpu::CallbackMode::WaitAnyOnly,
                        [](wgpu::MapAsyncStatus status, wgpu::StringView) {
                            ASSERT_EQ(wgpu::MapAsyncStatus::Success, status);
                        });
    wgpu::FutureWaitInfo waitInfo = {future};
    GetInstance().WaitAny(1, &waitInfo, UINT64_MAX);
    ASSERT_TRUE(waitInfo.completed);
}

void TextureToBufferReadbackPerf::Step() {
    const size_t bufferSize = static_cast<size_t>(dimension) * dimension * kBytesPerTexel;

    // Create the readback buffers fresh on every step so they are always uninitialized when
    // the copy executes, making the cost of any lazy zero-init part of the measurement.
    wgpu::BufferDescriptor bufferDesc = {};
    bufferDesc.size = bufferSize;
    bufferDesc.usage = wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead;
    for (auto& buffer : readbackBuffers) {
        buffer = device.CreateBuffer(&bufferDesc);
    }

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    for (unsigned int i = 0; i < kNumIterations; ++i) {
        wgpu::TexelCopyTextureInfo texelCopyTextureInfo =
            utils::CreateTexelCopyTextureInfo(texture, 0, {0, 0, 0});
        wgpu::TexelCopyBufferInfo texelCopyBufferInfo = utils::CreateTexelCopyBufferInfo(
            readbackBuffers[i], 0, dimension * kBytesPerTexel, dimension);
        wgpu::Extent3D copySize = {dimension, dimension, 1};
        encoder.CopyTextureToBuffer(&texelCopyTextureInfo, &texelCopyBufferInfo, &copySize);
    }
    wgpu::CommandBuffer commands = encoder.Finish();
    queue.Submit(1, &commands);

    for (unsigned int i = 0; i < kNumIterations; ++i) {
        MapReadAndWait(readbackBuffers[i], bufferSize);
        // Read the mapped memory back to include the CPU read cost in the measurement.
        memcpy(readbackData.data(), readbackBuffers[i].GetConstMappedRange(0, bufferSize),
               bufferSize);
        readbackBuffers[i].Unmap();
    }
}

TEST_P(TextureToBufferReadbackPerf, Run) {
    RunTest();
}

DAWN_INSTANTIATE_TEST_P(TextureToBufferReadbackPerf,
                        {D3D12Backend(), D3D11Backend(), MetalBackend(), OpenGLBackend(),
                         VulkanBackend()},
                        {TextureSize::Size_64x64, TextureSize::Size_256x256,
                         TextureSize::Size_512x512, TextureSize::Size_1024x1024,
                         TextureSize::Size_4096x4096});

}  // anonymous namespace
}  // namespace dawn
