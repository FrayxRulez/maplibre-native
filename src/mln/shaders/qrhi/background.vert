#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_VERTEX_STAGE
#include "common.glsl"

layout(location = 0) in uint a_pos;

layout(std140, binding = idBackgroundDrawableUBO) uniform BackgroundDrawableUBO {
    mat4 tile_matrix;
} drawable;

void main() {
    gl_Position = clip_space(drawable.tile_matrix * vec4(unpack_short2(a_pos), 0.0, 1.0));
}
