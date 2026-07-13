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

// End2end coverage for transient-attachment memory aliasing. These tests exercise
// the scenarios a placed-resource aliasing implementation must handle: disjoint
// transient lifetimes that may share backing, overlapping lifetimes that must not,
// and the per-submit lifetime scope. They are correctness tests: each transient
// attachment is cleared, drawn into, then resolved (or discarded), and the visible
// resolve target is verified. Aliasing must be invisible to results.

#include <array>
#include <vector>

#include "dawn/native/DawnNative.h"
#include "src/dawn/tests/DawnTest.h"
#include "src/dawn/utils/ComboRenderPipelineDescriptor.h"
#include "src/dawn/utils/WGPUHelpers.h"
#include "src/utils/assert.h"

namespace dawn {
namespace {

class TransientAttachmentAliasingTest : public DawnTest {
  protected:
    void SetUp() override {
        DawnTest::SetUp();

        // The transient-attachment usage is allowed even when the feature is not
        // present (it is a hint and becomes a no-op), so these tests do not skip
        // when the feature is missing - they still validate correct rendering.
    }

    std::vector<wgpu::FeatureName> GetRequiredFeatures() override {
        std::vector<wgpu::FeatureName> requiredFeatures = {};
        if (SupportsFeatures({wgpu::FeatureName::TransientAttachments})) {
            requiredFeatures.push_back(wgpu::FeatureName::TransientAttachments);
        }
        return requiredFeatures;
    }

    bool HasTransientAttachments() const {
        return device.HasFeature(wgpu::FeatureName::TransientAttachments);
    }

