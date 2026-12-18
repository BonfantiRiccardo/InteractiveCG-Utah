#version 460 core
#define USE_RECORDS
#define USE_PAIRS
#include "common.glsl"

uniform ivec2 viewport;             // size of the light map
uniform mat4  projection;           // of the light
uniform bool  orthographic;
uniform bool  peakDepth;            // the depth of a splat at its peak along each ray from the light, not at its center
uniform float bias;                 // distance that a splat moves away from the light, divided by its w

out vec2 offset;                    // from the splat mean, in texels
flat out vec4 conicOpacity;
flat out vec3 depthSlope;           // view depth at the mean, and its change per texel away from it

// One quad per splat that the light sees, over its bounding box, with the depth of the splat seen from the light.
// The bias moves the splat away from the light, so that a splat touching a mesh does not shadow it.
void main() {
    Record r = record[sortValue[gl_InstanceID]];
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    offset = corner * r.meanExtent.zw;
    conicOpacity = r.conicOpacity;
    float depth = r.colorDepth.a;
    depthSlope = vec3(depth, r.depthSlope);
    if (peakDepth) depth = clamp(depth + dot(r.depthSlope.xy, offset), depth * (1.0 - PEAK_RANGE), depth * (1.0 + PEAK_RANGE));
    depth += bias * (orthographic ? 1.0 : depth);
    vec4 clip = projection * vec4(0.0, 0.0, -depth, 1.0);
    gl_Position = vec4((r.meanExtent.xy + offset + 0.5) / vec2(viewport) * 2.0 - 1.0, clip.z / clip.w, 1.0);
}
