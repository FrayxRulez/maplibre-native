#pragma once

#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/vertex_buffer.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace software {

class Context;

/// The CPU storage of a vertex, index or uniform buffer: `getSizeInBytes()` bytes, aligned to 16 bytes and padded with
/// zeros to a multiple of 16. Created, updated, read and destroyed on the render thread.
class BufferResource {
public:
    BufferResource() = default;

    /// @param data The initial contents, or null for zeros.
    BufferResource(Context&, const void* data, std::size_t size);
    BufferResource(BufferResource&&) noexcept;
    BufferResource(const BufferResource&) = delete;
    ~BufferResource();

    BufferResource& operator=(BufferResource&&) noexcept;
    BufferResource& operator=(const BufferResource&) = delete;

    explicit operator bool() const noexcept { return context != nullptr; }

    BufferResource clone() const;

    /// Copies `size` bytes to `offset`; an update that doesn't fit in the buffer is refused.
    void update(const void* data, std::size_t size, std::size_t offset);

    /// Null when the buffer is empty.
    const uint8_t* data() const noexcept;
    std::size_t getSizeInBytes() const noexcept { return size; }
    Context& getContext() const noexcept { return *context; }

protected:
    struct alignas(16) Block {
        uint8_t bytes[16];
    };

    Context* context = nullptr;
    std::vector<Block> storage;
    std::size_t size = 0;
};

class VertexBufferResource : public gfx::VertexBufferResource {
public:
    VertexBufferResource(BufferResource&&) noexcept;
    ~VertexBufferResource() noexcept override;

    std::size_t getSizeInBytes() const noexcept { return buffer.getSizeInBytes(); }
    BufferResource& get() noexcept { return buffer; }
    const BufferResource& get() const noexcept { return buffer; }

    std::chrono::duration<double> getLastUpdated() const { return lastUpdated; }
    void setLastUpdated(std::chrono::duration<double> time) { lastUpdated = time; }

protected:
    BufferResource buffer;
    std::chrono::duration<double> lastUpdated{};
};

class IndexBufferResource : public gfx::IndexBufferResource {
public:
    IndexBufferResource(BufferResource&&) noexcept;
    ~IndexBufferResource() noexcept override;

    std::size_t getSizeInBytes() const noexcept { return buffer.getSizeInBytes(); }
    BufferResource& get() noexcept { return buffer; }
    const BufferResource& get() const noexcept { return buffer; }

protected:
    BufferResource buffer;
};

using UniqueVertexBufferResource = std::unique_ptr<VertexBufferResource>;

} // namespace software
} // namespace mln
