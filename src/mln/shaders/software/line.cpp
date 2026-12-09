#include <mln/shaders/software/line.hpp>

#include <mln/shaders/software/common.hpp>

#include <algorithm>
#include <cmath>
#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using LineSource = ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::Software>;
using SDFSource = ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::Software>;

constexpr auto posNormalIndex = LineSource::attributes[0].index;
constexpr auto dataIndex = LineSource::attributes[1].index;
constexpr auto colorIndex = LineSource::attributes[2].index;
constexpr auto blurIndex = LineSource::attributes[3].index;
constexpr auto opacityIndex = LineSource::attributes[4].index;
constexpr auto gapWidthIndex = LineSource::attributes[5].index;
constexpr auto offsetIndex = LineSource::attributes[6].index;
constexpr auto widthIndex = LineSource::attributes[7].index;
constexpr auto floorWidthIndex = SDFSource::attributes[8].index;
constexpr auto imageIndex = SDFSource::textures[0].index;
static_assert(SDFSource::attributes[0].index == posNormalIndex && SDFSource::attributes[7].index == widthIndex);

// Distances are scaled before they go into the buffers so long segments fit; this undoes it.
constexpr float LINE_DISTANCE_SCALE = 2.0f;

enum Varying : std::size_t {
    Width2Varying = 0,
    NormalVarying = 2,
    GammaScaleVarying = 4,
    ColorVarying = 5,
    BlurVarying = 9,
    OpacityVarying = 10,
    LineVaryingCount = 11,
    TexAVarying = 11,
    TexBVarying = 13,
    FloorWidthVarying = 15,
    SDFVaryingCount = 16,
};

struct LineConstants {
    Mat4 matrix;
    Vec4 color;
    Vec2 units_to_pixels;
    float pixel_ratio;
    float ratio;

    float color_t;
    float blur_t;
    float opacity_t;
    float gapwidth_t;
    float offset_t;
    float width_t;
    float floorwidth_t;

    float blur;
    float opacity;
    float gapwidth;
    float offset;
    float width;
    float floorwidth;

    Vec2 patternscale_a;
    Vec2 patternscale_b;
    float tex_y_a;
    float tex_y_b;
    float sdfgamma;
    float sdf_mix;
};
static_assert(sizeof(LineConstants) <= maxConstantsSize && alignof(LineConstants) <= constantsAlignment);

LineConstants lineConstants(const ShaderInputs& inputs) {
    const auto paint = paintParams(inputs);
    const auto props = inputs.uniform<LineEvaluatedPropsUBO>(idLineEvaluatedPropsUBO);
    return {
        .color = toVec4(props.color),
        .units_to_pixels = paint.units_to_pixels,
        .pixel_ratio = paint.pixel_ratio,
        .blur = props.blur,
        .opacity = props.opacity,
        .gapwidth = props.gapwidth,
        .offset = props.offset,
        .width = props.width,
        .floorwidth = props.floorwidth,
    };
}

const void* prepareLine(const ShaderInputs& inputs, void* storage) {
    const auto drawable = inputs.uniform<LineDrawableUBO>(idLineDrawableUBO);
    auto* line = new (storage) LineConstants(lineConstants(inputs));
    line->matrix = drawable.matrix;
    line->ratio = drawable.ratio;
    line->color_t = drawable.color_t;
    line->blur_t = drawable.blur_t;
    line->opacity_t = drawable.opacity_t;
    line->gapwidth_t = drawable.gapwidth_t;
    line->offset_t = drawable.offset_t;
    line->width_t = drawable.width_t;
    return line;
}

const void* prepareSDF(const ShaderInputs& inputs, void* storage) {
    const auto drawable = inputs.uniform<LineSDFDrawableUBO>(idLineDrawableUBO);
    const auto tileProps = inputs.uniform<LineSDFTilePropsUBO>(idLineTilePropsUBO);
    auto* line = new (storage) LineConstants(lineConstants(inputs));
    line->matrix = drawable.matrix;
    line->ratio = drawable.ratio;
    line->color_t = drawable.color_t;
    line->blur_t = drawable.blur_t;
    line->opacity_t = drawable.opacity_t;
    line->gapwidth_t = drawable.gapwidth_t;
    line->offset_t = drawable.offset_t;
    line->width_t = drawable.width_t;
    line->floorwidth_t = drawable.floorwidth_t;
    line->patternscale_a = drawable.patternscale_a;
    line->patternscale_b = drawable.patternscale_b;
    line->tex_y_a = drawable.tex_y_a;
    line->tex_y_b = drawable.tex_y_b;
    line->sdfgamma = tileProps.sdfgamma;
    line->sdf_mix = tileProps.mix;
    return line;
}

