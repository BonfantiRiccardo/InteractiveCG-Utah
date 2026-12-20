#version 460 core
#define USE_TILES
#include "common.glsl"
#include "lighting.glsl"

layout(binding = UNIT_IMAGE) uniform sampler2D image;               // output of the active renderer
layout(binding = UNIT_OTHER_IMAGE) uniform sampler2D otherImage;     // output of the other renderer
layout(binding = UNIT_SURFACE) uniform sampler2D surfaceImage;       // view depth of the visible surface, from the tile renderer
layout(binding = UNIT_MESH_INFO) uniform sampler2D meshInfo;         // g: id of the object drawn at each pixel
layout(binding = UNIT_LIGHT_DEPTH_VALUES) uniform sampler2D lightDepth;    // the depth map, read without the comparison
layout(binding = UNIT_LIGHT_TRANSMITTANCE) uniform sampler2D lightTransmittance;
layout(binding = UNIT_REFERENCE_TRANSMITTANCE) uniform sampler2D referenceTransmittance;   // translucent map at 8192x8192
layout(binding = UNIT_SPLAT_DEPTH) uniform sampler2D splatDepth;     // iso-depth map of the splats
layout(binding = UNIT_LAYER_START) uniform sampler2D layerStart;     // deep opacity map: depth where the splats begin
layout(binding = UNIT_LAYERS_HIGH) uniform sampler2D layersHigh;     // a: optical depth of all the splats
uniform int debugView;          // one of the VIEW_ constants of common.glsl
uniform int tilesX;
uniform int selectedId;         // id of the selected object, 0 for none
uniform float depthRange;       // depth shown as red in the depth view
uniform vec2 lightDepthRange;   // map depths shown as blue and red in the light depth view
uniform vec2 splatDepthRange;   // view depths shown as blue and red in the splat depth view
uniform int  splatMethod;       // the splat map that is in use

out vec4 fragColor;

const float HEAT_MAX = 4000.0;  // splats per tile shown as red

// Color scale from blue (0) through green to red (1).
vec3 heat(float t) {
    return clamp(1.5 - abs(4.0 * t - vec3(3.0, 2.0, 1.0)), 0.0, 1.0);
}

// One of the light maps, or the splat map, as a square in the middle of the image. Texels without a mesh, or without a
// surface in the splat map, are dark blue. The difference from the reference is red for more light and green for less.
vec3 lightMapView(ivec2 pixel) {
    vec2 size = vec2(textureSize(image, 0));
    float side = min(size.x, size.y);
    vec2 uv = (vec2(pixel) + 0.5 - 0.5 * (size - side)) / side;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return vec3(0.0);
    if (debugView >= VIEW_SPLAT_DEPTH) {
        if (splatMethod == SPLATS_OFF || splatMethod == SPLATS_REFERENCE) return vec3(0.0);
        bool layers = splatMethod == SPLATS_OPACITY;
        float surface = layers ? texture(layerStart, uv).r : texture(splatDepth, uv).r;
        if (debugView == VIEW_SPLAT_TRANSMITTANCE) return vec3(layers ? exp(-texture(layersHigh, uv).a) : float(surface == 0.0));
        if (surface == 0.0 || surface == NO_MESH) return vec3(0.0, 0.0, 0.25);
        return heat(clamp((surface - splatDepthRange.x) / (splatDepthRange.y - splatDepthRange.x), 0.0, 1.0));
    }
    if (hasLightMaps == 0u) return vec3(0.0);
    float depth = texture(lightDepth, uv).r;
    if (depth >= 1.0) return vec3(0.0, 0.0, 0.25);
    if (debugView == VIEW_LIGHT_DEPTH) return heat(clamp((depth - lightDepthRange.x) / (lightDepthRange.y - lightDepthRange.x), 0.0, 1.0));
    float transmittance = texture(lightTransmittance, uv).r;
    if (debugView == VIEW_TRANSMITTANCE) return vec3(transmittance);
    float error = 4.0 * (transmittance - texture(referenceTransmittance, uv).r);
    return vec3(max(error, 0.0), max(-error, 0.0), 0.0);
}

// Final image of the frame, with the selected debug view.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    if (debugView >= VIEW_LIGHT_DEPTH) { fragColor = vec4(lightMapView(pixel), 1.0); return; }
    vec3 color = clamp(texelFetch(image, pixel, 0).rgb, 0.0, 1.0);
    if (debugView == VIEW_TILE_LOAD) {           // if debug is "splats per tile" show heat map
        ivec2 tile = pixel / TILE_SIZE;
        uvec2 range = tileRange[tile.y * tilesX + tile.x];
        color = mix(color, heat(min(float(range.y - range.x) / HEAT_MAX, 1.0)), 0.8);
    }
    // if debug is "difference between the renderers" show absolute difference
    if (debugView == VIEW_DIFFERENCE) color = 16.0 * abs(color - clamp(texelFetch(otherImage, pixel, 0).rgb, 0.0, 1.0));
    if (debugView == VIEW_DEPTH) {
        float depth = texelFetch(surfaceImage, pixel, 0).r;
        color = depth > 0.0 ? heat(min(depth / depthRange, 1.0)) : vec3(0.0);
    }

    // outline of the selected object: pixels where some, but not all, of the four neighbors two pixels away belong to it
    if (selectedId > 0) {
        const ivec2 NEIGHBOR[4] = ivec2[](ivec2(2, 0), ivec2(-2, 0), ivec2(0, 2), ivec2(0, -2));
        int inside = 0;
        for (int k = 0; k < 4; k++) {
            ivec2 p = clamp(pixel + NEIGHBOR[k], ivec2(0), textureSize(meshInfo, 0) - 1);
            inside += int(texelFetch(meshInfo, p, 0).g) == selectedId ? 1 : 0;
        }
        if (inside > 0 && inside < 4) color = vec3(1.0, 0.85, 0.1);
    }
    fragColor = vec4(color, 1.0);       // draw the final color with full opacity
}
