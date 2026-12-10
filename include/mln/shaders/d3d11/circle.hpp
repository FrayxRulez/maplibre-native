#pragma once

#include <mln/shaders/circle_layer_ubo.hpp>
#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

constexpr auto circleShaderPrelude = R"(
struct CircleDrawableUBO {
    float4x4 mat;
    float2 extrude_scale;
    float color_t;
    float radius_t;
    float blur_t;
    float opacity_t;
    float stroke_color_t;
    float stroke_width_t;
    float stroke_opacity_t;
    float globe_extrude_scale;
    float pad2;
    float pad3;
};
cbuffer CircleDrawable : CBUFFER(idCircleDrawableUBO) { CircleDrawableUBO drawable; };

struct CircleEvaluatedPropsUBO {
    float4 color;
    float4 stroke_color;
    float radius;
    float blur;
    float opacity;
    float stroke_width;
    float stroke_opacity;
    int scale_with_map;
    int pitch_with_map;
    float pad1;
};
cbuffer CircleEvaluatedProps : CBUFFER(idCircleEvaluatedPropsUBO) { CircleEvaluatedPropsUBO props; };
)";

template <>
struct ShaderSource<BuiltIn::CircleShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "CircleShader";

    static constexpr std::array<AttributeInfo, 8> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idCirclePosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idCircleColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idCircleRadiusVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float2, idCircleBlurVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idCircleOpacityVertexAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float4, idCircleStrokeColorVertexAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float2, idCircleStrokeWidthVertexAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float2, idCircleStrokeOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = circleShaderPrelude;
    static constexpr auto source = R"(
struct VertexStage {
    int2 position : A0;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A1;
#endif
#if !defined(HAS_UNIFORM_u_radius)
    float2 radius : A2;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float2 blur : A3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A4;
#endif
#if !defined(HAS_UNIFORM_u_stroke_color)
    float4 stroke_color : A5;
#endif
#if !defined(HAS_UNIFORM_u_stroke_width)
    float2 stroke_width : A6;
#endif
#if !defined(HAS_UNIFORM_u_stroke_opacity)
    float2 stroke_opacity : A7;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 extrude : TEXCOORD0;
    float antialiasblur : TEXCOORD1;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_radius)
    float radius : TEXCOORD2;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float blur : TEXCOORD3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD4;
#endif
#if !defined(HAS_UNIFORM_u_stroke_color)
    float4 stroke_color : COLOR1;
#endif
#if !defined(HAS_UNIFORM_u_stroke_width)
    float stroke_width : TEXCOORD5;
#endif
#if !defined(HAS_UNIFORM_u_stroke_opacity)
    float stroke_opacity : TEXCOORD6;
#endif
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;

#if defined(HAS_UNIFORM_u_radius)
    const float radius = props.radius;
#else
    const float radius = unpack_mix_float(input.radius, drawable.radius_t);
#endif

#if defined(HAS_UNIFORM_u_stroke_width)
    const float stroke_width = props.stroke_width;
#else
    const float stroke_width = unpack_mix_float(input.stroke_width, drawable.stroke_width_t);
#endif

    // unencode the extrusion vector that we snuck into the a_pos vector
    const float2 a_pos = float2(input.position);
    const float2 extrude = glMod(a_pos, 2.0) * 2.0 - 1.0;
    const float2 scaled_extrude = extrude * drawable.extrude_scale;

    // multiply a_pos by 0.5, since we had it * 2 in order to sneak in extrusion data
    const float2 circle_center = floor(a_pos * 0.5);

    if (props.pitch_with_map) {
        float2 corner_position = circle_center;
#if defined(PROJECTION_GLOBE)
        const float3 center_vector = projectToSphere(circle_center + projection.translate, 0.0);
        float angle_scale = drawable.globe_extrude_scale * (radius + stroke_width);
#endif
        if (props.scale_with_map) {
            corner_position += scaled_extrude * (radius + stroke_width);
        } else {
            // Pitching the circle with the map effectively scales it with the map
            // To counteract the effect for pitch-scale: viewport, we rescale the
            // whole circle based on the pitch scaling effect at its central point
            const float4 projected_center = projectTile(circle_center);
#if defined(PROJECTION_GLOBE)
            angle_scale *= projected_center.w / paintParams.camera_to_center_distance;
#endif
            corner_position += scaled_extrude * (radius + stroke_width) *
                               (projected_center.w / paintParams.camera_to_center_distance);
        }

#if defined(PROJECTION_GLOBE)
        output.position = interpolateProjection(
            corner_position, globeRotateVector(center_vector, extrude * angle_scale), 0.0);
#else
        output.position = projectTile(corner_position);
#endif
    } else {
        output.position = projectTile(circle_center);
#if defined(PROJECTION_GLOBE)
        if (output.position.z > output.position.w) {
            output.position.xy = 10000.0 * output.position.w;
        }
#endif

        const float factor = props.scale_with_map ? paintParams.camera_to_center_distance : output.position.w;
        output.position.xy += scaled_extrude * (radius + stroke_width) * factor;
    }

    // This is a minimum blur distance that serves as a faux-antialiasing for
    // the circle. since blur is a ratio of the circle's size and the intent is
    // to keep the blur at roughly 1px, the two are inversely related.
    output.antialiasblur = 1.0 / paintParams.pixel_ratio / (radius + stroke_width);

    output.extrude = extrude;

#if !defined(HAS_UNIFORM_u_color)
    output.color = unpack_mix_color(input.color, drawable.color_t);
#endif
#if !defined(HAS_UNIFORM_u_radius)
    output.radius = radius;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    output.blur = unpack_mix_float(input.blur, drawable.blur_t);
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
#if !defined(HAS_UNIFORM_u_stroke_color)
    output.stroke_color = unpack_mix_color(input.stroke_color, drawable.stroke_color_t);
#endif
#if !defined(HAS_UNIFORM_u_stroke_width)
    output.stroke_width = stroke_width;
#endif
#if !defined(HAS_UNIFORM_u_stroke_opacity)
    output.stroke_opacity = unpack_mix_float(input.stroke_opacity, drawable.stroke_opacity_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_color)
    const float4 color = props.color;
#else
    const float4 color = input.color;
#endif

#if defined(HAS_UNIFORM_u_radius)
    const float radius = props.radius;
#else
    const float radius = input.radius;
#endif

#if defined(HAS_UNIFORM_u_blur)
    const float blur = props.blur;
#else
    const float blur = input.blur;
#endif

#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif

#if defined(HAS_UNIFORM_u_stroke_color)
    const float4 stroke_color = props.stroke_color;
#else
    const float4 stroke_color = input.stroke_color;
#endif

#if defined(HAS_UNIFORM_u_stroke_width)
    const float stroke_width = props.stroke_width;
#else
    const float stroke_width = input.stroke_width;
#endif

#if defined(HAS_UNIFORM_u_stroke_opacity)
    const float stroke_opacity = props.stroke_opacity;
#else
    const float stroke_opacity = input.stroke_opacity;
#endif

    const float extrude_length = length(input.extrude);
    const float antialiased_blur = -max(blur, input.antialiasblur);
    const float opacity_t = smoothstep(0.0, antialiased_blur, extrude_length - 1.0);
    const float color_t = stroke_width < 0.01
        ? 0.0
        : smoothstep(antialiased_blur, 0.0, extrude_length - radius / (radius + stroke_width));

    return opacity_t * lerp(color * opacity, stroke_color * stroke_opacity, color_t);
}
)";
};

} // namespace shaders
} // namespace mln
