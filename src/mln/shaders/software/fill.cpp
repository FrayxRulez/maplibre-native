#include <mln/shaders/software/fill.hpp>

#include <mln/shaders/software/common.hpp>

#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using FillSource = ShaderSource<BuiltIn::FillShader, gfx::Backend::Type::Software>;
using OutlineSource = ShaderSource<BuiltIn::FillOutlineShader, gfx::Backend::Type::Software>;

// Both programs read their color and opacity from the same slots.
constexpr auto positionIndex = FillSource::attributes[0].index;
constexpr auto colorIndex = FillSource::attributes[1].index;
constexpr auto opacityIndex = FillSource::attributes[2].index;
static_assert(OutlineSource::attributes[0].index == positionIndex && OutlineSource::attributes[1].index == colorIndex &&
              OutlineSource::attributes[2].index == opacityIndex);

enum Varying : std::size_t {
    ColorVarying = 0,
    OpacityVarying = 4,
    VaryingCount = 5,
};

struct FillConstants {
    Mat4 matrix;
    Vec4 color;
    float color_t;
    float opacity;
    float opacity_t;
};
static_assert(sizeof(FillConstants) <= maxConstantsSize && alignof(FillConstants) <= constantsAlignment);

const void* prepareFill(const ShaderInputs& inputs, void* storage) {
    const auto drawable = inputs.uniform<FillDrawableUBO>(idFillDrawableUBO);
    const auto props = inputs.uniform<FillEvaluatedPropsUBO>(idFillEvaluatedPropsUBO);
    return new (storage) FillConstants{
        .matrix = drawable.matrix,
        .color = toVec4(props.color),
        .color_t = drawable.color_t,
        .opacity = props.opacity,
        .opacity_t = drawable.opacity_t,
    };
}

const void* prepareOutline(const ShaderInputs& inputs, void* storage) {
    const auto drawable = inputs.uniform<FillOutlineDrawableUBO>(idFillDrawableUBO);
    const auto props = inputs.uniform<FillEvaluatedPropsUBO>(idFillEvaluatedPropsUBO);
    return new (storage) FillConstants{
        .matrix = drawable.matrix,
        .color = toVec4(props.outline_color),
        .color_t = drawable.outline_color_t,
        .opacity = props.opacity,
        .opacity_t = drawable.opacity_t,
    };
}

void vertex(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& fill = *static_cast<const FillConstants*>(constants);
    const auto position = inputs.attribute(positionIndex, index);
    out.position = multiply(fill.matrix, {position[0], position[1], 0.0f, 1.0f});
    setVaryings<ColorVarying>(out, propertyColor(inputs, colorIndex, index, fill.color_t, fill.color));
    setVarying<OpacityVarying>(out, propertyValue(inputs, opacityIndex, index, fill.opacity_t, fill.opacity));
}

Vec4 fragment(const ShaderInputs&, const void*, const float* varyings) {
    return scale(varying4<ColorVarying>(varyings), varyings[OpacityVarying]);
}

} // namespace

const software::Program ShaderSource<BuiltIn::FillShader, gfx::Backend::Type::Software>::program{
    .prepare = prepareFill,
    .vertex = vertex,
    .fragment = fragment,
    .varyings = VaryingCount,
};

const software::Program ShaderSource<BuiltIn::FillOutlineShader, gfx::Backend::Type::Software>::program{
    .prepare = prepareOutline,
    .vertex = vertex,
    .fragment = fragment,
    .varyings = VaryingCount,
};

} // namespace shaders
} // namespace mln
