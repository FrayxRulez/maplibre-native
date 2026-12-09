#include <mln/software/uniform_buffer.hpp>

#include <mln/software/context.hpp>
#include <mln/software/render_pass.hpp>
#include <mln/util/logging.hpp>

#include <cassert>
#include <string>

namespace mln {
namespace software {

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

void UniformBuffer::update(const void* data_, std::size_t dataSize) {
    assert(dataSize <= size);
    if (dataSize > size) {
        Log::Error(Event::General,
                   "Mismatched size given to UBO update, expected max " + std::to_string(size) + ", got " +
                       std::to_string(dataSize));
        return;
    }

    buffer.getContext().renderingStats().numUniformUpdates++;
    buffer.getContext().renderingStats().uniformUpdateBytes += dataSize;
    buffer.update(data_, dataSize, /*offset=*/0);
}

void UniformBufferArray::bindSoftware(RenderPass& renderPass) const noexcept {
    for (size_t id = 0; id < allocatedSize(); id++) {
        if (const auto& uniformBuffer = get(id)) {
            renderPass.setUniformBuffer(id, uniformBuffer);
        }
    }
}

void UniformBufferArray::bind(gfx::RenderPass& renderPass) {
    bindSoftware(static_cast<RenderPass&>(renderPass));
}

} // namespace software
} // namespace mln
