#version 460 core
#include "common.glsl"

layout(early_fragment_tests) in;    // the depth and stencil tests first drop the fragments behind a mesh or over no mesh

in vec2 offset;
flat in vec4 conicOpacity;

out vec4 fragColor;

// Opacity of a splat at a texel of the light map. The blending multiplies the transmittance there by 1 - alpha.
void main() {
    float power = -0.5 * (conicOpacity.x * offset.x * offset.x + conicOpacity.z * offset.y * offset.y)
                - conicOpacity.y * offset.x * offset.y;
    float alpha = min(0.99, conicOpacity.w * exp(power));
    if (power > 0.0 || alpha < ALPHA_MIN) discard;
    fragColor = vec4(0.0, 0.0, 0.0, alpha);
}
