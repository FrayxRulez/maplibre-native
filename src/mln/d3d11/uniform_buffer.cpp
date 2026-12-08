#include <mln/d3d11/uniform_buffer.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/render_pass.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/util/logging.hpp>

#include <cassert>

namespace mln {
namespace d3d11 {

UniformBuffer::UniformBuffer(BufferResource&& buffer_)
    : gfx::UniformBuffer(buffer_.getSizeInBytes()),
      buffer(std::move(buffer_)) {
    buffer.getContext().renderingStats().numUniformBuffers++;
    buffer.getContext().renderingStats().memUniformBuffers += static_cast<int>(size);
}

UniformBuffer::UniformBuffer(UniformBuffer&& other)
    : gfx::UniformBuffer(std::move(other)),
      buffer(std::move(other.buffer)) {} // NOLINT(bugprone-use-after-move)

UniformBuffer::~UniformBuffer() {
    if (buffer) {
        buffer.getContext().renderingStats().numUniformBuffers--;
        buffer.getContext().renderingStats().memUniformBuffers -= static_cast<int>(size);
    }
}

void UniformBuffer::update(const void* data, std::size_t dataSize) {
    assert(dataSize <= size);
    if (dataSize > size) {
        Log::Error(Event::General,
                   "Mismatched size given to UBO update, expected max " + std::to_string(size) + ", got " +
                       std::to_string(dataSize));
        return;
    }

    buffer.getContext().renderingStats().numUniformUpdates++;
    buffer.getContext().renderingStats().uniformUpdateBytes += dataSize;
    buffer.update(data, dataSize, /*offset=*/0);
}

void UniformBufferArray::bindD3D11(RenderPass& renderPass) const noexcept {
    for (size_t id = 0; id < allocatedSize(); id++) {
        const auto& uniformBuffer = get(id);
        if (!uniformBuffer) {
            continue;
        }
        const auto& resource = static_cast<UniformBuffer&>(*uniformBuffer).getBufferResource();
        renderPass.setConstantBuffer(static_cast<UINT>(id),
                                     resource.get(),
                                     /*vertex=*/id != shaders::idDrawableReservedFragmentOnlyUBO,
                                     /*fragment=*/id != shaders::idDrawableReservedVertexOnlyUBO);
    }
}

void UniformBufferArray::bind(gfx::RenderPass& renderPass) {
    bindD3D11(static_cast<RenderPass&>(renderPass));
}

} // namespace d3d11
} // namespace mln
