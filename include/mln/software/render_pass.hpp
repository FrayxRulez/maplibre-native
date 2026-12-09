#pragma once

#include <mln/gfx/render_pass.hpp>
#include <mln/gfx/uniform_buffer.hpp>
#include <mln/software/rasterizer.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace mln {
namespace software {

class CommandEncoder;
class Context;
class UniformBuffer;

/// Binds the target, applies the clears, and holds the uniform buffers bound for the draws of the pass. Lives on the
/// render thread while the target stays alive and sized.
class RenderPass final : public gfx::RenderPass {
public:
    RenderPass(CommandEncoder&, const char* name, const gfx::RenderPassDescriptor&);
    ~RenderPass() override;

    const gfx::RenderPassDescriptor& getDescriptor() const { return descriptor; }
    Context& getContext() const { return context; }

    /// The storage of the bound target, which the draws of the pass write.
    const Framebuffer& getFramebuffer() const { return framebuffer; }

    void clearStencil(uint8_t value);

    /// Binds a uniform buffer to the slot of the same number, releasing the buffer bound there before.
    void setUniformBuffer(std::size_t slot, const gfx::UniformBufferPtr&) noexcept;

    /// The uniform buffer bound to a slot, or null. It stays alive while it is bound.
    const UniformBuffer* getUniformBuffer(std::size_t slot) const noexcept;

private:
    void pushDebugGroup(const char*) override {}
    void popDebugGroup() override {}

    gfx::RenderPassDescriptor descriptor;
    Context& context;
    Framebuffer framebuffer;
    std::array<gfx::UniformBufferPtr, maxUniformSlots> uniformBuffers;
};

} // namespace software
} // namespace mln
