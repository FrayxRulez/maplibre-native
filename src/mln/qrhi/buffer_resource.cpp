#include <mln/qrhi/buffer_resource.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderer_backend.hpp>

#include <algorithm>
#include <cassert>
#include <string>
#include <utility>

namespace mln {
namespace qrhi {

namespace {

// Uniform blocks are read in 16-byte rows, and no API accepts an empty buffer.
quint32 allocationSize(std::size_t size) noexcept {
    return static_cast<quint32>(std::max<std::size_t>(16, (size + 15) & ~std::size_t{15}));
}

} // namespace

BufferResource::BufferResource(
    Context& context_, QRhiBuffer::Type type, QRhiBuffer::UsageFlags usage, const void* data, std::size_t size_)
    : context(&context_),
      size(size_) {
    auto& backend = context->getBackend();
    auto* created = backend.getRhi().newBuffer(type, usage, allocationSize(size));
    if (!created->create()) {
        context->releaseLater(created);
        backend.fail("a buffer of " + std::to_string(size) + " bytes couldn't be created");
        return;
    }
    buffer = created;
    if (data) {
        update(data, size, /*offset=*/0);
    }
}

BufferResource::BufferResource(BufferResource&& other) noexcept
    : context(std::exchange(other.context, nullptr)),
      buffer(std::exchange(other.buffer, nullptr)),
      size(std::exchange(other.size, 0)) {}

BufferResource::~BufferResource() {
    release();
}

BufferResource& BufferResource::operator=(BufferResource&& other) noexcept {
    if (this != &other) {
        release();
        context = std::exchange(other.context, nullptr);
        buffer = std::exchange(other.buffer, nullptr);
        size = std::exchange(other.size, 0);
    }
    return *this;
}

void BufferResource::release() noexcept {
    if (buffer) {
        context->releaseLater(std::exchange(buffer, nullptr));
    }
}

void BufferResource::update(const void* data, std::size_t updateSize, std::size_t offset) {
    if (!buffer || !data || updateSize == 0 || updateSize > size || offset > size - updateSize) {
        assert(updateSize <= size && offset <= size - updateSize);
        return;
    }
    auto* updates = context->getResourceUpdates();
    if (!updates) {
        return;
    }
    const auto start = static_cast<quint32>(offset);
    const auto length = static_cast<quint32>(updateSize);
    if (buffer->type() == QRhiBuffer::Dynamic) {
        updates->updateDynamicBuffer(buffer, start, length, data);
    } else {
        updates->uploadStaticBuffer(buffer, start, length, data);
    }
}

VertexBufferResource::VertexBufferResource(BufferResource&& ptr) noexcept
    : buffer(std::move(ptr)) {
    if (buffer) {
        auto& stats = buffer.getContext().renderingStats();
        stats.numVertexBuffers++;
        stats.memVertexBuffers += static_cast<int>(buffer.getSizeInBytes());
    }
}

VertexBufferResource::~VertexBufferResource() noexcept {
    if (buffer) {
        auto& stats = buffer.getContext().renderingStats();
        stats.numVertexBuffers--;
        stats.memVertexBuffers -= static_cast<int>(buffer.getSizeInBytes());
    }
}

IndexBufferResource::IndexBufferResource(BufferResource&& ptr) noexcept
    : buffer(std::move(ptr)) {
    if (buffer) {
        auto& stats = buffer.getContext().renderingStats();
        stats.numIndexBuffers++;
        stats.memIndexBuffers += static_cast<int>(buffer.getSizeInBytes());
    }
}

IndexBufferResource::~IndexBufferResource() noexcept {
    if (buffer) {
        auto& stats = buffer.getContext().renderingStats();
        stats.numIndexBuffers--;
        stats.memIndexBuffers -= static_cast<int>(buffer.getSizeInBytes());
    }
}

} // namespace qrhi
} // namespace mln
