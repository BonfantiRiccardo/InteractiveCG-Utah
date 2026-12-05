#version 460 core
#include "common.glsl"

layout(early_fragment_tests) in;    // as in translucent.frag
uniform uint samples;               // number of binary shadow maps, at most 64

in vec2 offset;
flat in vec4 conicOpacity;
flat in uint splat;

out uvec2 fragBits;                 // bit k is 0 where this splat blocks the light in map k

// Integer hash with good mixing (lowbias32 by C. Wellons).
uint hash(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Hashed shadows: in map k the splat blocks the light where a hash of the splat, the texel and k is below its alpha.
// The logic operation AND keeps a bit set only where no splat blocks the light.
void main() {
    float power = -0.5 * (conicOpacity.x * offset.x * offset.x + conicOpacity.z * offset.y * offset.y)
                - conicOpacity.y * offset.x * offset.y;
    float alpha = min(0.99, conicOpacity.w * exp(power));
    if (power > 0.0 || alpha < ALPHA_MIN) discard;
    uint seed = hash(splat ^ hash(uint(gl_FragCoord.x) ^ hash(uint(gl_FragCoord.y))));
    uvec2 bits = uvec2(~0u);
    for (uint k = 0u; k < samples; k++)
        if (float(hash(seed + k) >> 8) < alpha * 16777216.0) bits[k >> 5] &= ~(1u << (k & 31u));
    fragBits = bits;
}
