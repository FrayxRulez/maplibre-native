#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_VERTEX_STAGE
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

// Distances are scaled before they go into the buffers so long segments fit; this undoes it.
#define LINE_DISTANCE_SCALE 2.0

layout(location = 0) in uint a_pos_normal;
layout(location = 1) in vec4 a_data;
layout(location = 2) in vec4 a_color;
layout(location = 3) in vec2 a_blur;
layout(location = 4) in vec2 a_opacity;
layout(location = 5) in vec2 a_gapwidth;
layout(location = 6) in vec2 a_offset;
layout(location = 7) in vec2 a_width;
layout(location = 8) in vec2 a_floorwidth;

layout(std140, binding = idLineDrawableUBO) uniform LineSDFDrawableUBO {
    mat4 tile_matrix;
    vec2 patternscale_a;
    vec2 patternscale_b;
    float tex_y_a;
    float tex_y_b;
    float ratio;
    float color_t;
    float blur_t;
    float opacity_t;
    float gapwidth_t;
    float offset_t;
    float width_t;
    float floorwidth_t;
} drawable;

layout(std140, binding = idLineEvaluatedPropsUBO) uniform LineEvaluatedPropsUBO {
    vec4 color;
    float blur;
    float opacity;
    float gapwidth;
    float line_offset;
    float width;
    float floorwidth;
} props;

layout(location = 0) out vec2 v_width2;
layout(location = 1) out vec2 v_normal;
layout(location = 2) out float v_gamma_scale;
layout(location = 3) out vec4 v_color;
layout(location = 4) out float v_blur;
layout(location = 5) out float v_opacity;
layout(location = 6) out vec2 v_tex_a;
layout(location = 7) out vec2 v_tex_b;
layout(location = 8) out float v_floorwidth;

void main() {
    float gapwidth = property_float(5, props.gapwidth, a_gapwidth, drawable.gapwidth_t);
    float line_offset = property_float(6, props.line_offset, a_offset, drawable.offset_t);
    float width = property_float(7, props.width, a_width, drawable.width_t);
    float floorwidth = property_float(8, props.floorwidth, a_floorwidth, drawable.floorwidth_t);

    vec4 data = unpack_ubyte4(a_data);
    LineVertex lv = line_vertex(unpack_short2(a_pos_normal),
                                data,
                                drawable.tile_matrix,
                                drawable.ratio,
                                gapwidth,
                                line_offset,
                                width,
                                paintParams.pixel_ratio,
                                paintParams.units_to_pixels);
    float a_linesofar = (floor(data.z / 4.0) + data.w * 64.0) * LINE_DISTANCE_SCALE;

    gl_Position = clip_space(lv.position);
    v_width2 = lv.width2;
    v_normal = lv.normal;
    v_gamma_scale = lv.gamma_scale;
    v_color = property_color(2, props.color, a_color, drawable.color_t);
    v_blur = property_float(3, props.blur, a_blur, drawable.blur_t);
    v_opacity = property_float(4, props.opacity, a_opacity, drawable.opacity_t);
    v_tex_a = vec2(a_linesofar * drawable.patternscale_a.x / floorwidth,
                   lv.normal.y * drawable.patternscale_a.y + drawable.tex_y_a);
    v_tex_b = vec2(a_linesofar * drawable.patternscale_b.x / floorwidth,
                   lv.normal.y * drawable.patternscale_b.y + drawable.tex_y_b);
    v_floorwidth = floorwidth;
}
