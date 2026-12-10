#include <mln/qrhi/render_pass.hpp>

#include <mln/qrhi/command_encoder.hpp>
#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderable_resource.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/qrhi/uniform_buffer.hpp>

#include <QtGui/QColor>

namespace mln {
namespace qrhi {

RenderPass::RenderPass(CommandEncoder& commandEncoder, const char*, const gfx::RenderPassDescriptor& descriptor_)
    : descriptor(descriptor_),
      context(commandEncoder.getContext()) {
    auto& resource = descriptor.renderable.getResource<RenderableResource>();
    resource.bind();
    auto* target = resource.getRenderTarget();
    if (target && context.getCommandBuffer()) {
        context.prepareDraws();
    }
    if (auto* frame = context.getCommandBuffer(); frame && target) {
        const auto color = descriptor.clearColor.value_or(Color{});
        frame->beginPass(target,
                         QColor::fromRgbF(color.r, color.g, color.b, color.a),
                         {descriptor.clearDepth.value_or(1.0f),
                          static_cast<quint32>(descriptor.clearStencil.value_or(0))},
                         context.takeResourceUpdates());
        commandBuffer = frame;
        renderTarget = target;
    }

    context.performCleanup();
}

RenderPass::~RenderPass() {
    if (commandBuffer) {
        commandBuffer->endPass();
    }
}

QRhiCommandBuffer* RenderPass::getCommandBuffer() const {
    return context.getBackend().getFailure() ? nullptr : commandBuffer;
}

QRhiViewport RenderPass::getViewport(const Range<float>& depthRange) const {
    const auto size = renderTarget ? renderTarget->pixelSize() : QSize();
    return {0, 0, static_cast<float>(size.width()), static_cast<float>(size.height()), depthRange.min, depthRange.max};
}

QRhiScissor RenderPass::getScissor(const gfx::ScissorRect& rect) const {
    const auto height = renderTarget ? renderTarget->pixelSize().height() : 0;
    const auto rectHeight = static_cast<int>(rect.height);
    return {rect.x, height - rect.y - rectHeight, static_cast<int>(rect.width), rectHeight};
}

QRhiScissor RenderPass::getFullScissor() const {
    const auto size = renderTarget ? renderTarget->pixelSize() : QSize();
    return {0, 0, size.width(), size.height()};
}

void RenderPass::setUniformBuffer(std::size_t slot, const gfx::UniformBufferPtr& buffer) noexcept {
    if (slot < uniformBuffers.size()) {
        uniformBuffers[slot] = buffer;
    }
}

const UniformBuffer* RenderPass::getUniformBuffer(std::size_t slot) const noexcept {
    return slot < uniformBuffers.size() ? static_cast<const UniformBuffer*>(uniformBuffers[slot].get()) : nullptr;
}

} // namespace qrhi
} // namespace mln
