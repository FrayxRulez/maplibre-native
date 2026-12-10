#pragma once

#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/gfx/vertex_vector.hpp>

#include <algorithm>
#include <cassert>
#include <memory>

namespace mln {
namespace software {

// The attribute bindings of the software and QRhi passes, which differ only in their buffers: `Pass` creates and
// updates them with `createVertexBufferResource` and `updateVertexBufferResource`, as `Resource`, which has
// `getSizeInBytes`, `getLastUpdated` and `setLastUpdated`.

/// What a shared vertex vector keeps of its buffer.
struct VertexBuffer : public gfx::VertexBufferBase {
    ~VertexBuffer() override = default;

    std::unique_ptr<gfx::VertexBufferResource> resource;
};

inline const gfx::UniqueVertexBufferResource noVertexBuffer;

/// The buffer of a shared vertex vector, created on first use and kept in the vector, so it outlives the bucket's
/// release of the vector's data; updated when the vector changed.
template <typename Resource, typename Pass>
const gfx::UniqueVertexBufferResource& sharedVertexBuffer(Pass& pass,
                                                          const gfx::VertexVectorBasePtr& vec,
                                                          const gfx::BufferUsageType usage,
                                                          bool forceUpdate) {
    if (vec) {
        const auto rawBufSize = vec->getRawCount() * vec->getRawSize();

        // If we already have a buffer...
        if (auto* rawData = static_cast<VertexBuffer*>(vec->getBuffer()); rawData && rawData->resource) {
            auto& resource = static_cast<Resource&>(*rawData->resource);

            // If it's changed, update it
            if (rawBufSize <= resource.getSizeInBytes()) {
                if ((forceUpdate && vec->hasRawData()) || vec->isModifiedAfter(resource.getLastUpdated())) {
                    pass.updateVertexBufferResource(resource, vec->getRawData(), rawBufSize);
                    resource.setLastUpdated(vec->getLastModified());
                }
                return rawData->resource;
            }
        }
        // Otherwise, create a new one
        if (rawBufSize > 0) {
            auto buffer_ = std::make_unique<VertexBuffer>();
            buffer_->resource = pass.createVertexBufferResource(
                vec->getRawData(), rawBufSize, usage, /*persistent=*/false);
            vec->setBuffer(std::move(buffer_));
            return static_cast<VertexBuffer*>(vec->getBuffer())->resource;
        }
    }
    return noVertexBuffer;
}

/// The buffer of the attribute's shared vertex vector, or of its own raw data, which moves into a new buffer.
template <typename Resource, typename Pass>
const gfx::UniqueVertexBufferResource& attributeVertexBuffer(Pass& pass,
                                                             gfx::VertexAttribute& attrib,
                                                             const gfx::BufferUsageType usage,
                                                             bool forceUpdate) {
    if (!attrib.getBuffer()) {
        if (const auto& sharedRawData = attrib.getSharedRawData()) {
            return sharedVertexBuffer<Resource>(pass, sharedRawData, usage, forceUpdate);
        }
        const auto& rawData = attrib.getRawData();
        if (!rawData.empty()) {
            attrib.setBuffer(
                pass.createVertexBufferResource(rawData.data(), rawData.size(), usage, /*persistent=*/false));
            attrib.setRawData({});
            attrib.setDirty(false);
        } else {
            assert(false);
        }
    }
    return attrib.getBuffer();
}

/// One binding per program attribute, at the attribute's index: a provided attribute binds its buffer with its offset,
/// stride and vertex offset; an attribute the drawable doesn't provide binds no buffer and reads zero; a property the
/// program reads from a uniform buffer has no attribute and no binding.
template <typename Resource, typename Pass>
gfx::AttributeBindingArray resolveAttributeBindings(Pass& pass,
                                                    const gfx::VertexAttributeArray& defaults,
                                                    const gfx::VertexAttributeArray& overrides,
                                                    const gfx::BufferUsageType usage,
                                                    bool forceUpdate) {
    gfx::AttributeBindingArray bindings;
    bindings.resize(defaults.allocatedSize());

    // For each attribute in the program, with the corresponding default and optional override...
    const auto resolveAttr = [&](const size_t, auto& default_, auto& override_) -> void {
        auto& effectiveAttr = override_ ? *override_ : default_;
        const auto index = static_cast<std::size_t>(default_.getIndex());
        bindings.resize(std::max(bindings.size(), index + 1));

        if (!override_) {
            // No attribute was provided, read zero.
            bindings[index] = {
                .attribute = {.dataType = default_.getDataType(), .offset = 0},
                .vertexStride = 0,
                .vertexBufferResource = nullptr,
                .vertexOffset = 0,
                .bufferIndex = static_cast<uint32_t>(index),
            };
            return;
        }

        if (const auto& buffer_ = sharedVertexBuffer<Resource>(
                pass, effectiveAttr.getSharedRawData(), usage, forceUpdate)) {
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
        if (const auto& buffer_ = attributeVertexBuffer<Resource>(
                pass, effectiveAttr, gfx::BufferUsageType::StaticDraw, forceUpdate)) {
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

} // namespace software
} // namespace mln
