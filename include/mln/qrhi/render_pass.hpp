#pragma once

#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/scissor_rect.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/util/range.hpp>

#include <rhi/qrhi.h>

#include <array>
#include <cstddef>

namespace mln {
namespace qrhi {

class CommandEncoder;
class Context;
class UniformBuffer;

class RenderPass final : public gfx::RenderPass {
public:
    RenderPass(CommandEncoder&, const char* name, const gfx::RenderPassDescriptor&);
    ~RenderPass() override;

    const gfx::RenderPassDescriptor& getDescriptor() const { return descriptor; }
    Context& getContext() const { return context; }

    /// Null when the pass didn't begin and once the backend failed.
    QRhiCommandBuffer* getCommandBuffer() const;
    QRhiRenderTarget* getRenderTarget() const { return renderTarget; }

    /// The whole target with the depth range; QRhi viewports and scissors are bottom-left based.
    QRhiViewport getViewport(const Range<float>& depthRange) const;
    /// The map's scissor, which is top-left based.
    QRhiScissor getScissor(const gfx::ScissorRect&) const;
    QRhiScissor getFullScissor() const;

    void setUniformBuffer(std::size_t slot, const gfx::UniformBufferPtr&) noexcept;
    const UniformBuffer* getUniformBuffer(std::size_t slot) const noexcept;

private:
    void pushDebugGroup(const char*) override {}
    void popDebugGroup() override {}

    gfx::RenderPassDescriptor descriptor;
    Context& context;
    QRhiCommandBuffer* commandBuffer = nullptr;
    QRhiRenderTarget* renderTarget = nullptr;
    std::array<gfx::UniformBufferPtr, shaders::maxUBOCountPerShader> uniformBuffers;
};

} // namespace qrhi
} // namespace mln
