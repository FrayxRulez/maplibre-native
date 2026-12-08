#include <mln/d3d11/buffer_resource.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/util/logging.hpp>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <new>

namespace mln {
namespace d3d11 {

namespace {

// Constant buffers must be a multiple of 16 bytes, and D3D11 refuses empty buffers.
std::size_t allocationSize(std::size_t size, UINT bindFlags) {
    if (bindFlags & D3D11_BIND_CONSTANT_BUFFER) {
        return std::max<std::size_t>(16, (size + 15) & ~std::size_t{15});
    }
    return std::max<std::size_t>(16, size);
}

} // namespace

BufferResource::BufferResource(
    Context& context_, const void* data, std::size_t size_, UINT bindFlags_, bool dynamic_)
    : context(&context_),
      size(size_),
      bindFlags(bindFlags_),
      dynamic(dynamic_) {
    const auto allocated = allocationSize(size, bindFlags);

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(allocated);
    desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    desc.BindFlags = bindFlags;
    desc.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;

    // The initial data has to cover the whole allocation, which can be larger than the request.
    std::vector<std::uint8_t> initial;
    D3D11_SUBRESOURCE_DATA initialData{};
    if (data && allocated == size) {
        initialData.pSysMem = data;
    } else {
        initial.resize(allocated);
        if (data) {
            std::memcpy(initial.data(), data, size);
        }
        initialData.pSysMem = initial.data();
    }

    if (FAILED(context->getDevice()->CreateBuffer(&desc, &initialData, &buffer))) {
        Log::Error(Event::Render, "D3D11: CreateBuffer failed for " + std::to_string(size) + " bytes");
        throw std::bad_alloc();
    }

    if (dynamic) {
        shadow.assign(static_cast<const std::uint8_t*>(initialData.pSysMem),
                      static_cast<const std::uint8_t*>(initialData.pSysMem) + allocated);
    }
}

BufferResource::BufferResource(BufferResource&& other) noexcept
    : context(other.context),
      buffer(std::move(other.buffer)),
      size(other.size),
      bindFlags(other.bindFlags),
      dynamic(other.dynamic),
      shadow(std::move(other.shadow)) {}

BufferResource::~BufferResource() = default;

BufferResource& BufferResource::operator=(BufferResource&& other) noexcept {
    context = other.context;
    buffer = std::move(other.buffer);
    size = other.size;
    bindFlags = other.bindFlags;
    dynamic = other.dynamic;
    shadow = std::move(other.shadow);
    return *this;
}

BufferResource BufferResource::clone() const {
    if (!buffer) {
        return {};
    }
    if (dynamic) {
        return {*context, shadow.data(), size, bindFlags, dynamic};
    }

    BufferResource copy{*context, nullptr, size, bindFlags, dynamic};
    context->getDeviceContext()->CopyResource(copy.buffer.Get(), buffer.Get());
    return copy;
}

void BufferResource::update(const void* data, std::size_t updateSize, std::size_t offset) {
    assert(buffer);
    if (!buffer || !data || updateSize == 0 || offset + updateSize > size) {
        assert(offset + updateSize <= size);
        return;
    }

    auto* deviceContext = context->getDeviceContext();
    if (dynamic) {
        std::memcpy(shadow.data() + offset, data, updateSize);

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(deviceContext->Map(buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, shadow.data(), shadow.size());
            deviceContext->Unmap(buffer.Get(), 0);
        }
        return;
    }

    const D3D11_BOX box{static_cast<UINT>(offset), 0, 0, static_cast<UINT>(offset + updateSize), 1, 1};
    deviceContext->UpdateSubresource(buffer.Get(), 0, &box, data, 0, 0);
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

} // namespace d3d11
} // namespace mln
