#version 440

layout(location = 0) in vec2 v_extrude;
layout(location = 1) in float v_antialiasblur;
layout(location = 2) in vec4 v_color;
layout(location = 3) in float v_radius;
layout(location = 4) in float v_blur;
layout(location = 5) in float v_opacity;
layout(location = 6) in vec4 v_stroke_color;
layout(location = 7) in float v_stroke_width;
layout(location = 8) in float v_stroke_opacity;

layout(location = 0) out vec4 fragColor;

void main() {
    float extrude_length = length(v_extrude);
    float antialiased_blur = -max(v_blur, v_antialiasblur);

    float opacity_t = smoothstep(0.0, -antialiased_blur, 1.0 - extrude_length);
    float color_t = v_stroke_width < 0.01
                        ? 0.0
                        : smoothstep(antialiased_blur, 0.0, extrude_length - v_radius / (v_radius + v_stroke_width));

    fragColor = opacity_t * mix(v_color * v_opacity, v_stroke_color * v_stroke_opacity, color_t);
}
