#include <mln/software/render_pass.hpp>

#include <mln/software/command_encoder.hpp>
#include <mln/software/context.hpp>
#include <mln/software/renderable_resource.hpp>
#include <mln/software/uniform_buffer.hpp>

#include <optional>

namespace mln {
namespace software {

RenderPass::RenderPass(CommandEncoder& commandEncoder, const char*, const gfx::RenderPassDescriptor& descriptor_)
    : descriptor(descriptor_),
      context(commandEncoder.getContext()) {
    auto& resource = descriptor.renderable.getResource<RenderableResource>();
    resource.bind();
    framebuffer = resource.getFramebuffer();

    Rasterizer::clear(framebuffer, descriptor.clearColor, descriptor.clearDepth, descriptor.clearStencil);

    context.performCleanup();
}

RenderPass::~RenderPass() = default;

void RenderPass::clearStencil(uint8_t value) {
    Rasterizer::clear(framebuffer, std::nullopt, std::nullopt, static_cast<int32_t>(value));
}

void RenderPass::setUniformBuffer(std::size_t slot, const gfx::UniformBufferPtr& buffer) noexcept {
    if (slot < uniformBuffers.size()) {
        uniformBuffers[slot] = buffer;
    }
}

const UniformBuffer* RenderPass::getUniformBuffer(std::size_t slot) const noexcept {
    return slot < uniformBuffers.size() ? static_cast<const UniformBuffer*>(uniformBuffers[slot].get()) : nullptr;
}

} // namespace software
} // namespace mln