    // A pipeline that writes a uniform color to a single MSAA color output.
    wgpu::RenderPipeline CreateColorPipeline(uint32_t sampleCount) {
        utils::ComboRenderPipelineDescriptor desc;
        desc.vertex.module = utils::CreateShaderModule(device, R"(
            @vertex fn main(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
                var pos = array(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
                return vec4f(pos[i], 0.0, 1.0);
            })");
        desc.cFragment.module = utils::CreateShaderModule(device, R"(
            @group(0) @binding(0) var<uniform> uColor : vec4f;
            @fragment fn main() -> @location(0) vec4f {
                return uColor;
            })");
        desc.multisample.count = sampleCount;
        desc.cTargets[0].format = kColorFormat;
        return device.CreateRenderPipeline(&desc);
    }

    wgpu::Texture CreateTransientColor(uint32_t sampleCount) {
        wgpu::TextureDescriptor desc;
        desc.dimension = wgpu::TextureDimension::e2D;
        desc.size = {kWidth, kHeight, 1};
        desc.sampleCount = sampleCount;
        desc.format = kColorFormat;
        desc.usage =
            wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TransientAttachment;
        return device.CreateTexture(&desc);
    }

    wgpu::Texture CreateTransientDepthStencil(uint32_t sampleCount) {
        wgpu::TextureDescriptor desc;
        desc.dimension = wgpu::TextureDimension::e2D;
        desc.size = {kWidth, kHeight, 1};
        desc.sampleCount = sampleCount;
        desc.format = kDepthStencilFormat;
        desc.usage =
            wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TransientAttachment;
        return device.CreateTexture(&desc);
    }

    wgpu::Texture CreateResolveTarget() {
        wgpu::TextureDescriptor desc;
        desc.dimension = wgpu::TextureDimension::e2D;
        desc.size = {kWidth, kHeight, 1};
        desc.sampleCount = 1;
        desc.format = kColorFormat;
        desc.usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::CopySrc;
        return device.CreateTexture(&desc);
    }

    // Encode: clear a transient MSAA color attachment, draw `color`, resolve into
    // `resolveView`, discard the transient (transient attachments cannot be stored).
    void EncodeClearDrawResolve(wgpu::CommandEncoder encoder,
                                wgpu::TextureView transientColorView,
                                wgpu::TextureView resolveView,
                                const wgpu::Color& color,
                                wgpu::RenderPipeline pipeline,
                                wgpu::TextureView transientDepthView = nullptr) {
        utils::ComboRenderPassDescriptor pass({transientColorView});
        pass.cColorAttachments[0].loadOp = wgpu::LoadOp::Clear;
        pass.cColorAttachments[0].clearValue = {0.0f, 0.0f, 0.0f, 0.0f};
        pass.cColorAttachments[0].storeOp = wgpu::StoreOp::Discard;
        pass.cColorAttachments[0].resolveTarget = resolveView;

        if (transientDepthView != nullptr) {
            pass.cDepthStencilAttachmentInfo.view = transientDepthView;
            pass.cDepthStencilAttachmentInfo.depthLoadOp = wgpu::LoadOp::Clear;
            pass.cDepthStencilAttachmentInfo.depthStoreOp = wgpu::StoreOp::Discard;
            pass.cDepthStencilAttachmentInfo.stencilLoadOp = wgpu::LoadOp::Clear;
            pass.cDepthStencilAttachmentInfo.stencilStoreOp = wgpu::StoreOp::Discard;
            pass.depthStencilAttachment = &pass.cDepthStencilAttachmentInfo;
        }

        std::array<float, 4> uColor = {static_cast<float>(color.r), static_cast<float>(color.g),
                                       static_cast<float>(color.b), static_cast<float>(color.a)};
        wgpu::Buffer ubo = utils::CreateBufferFromData(device, uColor.data(), sizeof(uColor),
                                                       wgpu::BufferUsage::Uniform);
        wgpu::BindGroup bg =
            utils::MakeBindGroup(device, pipeline.GetBindGroupLayout(0), {{0, ubo}});

        wgpu::RenderPassEncoder rp = encoder.BeginRenderPass(&pass);
        rp.SetPipeline(pipeline);
        rp.SetBindGroup(0, bg);
        rp.Draw(3);
        rp.End();
    }

    void ExpectResolveColor(wgpu::Texture resolve, const wgpu::Color& color) {
        utils::RGBA8 expected(static_cast<uint8_t>(color.r * 255), static_cast<uint8_t>(color.g * 255),
                              static_cast<uint8_t>(color.b * 255), static_cast<uint8_t>(color.a * 255));
        EXPECT_TEXTURE_EQ(&expected, resolve, {kWidth / 2, kHeight / 2}, {1, 1}, 0,
                          wgpu::TextureAspect::All, /*bytesPerRow=*/0,
                          /*tolerance=*/utils::RGBA8(1, 1, 1, 1));
    }

    static constexpr uint32_t kWidth = 4;
    static constexpr uint32_t kHeight = 4;
    static constexpr uint32_t kSampleCount = 4;
    static constexpr wgpu::TextureFormat kColorFormat = wgpu::TextureFormat::RGBA8Unorm;
    static constexpr wgpu::TextureFormat kDepthStencilFormat =
        wgpu::TextureFormat::Depth24PlusStencil8;

    static constexpr wgpu::Color kRed = {1.0f, 0.0f, 0.0f, 1.0f};
    static constexpr wgpu::Color kGreen = {0.0f, 1.0f, 0.0f, 1.0f};
    static constexpr wgpu::Color kBlue = {0.0f, 0.0f, 1.0f, 1.0f};
};

// Baseline: a single transient MSAA color attachment renders and resolves correctly.
// With aliasing this is the trivial case - one transient, one heap region, one
// NULL-before aliasing barrier at first use.
TEST_P(TransientAttachmentAliasingTest, SingleTransientColor) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);
    wgpu::Texture transient = CreateTransientColor(kSampleCount);
    wgpu::Texture resolve = CreateResolveTarget();

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoder, transient.CreateView(), resolve.CreateView(), kGreen, pipeline);
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    ExpectResolveColor(resolve, kGreen);
}

// Two transient attachments used in SEPARATE, sequential passes within one command
// buffer. Their GPU lifetimes are disjoint, so they are alias candidates: a correct
// aliasing allocator may place both at the same heap offset with an aliasing barrier
// at the second pass. Both resolves must still be correct.
TEST_P(TransientAttachmentAliasingTest, SequentialTransientsDisjointLifetimes) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    wgpu::Texture transientA = CreateTransientColor(kSampleCount);
    wgpu::Texture transientB = CreateTransientColor(kSampleCount);
    wgpu::Texture resolveA = CreateResolveTarget();
    wgpu::Texture resolveB = CreateResolveTarget();

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoder, transientA.CreateView(), resolveA.CreateView(), kRed, pipeline);
    EncodeClearDrawResolve(encoder, transientB.CreateView(), resolveB.CreateView(), kBlue, pipeline);
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    ExpectResolveColor(resolveA, kRed);
    ExpectResolveColor(resolveB, kBlue);
}

