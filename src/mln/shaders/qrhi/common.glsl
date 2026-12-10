// Bindings asserted by include/mln/shaders/qrhi/shader_source.hpp and shader_program.hpp.
#define idGlobalPaintParamsUBO 0
#define idBackgroundDrawableUBO 1
#define idBackgroundPropsUBO 3
#define idCircleDrawableUBO 1
#define idCircleEvaluatedPropsUBO 3
#define idClippingMaskUBO 1
#define idFillDrawableUBO 1
#define idFillEvaluatedPropsUBO 4
#define idLineDrawableUBO 1
#define idLineTilePropsUBO 2
#define idLineEvaluatedPropsUBO 3
#define idSymbolDrawableUBO 1
#define idSymbolTilePropsUBO 2
#define idSymbolEvaluatedPropsUBO 3
#define idVariantUBO 5
#define firstSamplerBinding 6

#define LINE_NORMAL_SCALE (1.0 / 63.0)
#define SDF_PX 8.0

// Stages reading it define MLN_GLOBAL_PAINT_PARAMS before including this file.
#if defined(MLN_GLOBAL_PAINT_PARAMS)
layout(std140, binding = idGlobalPaintParamsUBO) uniform GlobalPaintParamsUBO {
    vec2 pattern_atlas_texsize;
    vec2 units_to_pixels;
    vec2 world_size;
    float camera_to_center_distance;
    float symbol_fade_change;
    float aspect_ratio;
    float pixel_ratio;
    float map_zoom;
    float pad1;
} paintParams;
#endif

float line_alpha(vec2 normal, vec2 width2, float gamma_scale, float blur, float pixel_ratio) {
    float dist = length(normal) * width2.x;
    float blur2 = (blur + 1.0 / pixel_ratio) * gamma_scale;
    return clamp(min(dist - (width2.y - blur2), width2.x - dist) / blur2, 0.0, 1.0);
}

// Vertex stages define MLN_VERTEX_STAGE before including this file.
#if defined(MLN_VERTEX_STAGE)
layout(std140, binding = idVariantUBO) uniform VariantUBO {
    uint uniform_mask;
    float clip_y;
    float clip_z;
    float clip_w;
} variant;

bool from_uniform(int location) {
    return ((variant.uniform_mask >> uint(location)) & 1u) != 0u;
}

// QRhi::clipSpaceCorrMatrix() applied to the final position.
vec4 clip_space(vec4 position) {
    return vec4(position.x,
                position.y * variant.clip_y,
                position.z * variant.clip_z + position.w * variant.clip_w,
                position.w);
}

// A Short2 arrives as one uint and a Short4 or UShort4 as a uvec2: the first value is in the half stored first.
#if defined(MLN_BIG_ENDIAN)
vec2 unpack_short2(uint word) {
    return vec2(float(int(word) >> 16), float(int(word << 16u) >> 16));
}

vec2 unpack_ushort2(uint word) {
    return vec2(float(word >> 16u), float(word & 0xFFFFu));
}
#else
vec2 unpack_short2(uint word) {
    return vec2(float(int(word << 16u) >> 16), float(int(word) >> 16));
}

vec2 unpack_ushort2(uint word) {
    return vec2(float(word & 0xFFFFu), float(word >> 16u));
}
#endif

vec4 unpack_short4(uvec2 words) {
    return vec4(unpack_short2(words.x), unpack_short2(words.y));
}

vec4 unpack_ushort4(uvec2 words) {
    return vec4(unpack_ushort2(words.x), unpack_ushort2(words.y));
}

// A UByte4 arrives as UNormByte4.
vec4 unpack_ubyte4(vec4 normalized) {
    return floor(normalized * 255.0 + 0.5);
}

// Two 8-bit values packed as floor(input[0]) * 256 + input[1].
vec2 unpack_float(float packedValue) {
    int packedIntValue = int(packedValue);
    int v0 = packedIntValue / 256;
    return vec2(v0, packedIntValue - v0 * 256);
}

vec2 unpack_opacity(float packedOpacity) {
    return vec2(float(int(packedOpacity) / 2) / 127.0, mod(packedOpacity, 2.0));
}

vec4 decode_color(vec2 encoded) {
    return vec4(unpack_float(encoded.x) / 255.0, unpack_float(encoded.y) / 255.0);
}

float unpack_mix_float(vec2 packedValue, float t) {
    return mix(packedValue.x, packedValue.y, t);
}

vec4 unpack_mix_color(vec4 packedColors, float t) {
    return mix(decode_color(packedColors.xy), decode_color(packedColors.zw), t);
}

float property_float(int location, float uniformValue, vec2 packedValue, float t) {
    return from_uniform(location) ? uniformValue : unpack_mix_float(packedValue, t);
}

vec4 property_color(int location, vec4 uniformValue, vec4 packedColors, float t) {
    return from_uniform(location) ? uniformValue : unpack_mix_color(packedColors, t);
}

struct LineVertex {
    vec4 position;
    vec2 width2;
    vec2 normal;
    float gamma_scale;
};

LineVertex line_vertex(vec2 pos_normal,
                       vec4 data,
                       mat4 tile_matrix,
                       float ratio,
                       float gapwidth_,
                       float offset_,
                       float width,
                       float pixel_ratio,
                       vec2 units_to_pixels) {
    float gapwidth = gapwidth_ / 2.0;
    float line_offset = -offset_;

    float ANTIALIASING = 1.0 / pixel_ratio / 2.0;

    vec2 a_extrude = data.xy - 128.0;
    float a_direction = mod(data.z, 4.0) - 1.0;
    vec2 pos = floor(pos_normal * 0.5);

    // x is 1 for a round cap, y is 1 when the normal points up and -1 when it points down.
    vec2 normal = pos_normal - 2.0 * pos;
    vec2 line_normal = vec2(normal.x, normal.y * 2.0 - 1.0);

    float halfwidth = width / 2.0;
    float inset = gapwidth + (gapwidth > 0.0 ? ANTIALIASING : 0.0);
    float outset = gapwidth + halfwidth * (gapwidth > 0.0 ? 2.0 : 1.0) + (halfwidth == 0.0 ? 0.0 : ANTIALIASING);

    vec2 dist = outset * a_extrude * LINE_NORMAL_SCALE;

    float u = 0.5 * a_direction;
    float t = 1.0 - abs(u);
    vec2 v = line_offset * a_extrude * LINE_NORMAL_SCALE * line_normal.y;
    vec2 offset2 = vec2(v.x * t - v.y * u, v.x * u + v.y * t);

    vec4 projected_extrude = tile_matrix * vec4(dist / ratio, 0.0, 0.0);
    vec4 position = tile_matrix * vec4(pos + offset2 / ratio, 0.0, 1.0) + projected_extrude;

    float extrude_length_without_perspective = length(dist);
    float extrude_length_with_perspective = length(projected_extrude.xy / position.w * units_to_pixels);

    LineVertex result;
    result.position = position;
    result.width2 = vec2(outset, inset);
    result.normal = line_normal;
    result.gamma_scale = extrude_length_without_perspective / extrude_length_with_perspective;
    return result;
}
#endif
