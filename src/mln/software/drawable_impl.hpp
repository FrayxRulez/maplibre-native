#pragma once

#include <mln/software/drawable.hpp>
#include <mln/software/uniform_buffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/drawable_impl.hpp>
#include <mln/gfx/index_buffer.hpp>
#include <mln/shaders/segment.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace software {

class Drawable::Impl final {
public:
    std::vector<UniqueDrawSegment> segments;

    gfx::IndexVectorBasePtr indexes;
    std::size_t vertexCount = 0;
    gfx::AttributeDataType vertexType = gfx::AttributeDataType::Invalid;

    gfx::AttributeBindingArray attributeBindings;

    UniformBufferArray uniformBuffers;

    std::size_t vertexAttrId = 0;
};

struct Drawable::DrawSegment final : public gfx::Drawable::DrawSegment {
    DrawSegment(gfx::DrawMode mode_, SegmentBase&& segment_)
        : gfx::Drawable::DrawSegment(mode_, std::move(segment_)) {}
    ~DrawSegment() override = default;
};

} // namespace software
} // namespace mln
