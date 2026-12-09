#include <mln/shaders/software/clipping_mask.hpp>

#include <mln/shaders/software/common.hpp>

#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using Source = ShaderSource<BuiltIn::ClippingMaskProgram, gfx::Backend::Type::Software>;
constexpr auto positionIndex = Source::attributes[0].index;

struct ClipConstants {
    Mat4 matrix;
};
static_assert(sizeof(ClipConstants) <= maxConstantsSize && alignof(ClipConstants) <= constantsAlignment);

const void* prepare(const ShaderInputs& inputs, void* storage) {
    return new (storage) ClipConstants{inputs.uniform<ClipUBO>(idClippingMaskUBO).matrix};
}

void vertex(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& clip = *static_cast<const ClipConstants*>(constants);
    const auto position = inputs.attribute(positionIndex, index);
    out.position = multiply(clip.matrix, {position[0], position[1], 0.0f, 1.0f});
}

} // namespace

const software::Program ShaderSource<BuiltIn::ClippingMaskProgram, gfx::Backend::Type::Software>::program{
    .prepare = prepare,
    .vertex = vertex,
    .fragment = nullptr,
    .varyings = 0,
};

} // namespace shaders
} // namespace mln
