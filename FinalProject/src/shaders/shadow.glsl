layout(binding = UNIT_LIGHT_DEPTH) uniform sampler2DShadow lightDepth;     // depth of the meshes seen from the light
layout(binding = UNIT_LIGHT_TRANSMITTANCE) uniform sampler2D lightTransmittance;  // light that the splats let through to the meshes
layout(binding = UNIT_SPLAT_DEPTH) uniform sampler2D splatDepth;   // depth of the splat surface seen from the light, 0 where none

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

// Fraction of the light that the splats let through to a splat, from the iso-depth map: 0 behind the surface that the
// light sees, 1 in front of it, filtered over 2x2 texels. Outside the map every point is lit.
float isoVisibility(vec3 point) {
    point += normalize(light.position.xyz - point * light.position.w) * splatBias;
    vec4 p = splatMapMatrix * vec4(point, 1.0);
    if (p.w <= 0.0) return 1.0;
    vec4 surface = textureGather(splatDepth, p.xy / p.w);
    vec4 lit = vec4(equal(surface, vec4(0.0))) + vec4(greaterThanEqual(surface, vec4(dot(splatMapDepth, vec4(point, 1.0)))));
    vec2 f = fract(p.xy / p.w * vec2(textureSize(splatDepth, 0)) - 0.5);
    return mix(mix(lit.w, lit.z, f.x), mix(lit.x, lit.y, f.x), f.y);
}

// Fraction of the light that reaches a splat past the meshes and the other splats.
float splatVisibility(vec3 point, bool meshes, int splatMethod) {
    float visibility = meshes ? meshVisibility(point) : 1.0;
    if (splatMethod == SPLATS_ISO && visibility > 0.0) visibility *= isoVisibility(point);
    return visibility;
}
