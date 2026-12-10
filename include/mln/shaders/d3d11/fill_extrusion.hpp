#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/fill_extrusion_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

constexpr auto fillExtrusionShaderPrelude = R"(
struct FillExtrusionDrawableUBO {
    float4x4 mat;
    float2 pixel_coord_upper;
    float2 pixel_coord_lower;
    float height_factor;
    float tile_ratio;
    float base_t;
    float height_t;
    float color_t;
    float pattern_from_t;
    float pattern_to_t;
    float pad1;
};
cbuffer FillExtrusionDrawable : CBUFFER(idFillExtrusionDrawableUBO) { FillExtrusionDrawableUBO drawable; };

struct FillExtrusionPropsUBO {
    float4 color;
    float3 light_color;
    float pad1;
    float3 light_position;
    float base;
    float height;
    float light_intensity;
    float vertical_gradient;
    float opacity;
    float fade;
    float from_scale;
    float to_scale;
    float pad2;
};
cbuffer FillExtrusionProps : CBUFFER(idFillExtrusionPropsUBO) { FillExtrusionPropsUBO props; };
)";

template <>
struct ShaderSource<BuiltIn::FillExtrusionShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "FillExtrusionShader";

    static constexpr std::array<AttributeInfo, 6> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillExtrusionPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UShort2, idFillExtrusionDecimalsEdAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Short2, idFillExtrusionNormal2DVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float2, idFillExtrusionBaseVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float4, idFillExtrusionColorVertexAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idFillExtrusionHeightVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = fillExtrusionShaderPrelude;
    static constexpr auto source = R"(
struct VertexStage {
    int2 position : A0;
    uint2 decimals_ed : A1;
    int2 normal2d : A2;
#if !defined(HAS_UNIFORM_u_base)
    float2 base : A3;
#endif
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A4;
#endif
#if !defined(HAS_UNIFORM_u_height)
    float2 height : A5;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float4 color : COLOR0;
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;

#if defined(HAS_UNIFORM_u_base)
    const float base = max(props.base, 0.0);
#else
    const float base = max(unpack_mix_float(input.base, drawable.base_t), 0.0);
#endif

#if defined(HAS_UNIFORM_u_height)
    const float height = max(props.height, 0.0);
#else
    const float height = max(unpack_mix_float(input.height, drawable.height_t), 0.0);
#endif

#if defined(HAS_UNIFORM_u_color)
    float3 color = props.color.rgb;
#else
    float3 color = unpack_mix_color(input.color, drawable.color_t).rgb;
#endif

    // A vertex of the roof has no horizontal normal. The low bit of the first decimal tells the top of a wall from its
    // bottom, and the rest of it is the position's fraction.
    const bool roof = all(input.normal2d == 0);
    const float3 normal = float3(float2(input.normal2d) / 16384.0, roof ? 1.0 : 0.0);
    const float top = float(input.decimals_ed.x & 1);
    const float2 decimals = unpack_float(float(input.decimals_ed.x >> 1)) / 128.0;

    output.position = mul(drawable.mat, float4(float2(input.position) + decimals, top > 0.0 ? height : base, 1.0));
    // The projection's near plane is at -w, where Direct3D clips at 0: without this, what stands between the two, up to
    // a fifth of the way from the camera to the center of the map, is cut away.
    output.position.z = (output.position.z + output.position.w) * 0.5;

#if defined(OVERDRAW_INSPECTOR)
    output.color = float4(1, 1, 1, 1);
    return output;
#endif

    // Relative luminance (how dark/bright is the surface color?)
    const float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));

    // Add slight ambient lighting so no extrusions are totally black
    color += 0.03;

    // Calculate cos(theta), where theta is the angle between surface normal and diffuse light ray
    const float incidence = saturate(dot(normal, props.light_position));

    // Adjust directional so that the range of values for highlight/shading is
    // narrower with lower light intensity and with lighter/brighter surface colors
    float directional = lerp(1.0 - props.light_intensity, max(1.0 - luminance + props.light_intensity, 1.0), incidence);

    // Add gradient along z axis of side surfaces
    if (!roof) {
        const float minimum = lerp(0.7, 0.98, 1.0 - props.light_intensity);
        const float factor = clamp((top + base) * sqrt(height / 150.0), minimum, 1.0);
        directional *= lerp(1.0, factor, props.vertical_gradient);
    }

    // Assign final color based on surface + ambient light color, diffuse light directional, and light color
    // with lower bounds adjusted to hue of light
    // so that shading is tinted with the complementary (opposite) color to the light color
    const float3 darkest = lerp(0.0, 0.3, 1.0 - props.light_color);
    output.color = float4(clamp(color * directional * props.light_color, darkest, 1.0), 1.0) * props.opacity;
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
    return input.color;
}
)";
};

} // namespace shaders
} // namespace mln
