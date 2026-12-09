#pragma once

#include <mln/gfx/drawable_builder.hpp>

namespace mln {
namespace software {

class DrawableBuilder final : public gfx::DrawableBuilder {
public:
    DrawableBuilder(std::string name_)
        : gfx::DrawableBuilder(std::move(name_)) {}
    ~DrawableBuilder() override = default;

    using DrawSegment = gfx::Drawable::DrawSegment;
    std::unique_ptr<DrawSegment> createSegment(gfx::DrawMode, SegmentBase&&) override;

protected:
    gfx::UniqueDrawable createDrawable() const override;

    void init() override;
};

} // namespace software
} // namespace mln
