#version 460 core
#include "common.glsl"

layout(early_fragment_tests) in;    // the depth and stencil tests first drop the fragments behind a mesh or over no mesh

in vec2 offset;
flat in vec4 conicOpacity;

out vec4 fragColor;

// Opacity of a splat at a texel of the light map. The blending multiplies the transmittance there by 1 - alpha.
void main() {
    float alpha = splatAlpha(conicOpacity, offset);
    if (alpha == 0.0) discard;
    fragColor = vec4(0.0, 0.0, 0.0, alpha);
}
