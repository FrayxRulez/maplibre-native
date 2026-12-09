#include <mln/shaders/software/circle.hpp>

#include <mln/shaders/software/common.hpp>

#include <algorithm>
#include <cmath>
#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using Source = ShaderSource<BuiltIn::CircleShader, gfx::Backend::Type::Software>;

constexpr auto positionIndex = Source::attributes[0].index;
constexpr auto colorIndex = Source::attributes[1].index;
constexpr auto radiusIndex = Source::attributes[2].index;
constexpr auto blurIndex = Source::attributes[3].index;
constexpr auto opacityIndex = Source::attributes[4].index;
constexpr auto strokeColorIndex = Source::attributes[5].index;
constexpr auto strokeWidthIndex = Source::attributes[6].index;
constexpr auto strokeOpacityIndex = Source::attributes[7].index;

enum Varying : std::size_t {
    ExtrudeVarying = 0,
    AntialiasBlurVarying = 2,
    ColorVarying = 3,
    RadiusVarying = 7,
    BlurVarying = 8,
    OpacityVarying = 9,
    StrokeColorVarying = 10,
    StrokeWidthVarying = 14,
    StrokeOpacityVarying = 15,
    VaryingCount = 16,
};

struct CircleConstants {
    Mat4 matrix;
    Vec4 color;
    Vec4 stroke_color;
    Vec2 extrude_scale;

    float color_t;
    float radius_t;
    float blur_t;
    float opacity_t;
    float stroke_color_t;
    float stroke_width_t;
    float stroke_opacity_t;

    float radius;
    float blur;
    float opacity;
    float stroke_width;
    float stroke_opacity;

    float camera_to_center_distance;
    float pixel_ratio;
    bool scale_with_map;
    bool pitch_with_map;
};
static_assert(sizeof(CircleConstants) <= maxConstantsSize && alignof(CircleConstants) <= constantsAlignment);

const void* prepare(const ShaderInputs& inputs, void* storage) {
    const auto paint = paintParams(inputs);
    const auto drawable = inputs.uniform<CircleDrawableUBO>(idCircleDrawableUBO);
    const auto props = inputs.uniform<CircleEvaluatedPropsUBO>(idCircleEvaluatedPropsUBO);
    return new (storage) CircleConstants{
        .matrix = drawable.matrix,
        .color = toVec4(props.color),
        .stroke_color = toVec4(props.stroke_color),
        .extrude_scale = drawable.extrude_scale,
        .color_t = drawable.color_t,
        .radius_t = drawable.radius_t,
        .blur_t = drawable.blur_t,
        .opacity_t = drawable.opacity_t,
        .stroke_color_t = drawable.stroke_color_t,
        .stroke_width_t = drawable.stroke_width_t,
        .stroke_opacity_t = drawable.stroke_opacity_t,
        .radius = props.radius,
        .blur = props.blur,
        .opacity = props.opacity,
        .stroke_width = props.stroke_width,
        .stroke_opacity = props.stroke_opacity,
        .camera_to_center_distance = paint.camera_to_center_distance,
        .pixel_ratio = paint.pixel_ratio,
        .scale_with_map = props.scale_with_map != 0,
        .pitch_with_map = props.pitch_with_map != 0,
    };
}

void vertex(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& circle = *static_cast<const CircleConstants*>(constants);
    const float radius = propertyValue(inputs, radiusIndex, index, circle.radius_t, circle.radius);
    const float stroke_width = propertyValue(inputs, strokeWidthIndex, index, circle.stroke_width_t, circle.stroke_width);

    // The extrusion is in the low bit of the position, which is doubled to hold it.
    const auto a_pos = inputs.attribute(positionIndex, index);
    const Vec2 extrude{glMod(a_pos[0], 2.0f) * 2.0f - 1.0f, glMod(a_pos[1], 2.0f) * 2.0f - 1.0f};
    const Vec2 circle_center{std::floor(a_pos[0] * 0.5f), std::floor(a_pos[1] * 0.5f)};

    const float extent = radius + stroke_width;
    if (circle.pitch_with_map) {
        auto corner_scale = extent;
        if (!circle.scale_with_map) {
            // Counteract the scaling of a pitched circle by the pitch at its center.
            const auto projected_center = multiply(circle.matrix, {circle_center[0], circle_center[1], 0.0f, 1.0f});
            corner_scale *= projected_center[3] / circle.camera_to_center_distance;
        }
        out.position = multiply(circle.matrix,
                                {circle_center[0] + extrude[0] * corner_scale * circle.extrude_scale[0],
                                 circle_center[1] + extrude[1] * corner_scale * circle.extrude_scale[1],
                                 0.0f,
                                 1.0f});
    } else {
        out.position = multiply(circle.matrix, {circle_center[0], circle_center[1], 0.0f, 1.0f});
        const float factor = extent * (circle.scale_with_map ? circle.camera_to_center_distance : out.position[3]);
        out.position[0] += extrude[0] * factor * circle.extrude_scale[0];
        out.position[1] += extrude[1] * factor * circle.extrude_scale[1];
    }

    // A minimum blur of about one pixel antialiases the edge; the blur is a ratio of the circle's size.
    const float antialiasblur = 1.0f / circle.pixel_ratio / extent;

    setVaryings<ExtrudeVarying>(out, extrude);
    setVarying<AntialiasBlurVarying>(out, antialiasblur);
    setVaryings<ColorVarying>(out, propertyColor(inputs, colorIndex, index, circle.color_t, circle.color));
    setVarying<RadiusVarying>(out, radius);
    setVarying<BlurVarying>(out, propertyValue(inputs, blurIndex, index, circle.blur_t, circle.blur));
    setVarying<OpacityVarying>(out, propertyValue(inputs, opacityIndex, index, circle.opacity_t, circle.opacity));
    setVaryings<StrokeColorVarying>(
        out, propertyColor(inputs, strokeColorIndex, index, circle.stroke_color_t, circle.stroke_color));
    setVarying<StrokeWidthVarying>(out, stroke_width);
    setVarying<StrokeOpacityVarying>(
        out, propertyValue(inputs, strokeOpacityIndex, index, circle.stroke_opacity_t, circle.stroke_opacity));
}

Vec4 fragment(const ShaderInputs&, const void*, const float* varyings) {
    const float radius = varyings[RadiusVarying];
    const float stroke_width = varyings[StrokeWidthVarying];

    const float extrude_length = length(varyings[ExtrudeVarying], varyings[ExtrudeVarying + 1]);
    const float antialiased_blur = -std::max(varyings[BlurVarying], varyings[AntialiasBlurVarying]);

    const float opacity_t = smoothstep(0.0f, antialiased_blur, extrude_length - 1.0f);
    const float color_t = stroke_width < 0.01f ? 0.0f
                                               : smoothstep(antialiased_blur,
                                                            0.0f,
                                                            extrude_length - radius / (radius + stroke_width));

    const auto color = scale(varying4<ColorVarying>(varyings), varyings[OpacityVarying]);
    const auto stroke_color = scale(varying4<StrokeColorVarying>(varyings), varyings[StrokeOpacityVarying]);
    return scale(mix(color, stroke_color, color_t), opacity_t);
}

} // namespace

const software::Program ShaderSource<BuiltIn::CircleShader, gfx::Backend::Type::Software>::program{
    .prepare = prepare,
    .vertex = vertex,
    .fragment = fragment,
    .varyings = VaryingCount,
};

} // namespace shaders
} // namespace mln
