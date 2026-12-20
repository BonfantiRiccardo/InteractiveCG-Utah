#version 460 core
#include "common.glsl"

layout(binding = UNIT_MESH_INFO) uniform sampler2D meshInfo;     // r: view depth of the meshes
uniform bool peakDepth;         // as in tile_render.comp

in vec2 offset;
flat in vec4 conicOpacity;
flat in vec4 colorDepth;
flat in vec2 slope;

out vec4 fragColor;

// Gaussian falloff of one splat, with premultiplied alpha for back-to-front blending. Fragments behind a mesh are dropped.
void main() {
    float alpha = splatAlpha(conicOpacity, offset);
    if (alpha == 0.0) discard;
    float depth = colorDepth.a;
    if (peakDepth) depth = limitPeak(depth + dot(slope, offset), depth);
    if (depth >= texelFetch(meshInfo, ivec2(gl_FragCoord.xy), 0).r) discard;
    fragColor = vec4(colorDepth.rgb * alpha, alpha);
}
