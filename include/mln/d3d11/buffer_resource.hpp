#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/vertex_buffer.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <vector>

namespace mln {
namespace d3d11 {

class Context;

class BufferResource {
public:
    BufferResource() = default;

    /// @param bindFlags D3D11_BIND_* flags.
    /// @param dynamic Written by the CPU every frame: constant buffers, which are always replaced whole.
    BufferResource(Context&, const void* data, std::size_t size, UINT bindFlags, bool dynamic);
    BufferResource(BufferResource&&) noexcept;
    BufferResource(const BufferResource&) = delete;
    ~BufferResource();

    BufferResource& operator=(BufferResource&&) noexcept;
    BufferResource& operator=(const BufferResource&) = delete;

    explicit operator bool() const noexcept { return buffer != nullptr; }

    BufferResource clone() const;

    void update(const void* data, std::size_t size, std::size_t offset);

    ID3D11Buffer* get() const noexcept { return buffer.Get(); }
    std::size_t getSizeInBytes() const noexcept { return size; }
    Context& getContext() const noexcept { return *context; }

protected:
    Context* context = nullptr;
    ComPtr<ID3D11Buffer> buffer;
    std::size_t size = 0;
    UINT bindFlags = 0;
    bool dynamic = false;

    // A dynamic buffer can only be replaced whole, so partial updates go through this copy.
    std::vector<std::uint8_t> shadow;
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

} // namespace d3d11
} // namespace mln
