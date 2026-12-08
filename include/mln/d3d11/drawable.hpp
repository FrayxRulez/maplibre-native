#pragma once

#include <mln/gfx/drawable.hpp>
#include <mln/gfx/draw_mode.hpp>
#include <mln/shaders/segment.hpp>

#include <memory>

namespace mln {

class PaintParameters;

namespace gfx {
class UploadPass;
} // namespace gfx

namespace d3d11 {

class RenderPass;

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

    void setShader(gfx::ShaderProgramBasePtr) override;

    void updateVertexAttributes(gfx::VertexAttributeArrayPtr,
                                std::size_t vertexCount,
                                gfx::DrawMode,
                                gfx::IndexVectorBasePtr,
                                const SegmentBase* segments,
                                std::size_t segmentCount) override;

protected:
    void bindAttributes(RenderPass&) const;
    void bindTextures(RenderPass&) const;

    class Impl;
    const std::unique_ptr<Impl> impl;
};

} // namespace d3d11
} // namespace mln
