#pragma once

#include <mln/gfx/drawable.hpp>
#include <mln/gfx/draw_mode.hpp>
#include <mln/shaders/segment.hpp>

#include <rhi/qrhi.h>

#include <memory>

namespace mln {

class PaintParameters;

namespace gfx {
class UploadPass;
} // namespace gfx

namespace qrhi {

class Context;
class RenderPass;
class ShaderProgram;

class Drawable : public gfx::Drawable {
public:
    Drawable(std::string name);
    ~Drawable() override;

    void draw(PaintParameters&) const override;

    struct DrawSegment;
    void setIndexData(gfx::IndexVectorBasePtr, std::vector<UniqueDrawSegment> segments) override;
    void setVertices(std::vector<uint8_t>&&, std::size_t, gfx::AttributeDataType) override;

    const gfx::UniformBufferArray& getUniformBuffers() const override;
    gfx::UniformBufferArray& mutableUniformBuffers() override;

    void setVertexAttrId(const size_t);

    void upload(gfx::UploadPass&);

    /// The attribute bindings and vertex layout follow the attributes of the shader, so a new shader rebuilds them on
    /// the next upload.
    void setShader(gfx::ShaderProgramBasePtr) override;

    void updateVertexAttributes(gfx::VertexAttributeArrayPtr,
                                std::size_t vertexCount,
                                gfx::DrawMode,
                                gfx::IndexVectorBasePtr,
                                const SegmentBase* segments,
                                std::size_t segmentCount) override;

protected:
    void buildVertexLayout(Context&);

    /// The bindings of the pass's buffers and the drawable's textures for the program, reused while they are the
    /// same; null when a texture isn't uploaded yet or a required resource is missing.
    QRhiShaderResourceBindings* getResourceBindings(Context&, const RenderPass&, const ShaderProgram&) const;

    class Impl;
    const std::unique_ptr<Impl> impl;
};

} // namespace qrhi
} // namespace mln
