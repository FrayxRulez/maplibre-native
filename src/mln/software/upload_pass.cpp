#include <mln/software/upload_pass.hpp>

#include <mln/software/buffer_resource.hpp>
#include <mln/software/command_encoder.hpp>
#include <mln/software/context.hpp>
#include <mln/software/renderable_resource.hpp>
#include <mln/software/attribute_bindings.hpp>

namespace mln {
namespace software {

UploadPass::UploadPass(gfx::Renderable& renderable, CommandEncoder& commandEncoder_, const char*)
    : commandEncoder(commandEncoder_) {
    renderable.getResource<RenderableResource>().bind();
}

std::unique_ptr<gfx::VertexBufferResource> UploadPass::createVertexBufferResource(const void* data,
                                                                                  const std::size_t size,
                                                                                  const gfx::BufferUsageType,
                                                                                  bool) {
    return std::make_unique<VertexBufferResource>(commandEncoder.getContext().createBuffer(data, size));
}

void UploadPass::updateVertexBufferResource(gfx::VertexBufferResource& resource, const void* data, std::size_t size) {
    static_cast<VertexBufferResource&>(resource).get().update(data, size, /*offset=*/0);
}

std::unique_ptr<gfx::IndexBufferResource> UploadPass::createIndexBufferResource(const void* data,
                                                                                const std::size_t size,
                                                                                const gfx::BufferUsageType,
                                                                                bool) {
    return std::make_unique<IndexBufferResource>(commandEncoder.getContext().createBuffer(data, size));
}

void UploadPass::updateIndexBufferResource(gfx::IndexBufferResource& resource, const void* data, std::size_t size) {
    static_cast<IndexBufferResource&>(resource).get().update(data, size, /*offset=*/0);
}

gfx::AttributeBindingArray UploadPass::buildAttributeBindings(
    const std::size_t,
    const gfx::AttributeDataType,
    const std::size_t,
    const std::vector<std::uint8_t>&,
    const gfx::VertexAttributeArray& defaults,
    const gfx::VertexAttributeArray& overrides,
    const gfx::BufferUsageType usage,
    const std::optional<std::chrono::duration<double>> lastUpdate,
    /*out*/ std::vector<std::unique_ptr<gfx::VertexBufferResource>>&) {
    return resolveAttributeBindings<VertexBufferResource>(*this, defaults, overrides, usage, !lastUpdate);
}

gfx::Context& UploadPass::getContext() {
    return commandEncoder.getContext();
}

const gfx::Context& UploadPass::getContext() const {
    return commandEncoder.getContext();
}

} // namespace software
} // namespace mln
