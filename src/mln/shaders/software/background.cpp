#include <mln/shaders/software/background.hpp>

#include <mln/shaders/software/common.hpp>

#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using Source = ShaderSource<BuiltIn::BackgroundShader, gfx::Backend::Type::Software>;
constexpr auto positionIndex = Source::attributes[0].index;

struct BackgroundConstants {
    Mat4 matrix;
    Vec4 color;
};
static_assert(sizeof(BackgroundConstants) <= maxConstantsSize && alignof(BackgroundConstants) <= constantsAlignment);

const void* prepare(const ShaderInputs& inputs, void* storage) {
    const auto drawable = inputs.uniform<BackgroundDrawableUBO>(idBackgroundDrawableUBO);
    const auto props = inputs.uniform<BackgroundPropsUBO>(idBackgroundPropsUBO);
    const auto& color = props.color;
    return new (storage) BackgroundConstants{
        .matrix = drawable.matrix,
        .color = {color.r * props.opacity, color.g * props.opacity, color.b * props.opacity, color.a * props.opacity},
    };
}

void vertex(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& background = *static_cast<const BackgroundConstants*>(constants);
    const auto position = inputs.attribute(positionIndex, index);
    out.position = multiply(background.matrix, {position[0], position[1], 0.0f, 1.0f});
}

Vec4 fragment(const ShaderInputs&, const void* constants, const float*) {
    return static_cast<const BackgroundConstants*>(constants)->color;
}

} // namespace

const software::Program ShaderSource<BuiltIn::BackgroundShader, gfx::Backend::Type::Software>::program{
    .prepare = prepare,
    .vertex = vertex,
    .fragment = fragment,
    .varyings = 0,
};

} // namespace shaders
} // namespace mln
