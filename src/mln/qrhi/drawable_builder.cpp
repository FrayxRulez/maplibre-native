#include <mln/qrhi/drawable_builder.hpp>

#include <mln/qrhi/drawable.hpp>
#include <mln/qrhi/drawable_impl.hpp>

namespace mln {
namespace qrhi {

gfx::UniqueDrawable DrawableBuilder::createDrawable() const {
    return std::make_unique<Drawable>(drawableName.empty() ? name : drawableName);
}

std::unique_ptr<gfx::Drawable::DrawSegment> DrawableBuilder::createSegment(gfx::DrawMode mode, SegmentBase&& seg) {
    return std::make_unique<Drawable::DrawSegment>(mode, std::move(seg));
}

void DrawableBuilder::init() {
    static_cast<Drawable&>(*currentDrawable).setVertexAttrId(vertexAttrId);
    finalizeGeometry();
}

} // namespace qrhi
} // namespace mln
