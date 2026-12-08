#include <mln/d3d11/upload_pass.hpp>

#include <mln/d3d11/buffer_resource.hpp>
#include <mln/d3d11/command_encoder.hpp>
#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/d3d11/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>

#include <algorithm>
#include <cassert>

namespace mln {
namespace d3d11 {

UploadPass::UploadPass(gfx::Renderable& renderable, CommandEncoder& commandEncoder_, const char*)
    : commandEncoder(commandEncoder_) {
    renderable.getResource<RenderableResource>().bind();
}

std::unique_ptr<gfx::VertexBufferResource> UploadPass::createVertexBufferResource(const void* data,
                                                                                  const std::size_t size,
                                                                                  const gfx::BufferUsageType,
                                                                                  bool) {
    return std::make_unique<VertexBufferResource>(
        commandEncoder.getContext().createBuffer(data, size, D3D11_BIND_VERTEX_BUFFER, /*dynamic=*/false));
}

void UploadPass::updateVertexBufferResource(gfx::VertexBufferResource& resource, const void* data, std::size_t size) {
    static_cast<VertexBufferResource&>(resource).get().update(data, size, /*offset=*/0);
}

std::unique_ptr<gfx::IndexBufferResource> UploadPass::createIndexBufferResource(const void* data,
                                                                                const std::size_t size,
                                                                                const gfx::BufferUsageType,
                                                                                bool) {
    return std::make_unique<IndexBufferResource>(
        commandEncoder.getContext().createBuffer(data, size, D3D11_BIND_INDEX_BUFFER, /*dynamic=*/false));
}

void UploadPass::updateIndexBufferResource(gfx::IndexBufferResource& resource, const void* data, std::size_t size) {
    static_cast<IndexBufferResource&>(resource).get().update(data, size, /*offset=*/0);
}

struct VertexBuffer : public gfx::VertexBufferBase {
    ~VertexBuffer() override = default;

    std::unique_ptr<gfx::VertexBufferResource> resource;
};

namespace {
const std::unique_ptr<gfx::VertexBufferResource> noBuffer;
} // namespace

const gfx::UniqueVertexBufferResource& UploadPass::getBuffer(const gfx::VertexVectorBasePtr& vec,
                                                             const gfx::BufferUsageType usage,
                                                             bool forceUpdate) {
    if (vec) {
        const auto* rawBufPtr = vec->getRawData();
        const auto rawBufSize = vec->getRawCount() * vec->getRawSize();

        // If we already have a buffer...
        if (auto* rawData = static_cast<VertexBuffer*>(vec->getBuffer()); rawData && rawData->resource) {
            auto& resource = static_cast<VertexBufferResource&>(*rawData->resource);

            // If it's changed, update it
            if (rawBufSize <= resource.getSizeInBytes()) {
                if (forceUpdate || vec->isModifiedAfter(resource.getLastUpdated())) {
                    updateVertexBufferResource(resource, rawBufPtr, rawBufSize);
                    resource.setLastUpdated(vec->getLastModified());
                }
                return rawData->resource;
            }
        }
        // Otherwise, create a new one
        if (rawBufSize > 0) {
            auto buffer_ = std::make_unique<VertexBuffer>();
            buffer_->resource = createVertexBufferResource(rawBufPtr, rawBufSize, usage, /*persistent=*/false);
            vec->setBuffer(std::move(buffer_));
            return static_cast<VertexBuffer*>(vec->getBuffer())->resource;
        }
    }
    return noBuffer;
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
    gfx::AttributeBindingArray bindings;
    bindings.resize(defaults.allocatedSize());

    // For each attribute in the program, with the corresponding default and optional override...
    const auto resolveAttr = [&](const size_t, auto& default_, auto& override_) -> void {
        auto& effectiveAttr = override_ ? *override_ : default_;
        const auto& defaultAttr = static_cast<const VertexAttribute&>(default_);
        const auto index = static_cast<std::size_t>(defaultAttr.getIndex());
        bindings.resize(std::max(bindings.size(), index + 1));

        if (!override_) {
            // No attribute was provided, read zero.
            bindings[index] = {
                .attribute = {.dataType = defaultAttr.getDataType(), .offset = 0},
                .vertexStride = 0,
                .vertexBufferResource = nullptr,
                .vertexOffset = 0,
                .bufferIndex = static_cast<uint32_t>(index),
            };
            return;
        }

        if (const auto& buffer_ = getBuffer(effectiveAttr.getSharedRawData(), usage, !lastUpdate)) {
            bindings[index] = {
                .attribute = {effectiveAttr.getSharedType(), effectiveAttr.getSharedOffset()},
                .vertexStride = effectiveAttr.getSharedStride(),
                .vertexBufferResource = buffer_.get(),
                .vertexOffset = effectiveAttr.getSharedVertexOffset(),
                .bufferIndex = static_cast<uint32_t>(index),
            };
            return;
        }

        assert(effectiveAttr.getStride() > 0);
        if (const auto& buffer_ = VertexAttribute::getBuffer(
                effectiveAttr, *this, gfx::BufferUsageType::StaticDraw, !lastUpdate)) {
            bindings[index] = {
                .attribute = {effectiveAttr.getDataType(), /*offset=*/0},
                .vertexStride = static_cast<uint32_t>(effectiveAttr.getStride()),
                .vertexBufferResource = buffer_.get(),
                .vertexOffset = 0,
                .bufferIndex = static_cast<uint32_t>(index),
            };
            return;
        }
        assert(false);
    };

    // For each provided attribute that's not used by the program, clear the dirty flag.
    const auto missingAttr = [&](const size_t, auto& missingAttr) -> void {
        missingAttr->setDirty(false);
    };

    defaults.resolve(overrides, resolveAttr, missingAttr);

    return bindings;
}

gfx::Context& UploadPass::getContext() {
    return commandEncoder.getContext();
}

const gfx::Context& UploadPass::getContext() const {
    return commandEncoder.getContext();
}

} // namespace d3d11
} // namespace mln