// Two transient attachments used together in the SAME render pass (MRT). Their
// lifetimes overlap, so they must NOT be aliased onto the same memory. This guards
// against an over-eager packer that ignores intra-pass overlap.
TEST_P(TransientAttachmentAliasingTest, OverlappingTransientsSamePassMustNotAlias) {
    utils::ComboRenderPipelineDescriptor desc;
    desc.vertex.module = utils::CreateShaderModule(device, R"(
        @vertex fn main(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
            var pos = array(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
            return vec4f(pos[i], 0.0, 1.0);
        })");
    desc.cFragment.module = utils::CreateShaderModule(device, R"(
        struct U { c0 : vec4f, c1 : vec4f }
        @group(0) @binding(0) var<uniform> u : U;
        struct Out { @location(0) c0 : vec4f, @location(1) c1 : vec4f }
        @fragment fn main() -> Out {
            var o : Out;
            o.c0 = u.c0;
            o.c1 = u.c1;
            return o;
        })");
    desc.multisample.count = kSampleCount;
    desc.cFragment.targetCount = 2;
    desc.cTargets[0].format = kColorFormat;
    desc.cTargets[1].format = kColorFormat;
    wgpu::RenderPipeline pipeline = device.CreateRenderPipeline(&desc);

    wgpu::Texture transient0 = CreateTransientColor(kSampleCount);
    wgpu::Texture transient1 = CreateTransientColor(kSampleCount);
    wgpu::Texture resolve0 = CreateResolveTarget();
    wgpu::Texture resolve1 = CreateResolveTarget();

    utils::ComboRenderPassDescriptor pass({transient0.CreateView(), transient1.CreateView()});
    for (uint32_t i = 0; i < 2; ++i) {
        pass.cColorAttachments[i].loadOp = wgpu::LoadOp::Clear;
        pass.cColorAttachments[i].clearValue = {0.0f, 0.0f, 0.0f, 0.0f};
        pass.cColorAttachments[i].storeOp = wgpu::StoreOp::Discard;
    }
    pass.cColorAttachments[0].resolveTarget = resolve0.CreateView();
    pass.cColorAttachments[1].resolveTarget = resolve1.CreateView();

    std::array<float, 8> u = {static_cast<float>(kRed.r),  static_cast<float>(kRed.g),
                              static_cast<float>(kRed.b),  static_cast<float>(kRed.a),
                              static_cast<float>(kBlue.r), static_cast<float>(kBlue.g),
                              static_cast<float>(kBlue.b), static_cast<float>(kBlue.a)};
    wgpu::Buffer ubo =
        utils::CreateBufferFromData(device, u.data(), sizeof(u), wgpu::BufferUsage::Uniform);
    wgpu::BindGroup bg = utils::MakeBindGroup(device, pipeline.GetBindGroupLayout(0), {{0, ubo}});

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    wgpu::RenderPassEncoder rp = encoder.BeginRenderPass(&pass);
    rp.SetPipeline(pipeline);
    rp.SetBindGroup(0, bg);
    rp.Draw(3);
    rp.End();
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    ExpectResolveColor(resolve0, kRed);
    ExpectResolveColor(resolve1, kBlue);
}

// Many transient attachments across many sequential passes in one command buffer.
// Only two are ever alive at a time (each is discarded before the next), so a good
// packer collapses N transients onto a small number of heap regions with an aliasing
// barrier per handoff. Every resolve must be correct.
TEST_P(TransientAttachmentAliasingTest, ManySequentialTransients) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    constexpr uint32_t kCount = 8;
    const std::array<wgpu::Color, 4> palette = {kRed, kGreen, kBlue,
                                                wgpu::Color{1.0f, 1.0f, 0.0f, 1.0f}};

    std::vector<wgpu::Texture> resolves;
    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    for (uint32_t i = 0; i < kCount; ++i) {
        wgpu::Texture transient = CreateTransientColor(kSampleCount);
        wgpu::Texture resolve = CreateResolveTarget();
        EncodeClearDrawResolve(encoder, transient.CreateView(), resolve.CreateView(),
                               palette[i % palette.size()], pipeline);
        resolves.push_back(resolve);
    }
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    for (uint32_t i = 0; i < kCount; ++i) {
        ExpectResolveColor(resolves[i], palette[i % palette.size()]);
    }
}

