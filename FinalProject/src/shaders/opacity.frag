#version 460 core
#include "common.glsl"

layout(binding = UNIT_LAYER_START) uniform sampler2D layerStart;    // depth where the splats begin, from the first pass
uniform bool  findStart;        // first pass: write the depth of the splat, of which the blending keeps the smallest
uniform float layerSpacing;     // size of the first layer. Layer k is k times as large

const float START_ALPHA = 0.1;  // fainter splats do not start the layers, since many of them float above the surfaces

in vec2 offset;
flat in vec4 conicOpacity;
flat in vec3 depthSlope;

layout(location = 0) out vec4 low;      // the depth in the first pass, then layers 1 to 4
layout(location = 1) out vec4 high;     // layers 5 to 8

// Adds the optical depth of a splat, -ln(1 - alpha), to the layer that holds it and to all layers behind that one.
// A splat in front of the start counts in the first layer, and a splat behind the last layer in the last one.
void main() {
    float alpha = splatAlpha(conicOpacity, offset);
    if (alpha == 0.0 || (findStart && alpha < START_ALPHA)) discard;
    float peak = limitPeak(depthSlope.x + dot(depthSlope.yz, offset), depthSlope.x);
    low = vec4(peak);
    if (findStart) return;
    float t = (peak - texelFetch(layerStart, ivec2(gl_FragCoord.xy), 0).r) / layerSpacing;
    float opticalDepth = -log(1.0 - alpha);
    low = opticalDepth * vec4(lessThanEqual(vec4(t), LAYER_END_LOW));
    high = opticalDepth * vec4(lessThanEqual(vec3(t), LAYER_END_HIGH.xyz), 1.0);
}
