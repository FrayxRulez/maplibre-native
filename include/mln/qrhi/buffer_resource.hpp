#pragma once

#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/vertex_buffer.hpp>

#include <rhi/qrhi.h>

#include <chrono>
#include <cstddef>
#include <memory>

namespace mln {
namespace qrhi {

class Context;

/// Created and written on the render thread, released from any thread; writes go to the pending resource updates.
class BufferResource {
public:
    BufferResource() = default;

    BufferResource(Context&, QRhiBuffer::Type, QRhiBuffer::UsageFlags, const void* data, std::size_t size);
    BufferResource(BufferResource&&) noexcept;
    BufferResource(const BufferResource&) = delete;
    ~BufferResource();

    BufferResource& operator=(BufferResource&&) noexcept;
    BufferResource& operator=(const BufferResource&) = delete;

    explicit operator bool() const noexcept { return buffer != nullptr; }

    void update(const void* data, std::size_t size, std::size_t offset);

    QRhiBuffer* get() const noexcept { return buffer; }
    std::size_t getSizeInBytes() const noexcept { return size; }
    Context& getContext() const noexcept { return *context; }

private:
    void release() noexcept;

    Context* context = nullptr;
    QRhiBuffer* buffer = nullptr;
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

} // namespace qrhi
} // namespace mln
