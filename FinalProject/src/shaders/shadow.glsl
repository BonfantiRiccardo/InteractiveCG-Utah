layout(binding = UNIT_LIGHT_DEPTH) uniform sampler2DShadow lightDepth;     // depth of the meshes seen from the light
layout(binding = UNIT_LIGHT_TRANSMITTANCE) uniform sampler2D lightTransmittance;  // light that the splats let through to the meshes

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
