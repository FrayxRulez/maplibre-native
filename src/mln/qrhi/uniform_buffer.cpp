#include <mln/qrhi/uniform_buffer.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/render_pass.hpp>
#include <mln/util/logging.hpp>

#include <cassert>
#include <cstring>
#include <string>

namespace mln {
namespace qrhi {

namespace {

std::vector<uint8_t> initialContents(const void* data, std::size_t size) {
    if (!data) {
        return std::vector<uint8_t>(size);
    }
    const auto bytes = static_cast<const uint8_t*>(data);
    return std::vector<uint8_t>(bytes, bytes + size);
}

} // namespace

UniformBuffer::UniformBuffer(Context& context, const void* data, std::size_t size_)
    : gfx::UniformBuffer(size_),
      contents(initialContents(data, size_)),
      buffer(context, QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, contents.data(), size_) {
    if (buffer) {
        context.renderingStats().numUniformBuffers++;
        context.renderingStats().memUniformBuffers += static_cast<int>(size);
    }
}

UniformBuffer::UniformBuffer(UniformBuffer&& other)
    : gfx::UniformBuffer(std::move(other)),
      contents(std::move(other.contents)), // NOLINT(bugprone-use-after-move)
      buffer(std::move(other.buffer)) {}   // NOLINT(bugprone-use-after-move)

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
    if (!data || dataSize == 0) {
        return;
    }
    std::memcpy(contents.data(), data, dataSize);
    if (buffer) {
        buffer.getContext().renderingStats().numUniformUpdates++;
        buffer.getContext().renderingStats().uniformUpdateBytes += dataSize;
        buffer.update(data, dataSize, /*offset=*/0);
    }
}

void UniformBufferArray::bindQRhi(RenderPass& renderPass) const noexcept {
    for (size_t id = 0; id < allocatedSize(); id++) {
        if (const auto& uniformBuffer = get(id)) {
            renderPass.setUniformBuffer(id, uniformBuffer);
        }
    }
}

void UniformBufferArray::bind(gfx::RenderPass& renderPass) {
    bindQRhi(static_cast<RenderPass&>(renderPass));
}

} // namespace qrhi
} // namespace mln
