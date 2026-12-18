layout(binding = UNIT_LIGHT_DEPTH) uniform sampler2DShadow lightDepth;     // depth of the meshes seen from the light
layout(binding = UNIT_LIGHT_TRANSMITTANCE) uniform sampler2D lightTransmittance;  // light that the splats let through to the meshes
layout(binding = UNIT_SPLAT_DEPTH) uniform sampler2D splatDepth;   // depth of the splat surface seen from the light, 0 where none
layout(binding = UNIT_LAYER_START) uniform sampler2D layerStart;   // deep opacity map: depth where the splats begin
layout(binding = UNIT_LAYERS_LOW) uniform sampler2D layersLow;     // optical depth in front of the end of layers 1 to 4
layout(binding = UNIT_LAYERS_HIGH) uniform sampler2D layersHigh;   // the same for layers 5 to 8

// Light map coordinates of a point moved toward the light by a few texels: xy and depth after the division by w, then w.
vec4 lightMapPoint(vec3 point) {
    float w = (lightMapMatrix * vec4(point, 1.0)).w;
    vec3 toLight = normalize(light.position.xyz - point * light.position.w);
    vec4 p = lightMapMatrix * vec4(point + toLight * (lightBias * w), 1.0);
    return vec4(p.xyz / p.w, p.w);
}

// Fraction of the light that the meshes let through to a point: 0 in their shadow, 1 outside it, filtered over 2x2 texels.
// Beyond the far plane, a point is compared at the far plane.
float meshVisibility(vec3 point) {
    if (hasLightMaps == 0u) return 1.0;
    vec4 p = lightMapPoint(point);
    if (p.w <= 0.0) return 1.0;
    return textureLod(lightDepth, vec3(p.xy, min(p.z, 1.0)), 0.0);
}

// Fraction of the light that the splats let through to a point on a mesh. The map holds it for the mesh surface nearest
// to the light, the only one that the light reaches.
float splatTransmittance(vec3 point) {
    if (hasLightMaps == 0u) return 1.0;
    vec4 p = lightMapPoint(point);
    if (p.w <= 0.0) return 1.0;
    return textureLod(lightTransmittance, p.xy, 0.0).r;
}

// Splat map coordinates of a point moved toward the light by the bias: xy, and its view depth in z. A point behind the
// light gets a z of 0.
vec3 splatMapPoint(vec3 point) {
    point += normalize(light.position.xyz - point * light.position.w) * splatBias;
    vec4 p = splatMapMatrix * vec4(point, 1.0);
    return p.w > 0.0 ? vec3(p.xy / p.w, dot(splatMapDepth, vec4(point, 1.0))) : vec3(0.0);
}

// Fraction of the light that the splats let through to a splat, from the iso-depth map: 0 behind the surface that the
// light sees, 1 in front of it, filtered over 2x2 texels. Outside the map every point is lit.
float isoVisibility(vec3 point) {
    vec3 p = splatMapPoint(point);
    if (p.z <= 0.0) return 1.0;
    vec4 surface = textureGather(splatDepth, p.xy);
    vec4 lit = vec4(equal(surface, vec4(0.0))) + vec4(greaterThanEqual(surface, vec4(p.z)));
    vec2 f = fract(p.xy * vec2(textureSize(splatDepth, 0)) - 0.5);
    return mix(mix(lit.w, lit.z, f.x), mix(lit.x, lit.y, f.x), f.y);
}

// Transmittance at a view depth in one texel of the deep opacity map. The optical depth grows linearly inside each layer
// and stays constant behind the last one. low and high are the parts of the layers in front of the depth.
float layerTransmittance(ivec2 texel, float depth) {
    float t = (depth - texelFetch(layerStart, texel, 0).r) / layerSpacing;
    if (t <= 0.0) return 1.0;
    vec4 low = clamp((t - LAYER_END_LOW) / LAYER_SIZE_LOW + 1.0, 0.0, 1.0);
    vec4 high = clamp((t - LAYER_END_HIGH) / LAYER_SIZE_HIGH + 1.0, 0.0, 1.0);
    return exp(-dot(texelFetch(layersLow, texel, 0), low - vec4(low.yzw, high.x)) -
               dot(texelFetch(layersHigh, texel, 0), high - vec4(high.yzw, 0.0)));
}

// Fraction of the light that the splats let through to a splat, from the deep opacity map. The layers start at another depth
// in each texel, so the transmittance is filtered over 2x2 texels, not the layers. Outside the map every point is lit.
float layerVisibility(vec3 point) {
    vec3 p = splatMapPoint(point);
    vec2 size = vec2(textureSize(layerStart, 0)), texel = p.xy * size - 0.5;
    if (p.z <= 0.0 || any(lessThan(texel, vec2(0.0))) || any(greaterThanEqual(texel, size - 1.0))) return 1.0;
    ivec2 corner = ivec2(texel);
    vec2 f = fract(texel);
    return mix(mix(layerTransmittance(corner, p.z), layerTransmittance(corner + ivec2(1, 0), p.z), f.x),
               mix(layerTransmittance(corner + ivec2(0, 1), p.z), layerTransmittance(corner + ivec2(1, 1), p.z), f.x), f.y);
}

// Fraction of the light that reaches a splat past the meshes and the other splats.
float splatVisibility(vec3 point, bool meshes, int splatMethod) {
    float visibility = meshes ? meshVisibility(point) : 1.0;
    if (visibility == 0.0) return 0.0;
    if (splatMethod == SPLATS_ISO) visibility *= isoVisibility(point);
    if (splatMethod == SPLATS_OPACITY) visibility *= layerVisibility(point);
    return visibility;
}
