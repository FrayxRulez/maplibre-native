#version 440
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(std140, binding = idBackgroundPropsUBO) uniform BackgroundPropsUBO {
    vec4 color;
    float opacity;
} props;

layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = props.color * props.opacity;
}
