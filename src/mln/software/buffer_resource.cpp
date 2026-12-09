#include <mln/software/buffer_resource.hpp>

#include <mln/software/context.hpp>

#include <cassert>
#include <cstring>
#include <utility>

namespace mln {
namespace software {

namespace {

constexpr std::size_t blockSize = 16;

std::size_t blockCount(std::size_t size) noexcept {
    return size / blockSize + (size % blockSize != 0 ? 1 : 0);
}

} // namespace

BufferResource::BufferResource(Context& context_, const void* data_, std::size_t size_)
    : context(&context_),
      storage(blockCount(size_)),
      size(size_) {
    if (data_ && size) {
        std::memcpy(storage.data(), data_, size);
    }
}

BufferResource::BufferResource(BufferResource&& other) noexcept
    : context(std::exchange(other.context, nullptr)),
      storage(std::move(other.storage)),
      size(std::exchange(other.size, 0)) {}

BufferResource::~BufferResource() = default;

BufferResource& BufferResource::operator=(BufferResource&& other) noexcept {
    context = std::exchange(other.context, nullptr);
    storage = std::move(other.storage);
    size = std::exchange(other.size, 0);
    return *this;
}

BufferResource BufferResource::clone() const {
    if (!context) {
        return {};
    }
    return {*context, data(), size};
}

void BufferResource::update(const void* data_, std::size_t updateSize, std::size_t offset) {
    assert(context);
    if (!context || !data_ || updateSize == 0 || updateSize > size || offset > size - updateSize) {
        assert(updateSize <= size && offset <= size - updateSize);
        return;
    }
    std::memcpy(reinterpret_cast<uint8_t*>(storage.data()) + offset, data_, updateSize);
}

const uint8_t* BufferResource::data() const noexcept {
    return storage.empty() ? nullptr : reinterpret_cast<const uint8_t*>(storage.data());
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

} // namespace software
} // namespace mln