// Disjoint transient lifetimes split across TWO command buffers in ONE submit. This
// is the per-submit aliasing scope: the packer must see both command buffers to
// realize the two transients never overlap. Both resolves must be correct.
TEST_P(TransientAttachmentAliasingTest, DisjointTransientsAcrossCommandBuffersOneSubmit) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    wgpu::Texture transientA = CreateTransientColor(kSampleCount);
    wgpu::Texture transientB = CreateTransientColor(kSampleCount);
    wgpu::Texture resolveA = CreateResolveTarget();
    wgpu::Texture resolveB = CreateResolveTarget();

    wgpu::CommandEncoder encoderA = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoderA, transientA.CreateView(), resolveA.CreateView(), kRed, pipeline);
    wgpu::CommandBuffer cbA = encoderA.Finish();

    wgpu::CommandEncoder encoderB = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoderB, transientB.CreateView(), resolveB.CreateView(), kGreen,
                           pipeline);
    wgpu::CommandBuffer cbB = encoderB.Finish();

    std::array<wgpu::CommandBuffer, 2> cbs = {cbA, cbB};
    queue.Submit(cbs.size(), cbs.data());

    ExpectResolveColor(resolveA, kRed);
    ExpectResolveColor(resolveB, kGreen);
}

// The same transient texture object reused across TWO separate submits. Per the
// per-submit scope, the texture is re-backed on the second submit; there must be no
// stale contents or missing aliasing barrier between submits.
TEST_P(TransientAttachmentAliasingTest, TransientReusedAcrossSubmits) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    wgpu::Texture transient = CreateTransientColor(kSampleCount);
    wgpu::Texture resolve1 = CreateResolveTarget();
    wgpu::Texture resolve2 = CreateResolveTarget();

    {
        wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
        EncodeClearDrawResolve(encoder, transient.CreateView(), resolve1.CreateView(), kRed,
                               pipeline);
        wgpu::CommandBuffer cb = encoder.Finish();
        queue.Submit(1, &cb);
    }
    {
        wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
        EncodeClearDrawResolve(encoder, transient.CreateView(), resolve2.CreateView(), kBlue,
                               pipeline);
        wgpu::CommandBuffer cb = encoder.Finish();
        queue.Submit(1, &cb);
    }

    ExpectResolveColor(resolve1, kRed);
    ExpectResolveColor(resolve2, kBlue);
}

// A transient MSAA color attachment paired with a transient MSAA depth-stencil
// attachment in the same pass. Both are discarded. Exercises transient depth/stencil
// aliasing (HTILE/metadata re-init) alongside color.
TEST_P(TransientAttachmentAliasingTest, TransientColorAndDepthStencil) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    wgpu::Texture transientColor = CreateTransientColor(kSampleCount);
    wgpu::Texture transientDepth = CreateTransientDepthStencil(kSampleCount);
    wgpu::Texture resolve = CreateResolveTarget();

    // Note: pipeline has no depth-stencil state here; this exercises attachment
    // allocation/aliasing of a transient depth-stencil surface that is cleared and
    // discarded without depth testing. A reviewer may want a depth-testing variant.
    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoder, transientColor.CreateView(), resolve.CreateView(), kGreen,
                           pipeline, transientDepth.CreateView());
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    ExpectResolveColor(resolve, kGreen);
}