struct LineVertex {
    Vec4 position;
    Vec2 width2;
    Vec2 normal;
    float gamma_scale;
};

LineVertex line_vertex(const LineConstants& line, const Vec4& pos_normal, const Vec4& data, float gapwidth_,
                       float offset_, float width) {
    const float gapwidth = gapwidth_ / 2;
    const float offset = offset_ * -1;

    // The distance over which the line edge fades out; retina devices need a smaller one to avoid aliasing.
    const float ANTIALIASING = 1.0f / line.pixel_ratio / 2.0f;

    const Vec2 a_extrude{data[0] - 128.0f, data[1] - 128.0f};
    const float a_direction = glMod(data[2], 4.0f) - 1.0f;
    const Vec2 pos{std::floor(pos_normal[0] * 0.5f), std::floor(pos_normal[1] * 0.5f)};

    // x is 1 for a round cap, y is 1 when the normal points up and -1 when it points down.
    const Vec2 normal{pos_normal[0] - 2.0f * pos[0], pos_normal[1] - 2.0f * pos[1]};
    const Vec2 v_normal{normal[0], normal[1] * 2.0f - 1.0f};

    const float halfwidth = width / 2.0f;
    const float inset = gapwidth + (gapwidth > 0.0f ? ANTIALIASING : 0.0f);
    const float outset = gapwidth + halfwidth * (gapwidth > 0.0f ? 2.0f : 1.0f) +
                         (halfwidth == 0.0f ? 0.0f : ANTIALIASING);

    // The extrusion vector scaled down to a normal and up by the line width of this vertex.
    const Vec2 dist{outset * a_extrude[0] * LINE_NORMAL_SCALE, outset * a_extrude[1] * LINE_NORMAL_SCALE};

    // The GL `v * mat2(t, -u, u, t)`: the offset of a line beside the actual one, rotated for round end points.
    const float u = 0.5f * a_direction;
    const float t = 1.0f - std::abs(u);
    const Vec2 v{offset * a_extrude[0] * LINE_NORMAL_SCALE * v_normal[1],
                 offset * a_extrude[1] * LINE_NORMAL_SCALE * v_normal[1]};
    const Vec2 offset2{v[0] * t - v[1] * u, v[0] * u + v[1] * t};

    const auto projected_extrude = multiply(line.matrix, {dist[0] / line.ratio, dist[1] / line.ratio, 0.0f, 0.0f});
    auto position = multiply(line.matrix,
                             {pos[0] + offset2[0] / line.ratio, pos[1] + offset2[1] / line.ratio, 0.0f, 1.0f});
    for (std::size_t i = 0; i < 4; ++i) {
        position[i] += projected_extrude[i];
    }

    // How much the perspective view squishes or stretches the extrusion.
    const float extrude_length_without_perspective = length(dist[0], dist[1]);
    const float extrude_length_with_perspective = length(projected_extrude[0] / position[3] * line.units_to_pixels[0],
                                                         projected_extrude[1] / position[3] * line.units_to_pixels[1]);

    return {
        .position = position,
        .width2 = {outset, inset},
        .normal = v_normal,
        .gamma_scale = extrude_length_without_perspective / extrude_length_with_perspective,
    };
}

float line_alpha(const LineConstants& line, const float* varyings, float blur) {
    // The distance of the pixel from the line in pixels.
    const float width2x = varyings[Width2Varying];
    const float width2y = varyings[Width2Varying + 1];
    const float dist = length(varyings[NormalVarying], varyings[NormalVarying + 1]) * width2x;

    // The antialiasing fade: fading in an offset line (width2.y) or fading out (width2.x).
    const float blur2 = (blur + 1.0f / line.pixel_ratio) * varyings[GammaScaleVarying];
    return clamp(std::min(dist - (width2y - blur2), width2x - dist) / blur2, 0.0f, 1.0f);
}

