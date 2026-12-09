#pragma once

#include <mln/gfx/uniform_buffer.hpp>
#include <mln/software/buffer_resource.hpp>

namespace mln {
namespace software {

class RenderPass;

class UniformBuffer final : public gfx::UniformBuffer {
public:
    UniformBuffer(BufferResource&&);
    UniformBuffer(const UniformBuffer&) = delete;
    UniformBuffer(UniformBuffer&&);
    ~UniformBuffer() override;

    const BufferResource& getBufferResource() const { return buffer; }

    /// The contents, `getSize()` bytes aligned to 16 bytes, read by the programs during a draw.
    const uint8_t* data() const noexcept { return buffer.data(); }

    UniformBuffer clone() const { return {buffer.clone()}; }

    void update(const void* data, std::size_t dataSize) override;

protected:
    BufferResource buffer;
};

/// Each ID binds to the render pass slot of the same number. Global, layer and drawable buffers use distinct IDs, so
/// their bindings coexist in the pass.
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

    /// Binds every buffer of the array; the pass keeps its other slots.
    void bindSoftware(RenderPass&) const noexcept;
    void bind(gfx::RenderPass& renderPass) override;

private:
    gfx::UniqueUniformBuffer copy(const gfx::UniformBuffer& buffer) override {
        return std::make_unique<UniformBuffer>(static_cast<const UniformBuffer&>(buffer).clone());
    }
};

} // namespace software
} // namespace mln
