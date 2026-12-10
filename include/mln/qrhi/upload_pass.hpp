#pragma once

#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/renderbuffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/vertex_buffer.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace gfx {
class Renderable;
} // namespace gfx

namespace qrhi {

class CommandEncoder;
class Context;

/// The engine's 16-bit indices as 32-bit ones, so the first index of every segment is four-byte aligned.
std::vector<uint32_t> widenIndexes(const void* data, std::size_t size);

class RenderbufferResource : public gfx::RenderbufferResource {
public:
    RenderbufferResource() = default;
};

class UploadPass final : public gfx::UploadPass {
public:
    UploadPass(gfx::Renderable&, CommandEncoder&, const char* name);
    ~UploadPass() override = default;

    gfx::Context& getContext() override;
    const gfx::Context& getContext() const override;

    std::unique_ptr<gfx::VertexBufferResource> createVertexBufferResource(const void* data,
                                                                          std::size_t size,
                                                                          gfx::BufferUsageType,
                                                                          bool persistent) override;
    void updateVertexBufferResource(gfx::VertexBufferResource&, const void* data, std::size_t size) override;

    /// Index data arrives as 16-bit indices and is stored widened, see `widenIndexes`.
    std::unique_ptr<gfx::IndexBufferResource> createIndexBufferResource(const void* data,
                                                                        std::size_t size,
                                                                        gfx::BufferUsageType,
                                                                        bool persistent) override;
    void updateIndexBufferResource(gfx::IndexBufferResource&, const void* data, std::size_t size) override;

    /// One binding per program attribute, by the software backend's rules: see `software::resolveAttributeBindings`.
    gfx::AttributeBindingArray buildAttributeBindings(
        const std::size_t vertexCount,
        const gfx::AttributeDataType vertexType,
        const std::size_t vertexAttributeIndex,
        const std::vector<std::uint8_t>& vertexData,
        const gfx::VertexAttributeArray& defaults,
        const gfx::VertexAttributeArray& overrides,
        gfx::BufferUsageType,
        const std::optional<std::chrono::duration<double>> lastUpdate,
        /*out*/ std::vector<std::unique_ptr<gfx::VertexBufferResource>>& outBuffers) override;

private:
    void pushDebugGroup(const char*) override {}
    void popDebugGroup() override {}

    CommandEncoder& commandEncoder;
};

} // namespace qrhi
} // namespace mln
