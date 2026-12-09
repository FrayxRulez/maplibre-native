#pragma once

#include <mln/gfx/index_buffer.hpp>
#include <mln/gfx/renderbuffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/vertex_buffer.hpp>

#include <memory>
#include <vector>

namespace mln {
namespace gfx {
class Renderable;
class VertexVectorBase;
using VertexVectorBasePtr = std::shared_ptr<VertexVectorBase>;
} // namespace gfx

namespace software {

class CommandEncoder;
class Context;

class RenderbufferResource : public gfx::RenderbufferResource {
public:
    RenderbufferResource() = default;
};

/// Buffers live in CPU memory, so this pass only creates and updates them, on the render thread.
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

    std::unique_ptr<gfx::IndexBufferResource> createIndexBufferResource(const void* data,
                                                                        std::size_t size,
                                                                        gfx::BufferUsageType,
                                                                        bool persistent) override;
    void updateIndexBufferResource(gfx::IndexBufferResource&, const void* data, std::size_t size) override;

    /// The buffer of a shared vertex vector, created on first use and kept in the vector, so it outlives the bucket's
    /// release of the vector's data; updated when the vector changed.
    const gfx::UniqueVertexBufferResource& getBuffer(const gfx::VertexVectorBasePtr&,
                                                     gfx::BufferUsageType,
                                                     bool forceUpdate);

    /// One binding per program attribute, at the attribute's index: a provided attribute binds its buffer with its
    /// offset, stride and vertex offset; an attribute the drawable doesn't provide binds no buffer and reads zero; a
    /// property the program reads from a uniform buffer has no attribute and no binding.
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

} // namespace software
} // namespace mln
