#pragma once

#include <mln/gfx/uniform_buffer.hpp>
#include <mln/qrhi/buffer_resource.hpp>

#include <cstdint>
#include <vector>

namespace mln {
namespace qrhi {

class RenderPass;

class UniformBuffer final : public gfx::UniformBuffer {
public:
    UniformBuffer(Context&, const void* data, std::size_t size);
    UniformBuffer(const UniformBuffer&) = delete;
    UniformBuffer(UniformBuffer&&);
    ~UniformBuffer() override;

    const BufferResource& getBufferResource() const { return buffer; }

    UniformBuffer clone() const { return {buffer.getContext(), contents.data(), size}; }

    void update(const void* data, std::size_t dataSize) override;

protected:
    std::vector<uint8_t> contents;
    BufferResource buffer;
};

class UniformBufferArray final : public gfx::UniformBufferArray {
public:
    UniformBufferArray() = default;
    UniformBufferArray(UniformBufferArray&& other)
        : gfx::UniformBufferArray(std::move(other)) {}
    UniformBufferArray(const UniformBufferArray&) = delete;

    UniformBufferArray& operator=(UniformBufferArray&& other) {
        gfx::UniformBufferArray::operator=(std::move(other));
        return *this;
    }
    UniformBufferArray& operator=(const UniformBufferArray& other) {
        gfx::UniformBufferArray::operator=(other);
        return *this;
    }

    void bindQRhi(RenderPass&) const noexcept;
    void bind(gfx::RenderPass& renderPass) override;

private:
    gfx::UniqueUniformBuffer copy(const gfx::UniformBuffer& buffer) override {
        return std::make_unique<UniformBuffer>(static_cast<const UniformBuffer&>(buffer).clone());
    }
};

} // namespace qrhi
} // namespace mln