LineVertex lineVertex(const ShaderInputs& inputs, const LineConstants& line, std::size_t index, VertexOut& out) {
    const float gapwidth = propertyValue(inputs, gapWidthIndex, index, line.gapwidth_t, line.gapwidth);
    const float offset = propertyValue(inputs, offsetIndex, index, line.offset_t, line.offset);
    const float width = propertyValue(inputs, widthIndex, index, line.width_t, line.width);

    const auto lv = line_vertex(
        line, inputs.attribute(posNormalIndex, index), inputs.attribute(dataIndex, index), gapwidth, offset, width);

    out.position = lv.position;
    setVaryings<Width2Varying>(out, lv.width2);
    setVaryings<NormalVarying>(out, lv.normal);
    setVarying<GammaScaleVarying>(out, lv.gamma_scale);
    setVaryings<ColorVarying>(out, propertyColor(inputs, colorIndex, index, line.color_t, line.color));
    setVarying<BlurVarying>(out, propertyValue(inputs, blurIndex, index, line.blur_t, line.blur));
    setVarying<OpacityVarying>(out, propertyValue(inputs, opacityIndex, index, line.opacity_t, line.opacity));
    return lv;
}

void vertexLine(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    lineVertex(inputs, *static_cast<const LineConstants*>(constants), index, out);
}

Vec4 fragmentLine(const ShaderInputs&, const void* constants, const float* varyings) {
    const auto& line = *static_cast<const LineConstants*>(constants);
    const float alpha = line_alpha(line, varyings, varyings[BlurVarying]);
    return scale(varying4<ColorVarying>(varyings), alpha * varyings[OpacityVarying]);
}

void vertexSDF(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& line = *static_cast<const LineConstants*>(constants);
    const auto lv = lineVertex(inputs, line, index, out);
    const float floorwidth = propertyValue(inputs, floorWidthIndex, index, line.floorwidth_t, line.floorwidth);

    const auto data = inputs.attribute(dataIndex, index);
    const float a_linesofar = (std::floor(data[2] / 4.0f) + data[3] * 64.0f) * LINE_DISTANCE_SCALE;

    setVaryings<TexAVarying>(out,
                             Vec2{a_linesofar * line.patternscale_a[0] / floorwidth,
                                  lv.normal[1] * line.patternscale_a[1] + line.tex_y_a});
    setVaryings<TexBVarying>(out,
                             Vec2{a_linesofar * line.patternscale_b[0] / floorwidth,
                                  lv.normal[1] * line.patternscale_b[1] + line.tex_y_b});
    setVarying<FloorWidthVarying>(out, floorwidth);
}

Vec4 fragmentSDF(const ShaderInputs& inputs, const void* constants, const float* varyings) {
    const auto& line = *static_cast<const LineConstants*>(constants);
    const float floorwidth = varyings[FloorWidthVarying];

    const float sdfdist_a = inputs.sample(imageIndex, varyings[TexAVarying], varyings[TexAVarying + 1])[3];
    const float sdfdist_b = inputs.sample(imageIndex, varyings[TexBVarying], varyings[TexBVarying + 1])[3];
    const float sdfdist = mix(sdfdist_a, sdfdist_b, line.sdf_mix);
    const float dash = smoothstep(0.5f - line.sdfgamma / floorwidth, 0.5f + line.sdfgamma / floorwidth, sdfdist);

    const float alpha = line_alpha(line, varyings, varyings[BlurVarying]);
    return scale(varying4<ColorVarying>(varyings), alpha * dash * varyings[OpacityVarying]);
}

} // namespace

const software::Program ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::Software>::program{
    .prepare = prepareLine,
    .vertex = vertexLine,
    .fragment = fragmentLine,
    .varyings = LineVaryingCount,
};

const software::Program ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::Software>::program{
    .prepare = prepareSDF,
    .vertex = vertexSDF,
    .fragment = fragmentSDF,
    .varyings = SDFVaryingCount,
};

} // namespace shaders
} // namespace mln
