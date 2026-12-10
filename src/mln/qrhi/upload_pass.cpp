#include <mln/qrhi/upload_pass.hpp>

#include <mln/qrhi/buffer_resource.hpp>
#include <mln/qrhi/command_encoder.hpp>
#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderable_resource.hpp>
#include <mln/software/attribute_bindings.hpp>

#include <algorithm>

namespace mln {
namespace qrhi {

std::vector<uint32_t> widenIndexes(const void* data, std::size_t size) {
    std::vector<uint32_t> result(size / sizeof(uint16_t));
    if (data) {
        std::copy_n(static_cast<const uint16_t*>(data), result.size(), result.begin());
    }
    return result;
}

UploadPass::UploadPass(gfx::Renderable& renderable, CommandEncoder& commandEncoder_, const char*)
    : commandEncoder(commandEncoder_) {
    renderable.getResource<RenderableResource>().bind();
}

std::unique_ptr<gfx::VertexBufferResource> UploadPass::createVertexBufferResource(const void* data,
                                                                                  const std::size_t size,
                                                                                  const gfx::BufferUsageType,
                                                                                  bool) {
    return std::make_unique<VertexBufferResource>(
        commandEncoder.getContext().createBuffer(QRhiBuffer::Static, QRhiBuffer::VertexBuffer, data, size));
}

void UploadPass::updateVertexBufferResource(gfx::VertexBufferResource& resource, const void* data, std::size_t size) {
    static_cast<VertexBufferResource&>(resource).get().update(data, size, /*offset=*/0);
}

std::unique_ptr<gfx::IndexBufferResource> UploadPass::createIndexBufferResource(const void* data,
                                                                                const std::size_t size,
                                                                                const gfx::BufferUsageType,
                                                                                bool) {
    const auto indexes = widenIndexes(data, size);
    return std::make_unique<IndexBufferResource>(
        commandEncoder.getContext().createBuffer(QRhiBuffer::Static,
                                                 QRhiBuffer::IndexBuffer,
                                                 data ? indexes.data() : nullptr,
                                                 indexes.size() * sizeof(uint32_t)));
}

void UploadPass::updateIndexBufferResource(gfx::IndexBufferResource& resource, const void* data, std::size_t size) {
    const auto indexes = widenIndexes(data, size);
    static_cast<IndexBufferResource&>(resource).get().update(
        indexes.data(), indexes.size() * sizeof(uint32_t), /*offset=*/0);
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
    return software::resolveAttributeBindings<VertexBufferResource>(*this, defaults, overrides, usage, !lastUpdate);
}

gfx::Context& UploadPass::getContext() {
    return commandEncoder.getContext();
}

const gfx::Context& UploadPass::getContext() const {
    return commandEncoder.getContext();
}

} // namespace qrhi
} // namespace mln
