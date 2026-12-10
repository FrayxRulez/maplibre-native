#pragma once

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/drawable.hpp>
#include <mln/qrhi/uniform_buffer.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/gfx/drawable_impl.hpp>
#include <mln/gfx/index_buffer.hpp>
#include <mln/shaders/segment.hpp>

#include <rhi/qrhi.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace qrhi {

/// The attributes of one buffer with one stride and first vertex, read through one vertex input binding.
struct VertexStream {
    /// Null for the inputs without data, which read the zero vertex once per instance.
    const gfx::VertexBufferResource* resource;
    uint32_t stride;
    uint32_t vertexOffset;
};

/// The identities of the resources bound by a set of bindings, by binding and then by sampler slot.
using ResourceIds = std::array<quint64, firstSamplerBinding + 2 * shaders::maxTextureCountPerShader>;

class Drawable::Impl final {
public:
    ~Impl() {
        if (resourceBindings) {
            context->releaseLater(resourceBindings);
        }
    }

    std::vector<UniqueDrawSegment> segments;

    gfx::IndexVectorBasePtr indexes;
    std::size_t vertexCount = 0;
    gfx::AttributeDataType vertexType = gfx::AttributeDataType::Invalid;

    gfx::AttributeBindingArray attributeBindings;

    /// Built with the attribute bindings for the program's inputs; empty until then.
    std::vector<VertexStream> streams;
    QRhiVertexInputLayout vertexLayout;

    Context* context = nullptr;
    QRhiShaderResourceBindings* resourceBindings = nullptr;
    ResourceIds resourceIds{};

    UniformBufferArray uniformBuffers;

    std::size_t vertexAttrId = 0;
};

struct Drawable::DrawSegment final : public gfx::Drawable::DrawSegment {
    DrawSegment(gfx::DrawMode mode_, SegmentBase&& segment_)
        : gfx::Drawable::DrawSegment(mode_, std::move(segment_)) {}
    ~DrawSegment() override = default;
};

} // namespace qrhi
} // namespace mln
