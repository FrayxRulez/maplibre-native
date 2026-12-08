#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/d3d11/drawable.hpp>
#include <mln/d3d11/uniform_buffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/drawable_impl.hpp>
#include <mln/gfx/index_buffer.hpp>
#include <mln/shaders/segment.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace d3d11 {

class Drawable::Impl final {
public:
    std::vector<UniqueDrawSegment> segments;

    gfx::IndexVectorBasePtr indexes;
    std::size_t vertexCount = 0;
    gfx::AttributeDataType vertexType = gfx::AttributeDataType::Invalid;

    gfx::AttributeBindingArray attributeBindings;

    std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements;
    std::size_t inputElementsHash = 0;

    UniformBufferArray uniformBuffers;

    std::size_t vertexAttrId = 0;
};

struct Drawable::DrawSegment final : public gfx::Drawable::DrawSegment {
    DrawSegment(gfx::DrawMode mode_, SegmentBase&& segment_)
        : gfx::Drawable::DrawSegment(mode_, std::move(segment_)) {}
    ~DrawSegment() override = default;
};

} // namespace d3d11
} // namespace mln
