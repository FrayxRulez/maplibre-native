#include <mln/shaders/d3d11/common.hpp>
#include <mln/shaders/shader_defines.hpp>

#include <string>

namespace mln {
namespace shaders {

namespace {

constexpr auto helpers = R"(
#define MLN_CAT_(a, b) a##b
#define MLN_CAT(a, b) MLN_CAT_(a, b)
#define CBUFFER(id) register(MLN_CAT(b, id))

// The maximum allowed miter limit is 2.0 at the moment. the extrude normal is stored
// in a byte (-128..127). We scale regular normals up to length 63, but there are also
// "special" normals that have a bigger length (of up to 126 in this case).
#define LINE_NORMAL_SCALE (1.0 / (127 / 2))

// The attribute conveying progress along a line is scaled to [0, 2^15).
#define MAX_LINE_DISTANCE 32767.0

#define SDF_PX 8.0

#define PI 3.141592653589793

// GL `mod` rounds down, HLSL `fmod` rounds toward zero.
float glMod(float x, float y) { return x - y * floor(x / y); }
float2 glMod(float2 x, float2 y) { return x - y * floor(x / y); }
float2 glMod(float2 x, float y) { return x - y * floor(x / y); }

// Unpack a pair of values that have been packed into a single float.
// The packed values are assumed to be 8-bit unsigned integers, and are
// packed like so: packedValue = floor(input[0]) * 256 + input[1],
float2 unpack_float(const float packedValue) {
    const int packedIntValue = int(packedValue);
    const int v0 = packedIntValue / 256;
    return float2(v0, packedIntValue - v0 * 256);
}
float2 unpack_opacity(const float packedOpacity) {
    return float2(float(int(packedOpacity) / 2) / 127.0, glMod(packedOpacity, 2.0));
}
// To minimize the number of attributes needed, we encode a 4-component
// color into a pair of floats (i.e. a vec2) as follows:
// [ floor(color.r * 255) * 256 + color.g * 255, floor(color.b * 255) * 256 + color.a * 255 ]
float4 decode_color(const float2 encoded) {
    return float4(unpack_float(encoded[0]) / 255, unpack_float(encoded[1]) / 255);
}
// Unpack a pair of paint values and interpolate between them.
float unpack_mix_float(const float2 packedValue, const float t) {
    return lerp(packedValue[0], packedValue[1], t);
}
float4 unpack_mix_color(const float4 packedColors, const float t) {
    return lerp(decode_color(float2(packedColors[0], packedColors[1])),
                decode_color(float2(packedColors[2], packedColors[3])), t);
}

// Unpack pattern position
float2 get_pattern_pos(const float2 pixel_coord_upper, const float2 pixel_coord_lower,
                       const float2 pattern_size, const float tile_units_to_pixels, const float2 pos) {
    const float2 offset = glMod(glMod(glMod(pixel_coord_upper, pattern_size) * 256.0, pattern_size) * 256.0 + pixel_coord_lower, pattern_size);
    return (tile_units_to_pixels * pos + offset) / pattern_size;
}

struct GlobalPaintParamsUBO {
    float2 pattern_atlas_texsize;
    float2 units_to_pixels;
    float2 world_size;
    float camera_to_center_distance;
    float symbol_fade_change;
    float aspect_ratio;
    float pixel_ratio;
    float map_zoom;
    float pad1;
};

cbuffer GlobalPaintParams : CBUFFER(idGlobalPaintParamsUBO) {
    GlobalPaintParamsUBO paintParams;
};

// Filled by every layer tweaker: LayerTweaker::toProjectionUBO.
struct ProjectionUBO {
    float4x4 mat;
    float4x4 fallback_mat;
    float4 tile_mercator_coords;
    float4 clipping_plane;
    float transition;
    float pad1;
    float2 translate;
};
cbuffer Projection : CBUFFER(idProjectionUBO) {
    ProjectionUBO projection;
};

// Pole vertices carry these sentinel Y values in their raw position.
#define GLOBE_POLE_NORTH_Y -32767.5
#define GLOBE_POLE_SOUTH_Y 32766.5

#if defined(PROJECTION_GLOBE)

#define GLOBE_RADIUS 6371008.8

// Tile position (0..EXTENT) to a point on the unit sphere; the pole sentinels in rawPos map to the poles.
float3 projectToSphere(const float2 translatedPos, const float2 rawPos) {
    const float2 mercator = projection.tile_mercator_coords.xy + projection.tile_mercator_coords.zw * translatedPos;
    const float x = mercator.x * PI * 2.0 + PI;
    const float t = exp(PI - (mercator.y * PI * 2.0));
    const float t2 = t * t;
    const float sin_y = (t2 - 1.0) / (t2 + 1.0);
    const float cos_y = (2.0 * t) / (t2 + 1.0);
    float3 pos = float3(sin(x) * cos_y, sin_y, cos(x) * cos_y);
    if (rawPos.y < GLOBE_POLE_NORTH_Y) {
        pos = float3(0.0, 1.0, 0.0);
    }
    if (rawPos.y > GLOBE_POLE_SOUTH_Y) {
        pos = float3(0.0, -1.0, 0.0);
    }
    return pos;
}

float3 globeRotateVector(const float3 vec, const float2 angles) {
    float3 axisRight = float3(vec.z, 0.0, -vec.x);
    float3 axisUp = cross(axisRight, vec);
    axisRight = normalize(axisRight);
    axisUp = normalize(axisUp);
    const float2 t = tan(angles);
    return normalize(vec + axisRight * t.x + axisUp * t.y);
}

float circumferenceRatioAtTileY(const float tileY) {
    const float y = projection.tile_mercator_coords.y + projection.tile_mercator_coords.w * tileY;
    const float t = exp(PI - (y * PI * 2.0));
    return (2.0 * t) / (t * t + 1.0);
}

float projectLineThickness(const float tileY) {
    const float thickness = 1.0 / circumferenceRatioAtTileY(tileY);
    return projection.transition < 0.999 ? lerp(1.0, thickness, projection.transition) : thickness;
}

float4 interpolateProjection(const float2 posInTile, const float3 spherePos, const float elevation) {
    const float3 elevated = spherePos * (1.0 + elevation / GLOBE_RADIUS);
    float4 globe = mul(projection.mat, float4(elevated, 1.0));
    // Layers on the globe draw in order without a depth test, so Z only has to clip the far side of the globe.
    globe.z = (1.0 - (dot(elevated, projection.clipping_plane.xyz) + projection.clipping_plane.w)) * globe.w;
    if (projection.transition > 0.999) {
        return globe;
    }

    const float4 flat_ = mul(projection.fallback_mat, float4(posInTile, elevation, 1.0));
    float4 result = globe;
    result.z = lerp(0.0, globe.z, saturate((projection.transition - 0.2) / 0.8));
    result.xyw = lerp(flat_.xyw, globe.xyw, projection.transition);
    if (posInTile.y < GLOBE_POLE_NORTH_Y || posInTile.y > GLOBE_POLE_SOUTH_Y) {
        result = globe;
        result.z = lerp(globe.z, 100.0, pow(max((1.0 - projection.transition) / 0.02, 0.0), 8.0));
    }
    return result;
}

float4 projectTile(const float2 pos) {
    return interpolateProjection(pos, projectToSphere(pos + projection.translate, 0.0), 0.0);
}

float4 projectTileWithPoles(const float2 pos) {
    return interpolateProjection(pos, projectToSphere(pos + projection.translate, pos), 0.0);
}

float4 projectTileWithElevation(const float2 pos, const float elevation) {
    return interpolateProjection(pos, projectToSphere(pos + projection.translate, 0.0), elevation);
}

// Keeps the matrix Z, for geometry that needs the depth buffer.
float4 projectTileFor3D(const float2 pos, const float elevation) {
    const float3 elevated = projectToSphere(pos + projection.translate, pos) * (1.0 + elevation / GLOBE_RADIUS);
    const float4 globe = mul(projection.mat, float4(elevated, 1.0));
    if (projection.transition > 0.999) {
        return globe;
    }
    return lerp(mul(projection.fallback_mat, float4(pos, elevation, 1.0)), globe, projection.transition);
}

// The zoom 0 tile's buffer wraps around the planet onto the tile itself, so the line shaders discard beyond its X
// extent; every other tile hands on a value inside it.
float antimeridianClipX(const float2 posInTile) {
    return projection.tile_mercator_coords.z * 8192.0 >= 1.0 ? posInTile.x : 0.0;
}

#else

float4 projectTile(const float2 pos) {
    return mul(projection.mat, float4(pos, 0.0, 1.0));
}

// Pole vertices only exist on the globe; put them behind the near plane so their triangles are clipped.
float4 projectTileWithPoles(const float2 pos) {
    float4 result = projectTile(pos);
    if (pos.y < GLOBE_POLE_NORTH_Y || pos.y > GLOBE_POLE_SOUTH_Y) {
        result.z = -10000000.0;
    }
    return result;
}

float4 projectTileWithElevation(const float2 pos, const float elevation) {
    return mul(projection.mat, float4(pos, elevation, 1.0));
}

float4 projectTileFor3D(const float2 pos, const float elevation) {
    return mul(projection.mat, float4(pos, elevation, 1.0));
}

#endif
)";

void define(std::string& out, const char* name, uint32_t value) {
    out += "#define ";
    out += name;
    out += ' ';
    out += std::to_string(value);
    out += '\n';
}

#define MLN_D3D11_DEFINE(id) define(result, #id, static_cast<uint32_t>(id))

std::string build() {
    std::string result;
    MLN_D3D11_DEFINE(idGlobalPaintParamsUBO);
    MLN_D3D11_DEFINE(idDrawableReservedVertexOnlyUBO);
    MLN_D3D11_DEFINE(idDrawableReservedFragmentOnlyUBO);
    MLN_D3D11_DEFINE(idProjectionUBO);
    MLN_D3D11_DEFINE(idBackgroundDrawableUBO);
    MLN_D3D11_DEFINE(idBackgroundPropsUBO);
    MLN_D3D11_DEFINE(idCircleDrawableUBO);
    MLN_D3D11_DEFINE(idCircleEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idClippingMaskUBO);
    MLN_D3D11_DEFINE(idFillDrawableUBO);
    MLN_D3D11_DEFINE(idFillTilePropsUBO);
    MLN_D3D11_DEFINE(idFillEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idFillExtrusionDrawableUBO);
    MLN_D3D11_DEFINE(idFillExtrusionPropsUBO);
    MLN_D3D11_DEFINE(idHillshadeDrawableUBO);
    MLN_D3D11_DEFINE(idHillshadeTilePropsUBO);
    MLN_D3D11_DEFINE(idHillshadeEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idHillshadePrepareDrawableUBO);
    MLN_D3D11_DEFINE(idHillshadePrepareTilePropsUBO);
    MLN_D3D11_DEFINE(idLineDrawableUBO);
    MLN_D3D11_DEFINE(idLineTilePropsUBO);
    MLN_D3D11_DEFINE(idLineEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idRasterDrawableUBO);
    MLN_D3D11_DEFINE(idRasterEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idSkyPropsUBO);
    MLN_D3D11_DEFINE(idAtmospherePropsUBO);
    MLN_D3D11_DEFINE(idSymbolDrawableUBO);
    MLN_D3D11_DEFINE(idSymbolTilePropsUBO);
    MLN_D3D11_DEFINE(idSymbolEvaluatedPropsUBO);
    result += helpers;
    return result;
}

#undef MLN_D3D11_DEFINE

} // namespace

const std::string& d3d11Prelude() {
    static const std::string prelude = build();
    return prelude;
}

} // namespace shaders
} // namespace mln