// A single-sample (non-MSAA) transient attachment. Transient attachments are not
// restricted to MSAA; a placed-resource path must handle sampleCount==1 too.
TEST_P(TransientAttachmentAliasingTest, SingleSampleTransient) {
    // sampleCount 1 means no resolve; verify via a copy from the transient is not
    // possible (transient forbids CopySrc), so render into it then into a
    // non-transient sibling. Here we simply exercise allocation + clear/discard of a
    // single-sample transient used as the sole attachment, resolving is skipped.
    wgpu::RenderPipeline pipeline = CreateColorPipeline(1);

    wgpu::Texture transient = CreateTransientColor(1);

    utils::ComboRenderPassDescriptor pass({transient.CreateView()});
    pass.cColorAttachments[0].loadOp = wgpu::LoadOp::Clear;
    pass.cColorAttachments[0].clearValue = {0.0f, 0.0f, 0.0f, 0.0f};
    pass.cColorAttachments[0].storeOp = wgpu::StoreOp::Discard;

    std::array<float, 4> u = {static_cast<float>(kRed.r), static_cast<float>(kRed.g),
                              static_cast<float>(kRed.b), static_cast<float>(kRed.a)};
    wgpu::Buffer ubo =
        utils::CreateBufferFromData(device, u.data(), sizeof(u), wgpu::BufferUsage::Uniform);
    wgpu::BindGroup bg = utils::MakeBindGroup(device, pipeline.GetBindGroupLayout(0), {{0, ubo}});

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    wgpu::RenderPassEncoder rp = encoder.BeginRenderPass(&pass);
    rp.SetPipeline(pipeline);
    rp.SetBindGroup(0, bg);
    rp.Draw(3);
    rp.End();
    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    // No visible verification target (single-sample transient cannot be copied). The
    // test asserts allocation + encode + submit succeed without error.
}

// A transient attachment interleaved with a non-transient (ordinary) attachment in
// alternating passes. The ordinary attachment must never share memory with the
// transient; only transients participate in aliasing.
TEST_P(TransientAttachmentAliasingTest, TransientInterleavedWithNonTransient) {
    wgpu::RenderPipeline pipeline = CreateColorPipeline(kSampleCount);

    wgpu::Texture transient = CreateTransientColor(kSampleCount);
    wgpu::Texture resolveTransient = CreateResolveTarget();

    // Ordinary (non-transient) MSAA attachment that is resolved and stored.
    wgpu::TextureDescriptor ordDesc;
    ordDesc.dimension = wgpu::TextureDimension::e2D;
    ordDesc.size = {kWidth, kHeight, 1};
    ordDesc.sampleCount = kSampleCount;
    ordDesc.format = kColorFormat;
    ordDesc.usage = wgpu::TextureUsage::RenderAttachment;
    wgpu::Texture ordinary = device.CreateTexture(&ordDesc);
    wgpu::Texture resolveOrdinary = CreateResolveTarget();

    wgpu::CommandEncoder encoder = device.CreateCommandEncoder();
    EncodeClearDrawResolve(encoder, transient.CreateView(), resolveTransient.CreateView(), kRed,
                           pipeline);

    // Ordinary attachment pass: clear, draw, resolve, discard the MSAA surface.
    {
        utils::ComboRenderPassDescriptor pass({ordinary.CreateView()});
        pass.cColorAttachments[0].loadOp = wgpu::LoadOp::Clear;
        pass.cColorAttachments[0].clearValue = {0.0f, 0.0f, 0.0f, 0.0f};
        pass.cColorAttachments[0].storeOp = wgpu::StoreOp::Discard;
        pass.cColorAttachments[0].resolveTarget = resolveOrdinary.CreateView();

        std::array<float, 4> u = {static_cast<float>(kBlue.r), static_cast<float>(kBlue.g),
                                  static_cast<float>(kBlue.b), static_cast<float>(kBlue.a)};
        wgpu::Buffer ubo =
            utils::CreateBufferFromData(device, u.data(), sizeof(u), wgpu::BufferUsage::Uniform);
        wgpu::BindGroup bg =
            utils::MakeBindGroup(device, pipeline.GetBindGroupLayout(0), {{0, ubo}});
        wgpu::RenderPassEncoder rp = encoder.BeginRenderPass(&pass);
        rp.SetPipeline(pipeline);
        rp.SetBindGroup(0, bg);
        rp.Draw(3);
        rp.End();
    }

    wgpu::CommandBuffer cb = encoder.Finish();
    queue.Submit(1, &cb);

    ExpectResolveColor(resolveTransient, kRed);
    ExpectResolveColor(resolveOrdinary, kBlue);
}

DAWN_INSTANTIATE_TEST(TransientAttachmentAliasingTest,
                      D3D11Backend(),
                      D3D12Backend(),
                      D3D12Backend({}, {"use_d3d12_resource_heap_tier2"}),
                      D3D12Backend({}, {"use_d3d12_render_pass"}),
                      MetalBackend(),
                      OpenGLBackend(),
                      OpenGLESBackend(),
                      VulkanBackend());

}  // namespace
}  // namespace dawn
