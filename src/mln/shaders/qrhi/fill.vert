#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_VERTEX_STAGE
#include "common.glsl"

layout(location = 0) in uint a_pos;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_opacity;

layout(std140, binding = idFillDrawableUBO) uniform FillDrawableUBO {
    mat4 tile_matrix;
    float color_t;
    float opacity_t;
} drawable;

layout(std140, binding = idFillEvaluatedPropsUBO) uniform FillEvaluatedPropsUBO {
    vec4 color;
    vec4 outline_color;
    float opacity;
} props;

layout(location = 0) out vec4 v_color;
layout(location = 1) out float v_opacity;

void main() {
    gl_Position = clip_space(drawable.tile_matrix * vec4(unpack_short2(a_pos), 0.0, 1.0));
    v_color = property_color(1, props.color, a_color, drawable.color_t);
    v_opacity = property_float(2, props.opacity, a_opacity, drawable.opacity_t);
}
