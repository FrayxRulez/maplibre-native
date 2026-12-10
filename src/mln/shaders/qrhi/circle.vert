#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_VERTEX_STAGE
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

layout(location = 0) in uint a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_radius;
layout(location = 3) in vec2 a_blur;
layout(location = 4) in vec2 a_opacity;
layout(location = 5) in vec4 a_stroke_color;
layout(location = 6) in vec2 a_stroke_width;
layout(location = 7) in vec2 a_stroke_opacity;

layout(std140, binding = idCircleDrawableUBO) uniform CircleDrawableUBO {
    mat4 tile_matrix;
    vec2 extrude_scale;
    float color_t;
    float radius_t;
    float blur_t;
    float opacity_t;
    float stroke_color_t;
    float stroke_width_t;
    float stroke_opacity_t;
} drawable;

layout(std140, binding = idCircleEvaluatedPropsUBO) uniform CircleEvaluatedPropsUBO {
    vec4 color;
    vec4 stroke_color;
    float radius;
    float blur;
    float opacity;
    float stroke_width;
    float stroke_opacity;
    int scale_with_map;
    int pitch_with_map;
} props;

layout(location = 0) out vec2 v_extrude;
layout(location = 1) out float v_antialiasblur;
layout(location = 2) out vec4 v_color;
layout(location = 3) out float v_radius;
layout(location = 4) out float v_blur;
layout(location = 5) out float v_opacity;
layout(location = 6) out vec4 v_stroke_color;
layout(location = 7) out float v_stroke_width;
layout(location = 8) out float v_stroke_opacity;

void main() {
    float radius = property_float(2, props.radius, a_radius, drawable.radius_t);
    float stroke_width = property_float(6, props.stroke_width, a_stroke_width, drawable.stroke_width_t);

    // The extrusion is in the low bit of the position, which is doubled to hold it.
    vec2 pos = unpack_short2(a_pos);
    vec2 extrude = mod(pos, 2.0) * 2.0 - 1.0;
    vec2 circle_center = floor(pos * 0.5);

    float extent = radius + stroke_width;
    vec4 position;
    if (props.pitch_with_map != 0) {
        float corner_scale = extent;
        if (props.scale_with_map == 0) {
            vec4 projected_center = drawable.tile_matrix * vec4(circle_center, 0.0, 1.0);
            corner_scale *= projected_center.w / paintParams.camera_to_center_distance;
        }
        position = drawable.tile_matrix *
                   vec4(circle_center + extrude * corner_scale * drawable.extrude_scale, 0.0, 1.0);
    } else {
        position = drawable.tile_matrix * vec4(circle_center, 0.0, 1.0);
        float factor = extent * (props.scale_with_map != 0 ? paintParams.camera_to_center_distance : position.w);
        position.xy += extrude * factor * drawable.extrude_scale;
    }

    gl_Position = clip_space(position);
    v_extrude = extrude;
    v_antialiasblur = 1.0 / paintParams.pixel_ratio / extent;
    v_color = property_color(1, props.color, a_color, drawable.color_t);
    v_radius = radius;
    v_blur = property_float(3, props.blur, a_blur, drawable.blur_t);
    v_opacity = property_float(4, props.opacity, a_opacity, drawable.opacity_t);
    v_stroke_color = property_color(5, props.stroke_color, a_stroke_color, drawable.stroke_color_t);
    v_stroke_width = stroke_width;
    v_stroke_opacity = property_float(7, props.stroke_opacity, a_stroke_opacity, drawable.stroke_opacity_t);
}
