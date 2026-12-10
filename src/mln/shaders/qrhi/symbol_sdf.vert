#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_VERTEX_STAGE
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

layout(location = 0) in uvec2 a_pos_offset;
layout(location = 1) in uvec2 a_data;
layout(location = 2) in uvec2 a_pixeloffset;
layout(location = 3) in vec3 a_projected_pos;
layout(location = 4) in float a_fade_opacity;
layout(location = 5) in vec2 a_opacity;
layout(location = 6) in vec4 a_fill_color;
layout(location = 7) in vec4 a_halo_color;
layout(location = 8) in vec2 a_halo_width;
layout(location = 9) in vec2 a_halo_blur;

layout(std140, binding = idSymbolDrawableUBO) uniform SymbolDrawableUBO {
    mat4 tile_matrix;
    mat4 label_plane_matrix;
    mat4 coord_matrix;
    vec2 texsize;
    vec2 texsize_icon;
    int is_text_prop;
    int rotate_symbol;
    int pitch_with_map;
    int is_size_zoom_constant;
    int is_size_feature_constant;
    int is_offset;
    float size_interp;
    float size;
    float fill_color_t;
    float halo_color_t;
    float opacity_t;
    float halo_width_t;
    float halo_blur_t;
    int is_along_line;
    int is_variable_anchor;
    float pitched_scale;
    vec2 translation;
} drawable;

layout(std140, binding = idSymbolTilePropsUBO) uniform SymbolTilePropsUBO {
    int is_text;
    int is_halo;
    float gamma_scale;
} tileProps;

layout(std140, binding = idSymbolEvaluatedPropsUBO) uniform SymbolEvaluatedPropsUBO {
    vec4 text_fill_color;
    vec4 text_halo_color;
    float text_opacity;
    float text_halo_width;
    float text_halo_blur;
    float pad1;
    vec4 icon_fill_color;
    vec4 icon_halo_color;
    float icon_opacity;
    float icon_halo_width;
    float icon_halo_blur;
} props;

layout(location = 0) out vec2 v_tex;
layout(location = 1) out vec3 v_data;
layout(location = 2) out vec4 v_color;
layout(location = 3) out float v_opacity;
layout(location = 4) out float v_halo_width;
layout(location = 5) out float v_halo_blur;

float symbol_size(vec2 a_size, float camera_to_anchor_distance) {
    float a_size_min = floor(a_size.x * 0.5);
    float size;
    if (drawable.is_size_zoom_constant == 0 && drawable.is_size_feature_constant == 0) {
        size = mix(a_size_min, a_size.y, drawable.size_interp) / 128.0;
    } else if (drawable.is_size_zoom_constant != 0 && drawable.is_size_feature_constant == 0) {
        size = a_size_min / 128.0;
    } else {
        size = drawable.size;
    }

    float distance_ratio = drawable.pitch_with_map != 0
                               ? camera_to_anchor_distance / paintParams.camera_to_center_distance
                               : paintParams.camera_to_center_distance / camera_to_anchor_distance;
    float perspective_ratio = clamp(0.5 + 0.5 * distance_ratio, 0.0, 4.0);

    if (drawable.is_offset == 0) {
        size *= perspective_ratio;
    }
    return size;
}

float symbol_rotation(vec2 a_pos, vec4 projectedPoint) {
    if (drawable.rotate_symbol == 0) {
        return 0.0;
    }
    vec4 offsetProjectedPoint = drawable.tile_matrix * vec4(a_pos + vec2(1.0, 0.0), 0.0, 1.0);
    vec2 a = projectedPoint.xy / projectedPoint.w;
    vec2 b = offsetProjectedPoint.xy / offsetProjectedPoint.w;
    return atan((b.y - a.y) / paintParams.aspect_ratio, b.x - a.x);
}

void main() {
    vec4 pos_offset = unpack_short4(a_pos_offset);
    vec4 data = unpack_ushort4(a_data);
    vec2 a_pos = pos_offset.xy + drawable.translation;

    vec4 projectedPoint = drawable.tile_matrix * vec4(a_pos, 0.0, 1.0);
    float size = symbol_size(data.zw, projectedPoint.w);
    float fontScale = drawable.is_text_prop != 0 ? size / 24.0 : size;
    float angle = -a_projected_pos.z + symbol_rotation(a_pos, projectedPoint);
    vec2 offset = pos_offset.zw / 32.0 * fontScale + unpack_short4(a_pixeloffset).xy;

    float s = sin(angle);
    float c = cos(angle);
    vec2 rotated = vec2(c * offset.x + s * offset.y, -s * offset.x + c * offset.y);
    vec4 projected_pos;
    if (drawable.is_along_line != 0 || drawable.is_variable_anchor != 0) {
        projected_pos = vec4(a_projected_pos.xy, 0.0, 1.0);
    } else if (drawable.pitch_with_map != 0) {
        projected_pos = drawable.label_plane_matrix * vec4(a_projected_pos.xy + drawable.translation, 0.0, 1.0);
    } else {
        projected_pos = drawable.label_plane_matrix *
                        (drawable.tile_matrix * vec4(a_projected_pos.xy + drawable.translation, 0.0, 1.0));
    }
    vec4 position = drawable.coord_matrix * vec4(projected_pos.xy / projected_pos.w + rotated, 0.0, 1.0);
    if (drawable.pitch_with_map != 0) {
        position = drawable.tile_matrix * vec4(position.xy, 0.0, 1.0);
    }

    vec2 fade_opacity = unpack_opacity(a_fade_opacity);
    float fade_change = fade_opacity.y > 0.5 ? paintParams.symbol_fade_change : -paintParams.symbol_fade_change;

    gl_Position = clip_space(position);
    v_tex = data.xy / drawable.texsize;
    v_data = vec3(position.w, size, clamp(fade_opacity.x + fade_change, 0.0, 1.0));

    bool is_text = tileProps.is_text != 0;
    vec4 fill_color = property_color(
        6, is_text ? props.text_fill_color : props.icon_fill_color, a_fill_color, drawable.fill_color_t);
    vec4 halo_color = property_color(
        7, is_text ? props.text_halo_color : props.icon_halo_color, a_halo_color, drawable.halo_color_t);
    v_color = tileProps.is_halo != 0 ? halo_color : fill_color;
    v_opacity = property_float(
        5, is_text ? props.text_opacity : props.icon_opacity, a_opacity, drawable.opacity_t);
    v_halo_width = property_float(
        8, is_text ? props.text_halo_width : props.icon_halo_width, a_halo_width, drawable.halo_width_t);
    v_halo_blur = property_float(
        9, is_text ? props.text_halo_blur : props.icon_halo_blur, a_halo_blur, drawable.halo_blur_t);
}
