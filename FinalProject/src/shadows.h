#pragma once
#include "renderer.h"

const int LIGHT_MAP_SIZE = 2048;            // texels on each side of a light map
const int REFERENCE_MAP_SIZE = 8192;        // the translucent map that the error view compares with
const int SPLAT_MAP_SIZE = 1024;            // texels on each side of the splat map
const int SPLAT_REFERENCE_SIZE = 4096;      // texels on each side of the light views of the exact reference
const int SPLAT_REFERENCE_STEP = 1 << 16;   // splats that the exact reference computes at a time

// The light maps of the spot or directional light: the depth of the meshes and the transmittance of the splats in front
// of them. They are rebuilt only when an object or one of their settings changes.
struct LightMaps {
    int           size = 0;                 // texels on each side
    Camera        camera;                   // the view from the light
    cy::Matrix4f  matrix;                   // world space to map coordinates: xy and depth in [0, 1] after the division by w
    cy::Vec2f     casterDepths;             // map depths of the nearest and farthest point of the bounding sphere of the meshes
    float         offsetScale = 1;          // the reference copies the depth offsets of the main map in world units
    GLuint        depth = 0;                // depth of the meshes, with stencil 1 where a mesh is
    GLuint        transmittance = 0;        // light that the splats let through to the nearest mesh, 1 where no mesh is
    GLuint        framebuffer = 0;
    bool          valid = false;            // there is a spot or directional light and a mesh
    unsigned      version = ~0u;            // scene version that the maps show
    RenderOptions builtWith;                // options of the last build
};

LightMaps lightMaps, referenceMaps;         // the maps of the light, and the reference of the error view
GLuint    depthValueSampler;                // reads the depth map without the comparison, for the depth view

// The splats seen from the spot or directional light, for the shadows of the splats on each other: an iso-depth map, a deep
// opacity map or the exact reference. It is rebuilt only when the light, a splat model or a setting changes.
struct SplatMap {
    Camera        camera;                   // the view from the light
    cy::Matrix4f  matrix;                   // world space to map coordinates, as in LightMaps
    RenderTarget  target;                   // iso-depth map: surfaceImage holds the depth of the splat surface
    GLuint        layerStart = 0;           // deep opacity map: depth where the splats begin, NO_MESH where there are none
    GLuint        layers[2] = {};           // optical depth of the splats in front of the end of layers 1 to 4 and 5 to 8
    GLuint        startFramebuffer = 0, layersFramebuffer = 0;
    GLuint        tileRangeBuffer = 0;      // exact reference: the splats in front of each tile of the light view
    cy::Vec2f     depthRange;               // view depths shown as blue and red in the splat depth view
    unsigned      version = ~0u;            // splatSceneVersion of the last build
    RenderOptions builtWith;                // options of the last build
};

SplatMap splatMap;

// Creates the light maps of a size. The depth map is read with hardware PCF.
// Outside the maps, the border values (depth 1, transmittance 1) leave every point lit.
void createLightMaps(LightMaps& maps, int size) {
    const float border[4] = { 1, 1, 1, 1 };
    maps.size = size;
    glCreateTextures(GL_TEXTURE_2D, 1, &maps.depth);
    glTextureStorage2D(maps.depth, 1, GL_DEPTH32F_STENCIL8, size, size);
    glTextureParameteri(maps.depth, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(maps.depth, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glCreateTextures(GL_TEXTURE_2D, 1, &maps.transmittance);
    glTextureStorage2D(maps.transmittance, 1, GL_R32F, size, size);
    for (GLuint texture : { maps.depth, maps.transmittance }) {
        glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        glTextureParameterfv(texture, GL_TEXTURE_BORDER_COLOR, border);
    }
    glCreateFramebuffers(1, &maps.framebuffer);
    glNamedFramebufferTexture(maps.framebuffer, GL_DEPTH_STENCIL_ATTACHMENT, maps.depth, 0);
    glNamedFramebufferTexture(maps.framebuffer, GL_COLOR_ATTACHMENT0, maps.transmittance, 0);
}

// Creates the light maps and the splat map and binds them to their texture units. The depth map of the meshes is bound
// twice, with and without the comparison.
void initLightMaps() {
    createLightMaps(lightMaps, LIGHT_MAP_SIZE);
    glBindTextureUnit(UNIT_LIGHT_DEPTH, lightMaps.depth);
    glBindTextureUnit(UNIT_LIGHT_TRANSMITTANCE, lightMaps.transmittance);
    glCreateSamplers(1, &depthValueSampler);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTextureUnit(UNIT_LIGHT_DEPTH_VALUES, lightMaps.depth);
    glBindSampler(UNIT_LIGHT_DEPTH_VALUES, depthValueSampler);

    const float noMesh[4] = { NO_MESH, 0, 0, 0 };       // for the splat map, which is drawn without the meshes
    resizeTarget(splatMap.target, SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
    glClearNamedFramebufferfv(splatMap.target.meshFramebuffer, GL_COLOR, 1, noMesh);
    glTextureParameteri(splatMap.target.surfaceImage, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(splatMap.target.surfaceImage, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(splatMap.target.surfaceImage, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTextureParameteri(splatMap.target.surfaceImage, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glBindTextureUnit(UNIT_SPLAT_DEPTH, splatMap.target.surfaceImage);

    GLuint tiles = groups(SPLAT_REFERENCE_SIZE, TILE_SIZE);
    glCreateBuffers(1, &splatMap.tileRangeBuffer);
    allocateBuffer(splatMap.tileRangeBuffer, (size_t)tiles * tiles * 2 * sizeof(GLuint));

    const GLenum outputs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    recreateTexture(splatMap.layerStart, GL_R32F, SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
    glCreateFramebuffers(1, &splatMap.startFramebuffer);
    glCreateFramebuffers(1, &splatMap.layersFramebuffer);
    glNamedFramebufferTexture(splatMap.startFramebuffer, GL_COLOR_ATTACHMENT0, splatMap.layerStart, 0);
    glTextureParameteri(splatMap.layerStart, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glNamedFramebufferDrawBuffers(splatMap.layersFramebuffer, 2, outputs);
    glBindTextureUnit(UNIT_LAYER_START, splatMap.layerStart);
    for (int i = 0; i < 2; i++) {
        recreateTexture(splatMap.layers[i], GL_RGBA16F, SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
        glNamedFramebufferTexture(splatMap.layersFramebuffer, outputs[i], splatMap.layers[i], 0);
        glTextureParameteri(splatMap.layers[i], GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTextureUnit(UNIT_LAYERS_LOW + i, splatMap.layers[i]);
    }
}

// World space to the coordinates of a map drawn with a camera: xy and depth in [0, 1] after the division by w.
cy::Matrix4f mapMatrix(const Camera& camera) {
    return cy::Matrix4f::Translation(cy::Vec3f(0.5f, 0.5f, 0.5f)) * cy::Matrix4f::Scale(0.5f) * camera.projection * camera.view;
}

// Camera of a spot or directional light that sees a sphere, everything that can shadow it, and a distance behind it. A spot
// light takes the narrower of its own cone, which holds every lit point, and the cone around the sphere.
Camera lightCamera(const SceneObject& light, cy::Vec3f center, float radius, float behind, int size, cy::Vec3f sceneCenter,
                   float sceneExtent) {
    cy::Vec3f direction = -light.rotation.Column(2), up = light.rotation.Column(1);
    if (light.type == OBJECT_SPOT_LIGHT) {
        float distance = (center - light.position).Length();
        cy::Vec3f target = light.position + direction;
        float fovY = 2 * (light.cone + 1) * PI / 180;
        if (distance > 1.01f * radius && 2 * std::asin(1.01f * radius / distance) < fovY) {
            target = center;
            fovY = 2 * std::asin(1.01f * radius / distance);
            if (std::abs(up % (center - light.position)) > 0.99f * distance) up = light.rotation.Column(0);
        }
        return perspectiveCamera(light.position, target, up, fovY, size, size, distance + radius + behind, 0.01f * (distance + radius));
    }
    float toLight = std::max(radius, (center - sceneCenter) % direction + sceneExtent);   // reaches the scene bounds
    float away = radius + behind;
    return orthographicCamera(center - direction * (0.5f * (toLight - away)), direction, up, 1.01f * radius,
                              0.5f * (toLight + away), size, size);
}

// Fits the camera of the light to the meshes with a small margin and finds their map depths. The maps hold their
// shadows and the shadows of the splats on them. Returns false when there is no spot or directional light, or no mesh.
bool fitLightCamera(LightMaps& maps, cy::Vec3f sceneCenter, float sceneExtent) {
    int light = lightIndex();
    if (light < 0 || objects[light].type == OBJECT_POINT_LIGHT) return false;
    cy::Vec3f center(0, 0, 0);              // bounding sphere of the meshes, around the mean of their centers
    float radius = 0;
    int meshes = 0;
    for (const SceneObject& object : objects)
        if (object.type == OBJECT_MESH) { center += object.position; meshes++; }
    if (meshes == 0) return false;
    center /= float(meshes);
    for (const SceneObject& object : objects)
        if (object.type == OBJECT_MESH) radius = std::max(radius, (object.position - center).Length() + std::sqrt(3.0f) * object.size);

    maps.camera = lightCamera(objects[light], center, radius, 0, maps.size, sceneCenter, sceneExtent);
    const Camera& camera = maps.camera;
    float depth = -(camera.view * cy::Vec4f(center, 1.0f)).z;          // view depth of the center of the sphere
    for (int k = 0; k < 2; k++) {
        cy::Vec4f clip = camera.projection * cy::Vec4f(0, 0, -std::max(depth + (k ? radius : -radius), camera.zNear), 1);
        maps.casterDepths[k] = 0.5f * clip.z / clip.w + 0.5f;
    }
    return true;
}

// Depth of the meshes seen from the light, pushed back by four times their slope so that a sloped surface does not
// shadow itself. The stencil marks the texels with a mesh.
void drawMeshDepth(const LightMaps& maps) {
    beginPass(PASS_LIGHT_DEPTH);
    glNamedFramebufferDrawBuffer(maps.framebuffer, GL_NONE);
    glClearNamedFramebufferfi(maps.framebuffer, GL_DEPTH_STENCIL, 0, 1.0f, 0);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(4 * maps.offsetScale, 4);
    depthProgram["view"] = maps.camera.view;
    depthProgram["projection"] = maps.camera.projection;
    drawObjects(depthProgram, false);
    glDisable(GL_POLYGON_OFFSET_FILL);
    endPass();
}

// Transmittance of the splats in front of the meshes, from quads drawn only over the texels with a mesh.
void drawSplatShadows(const LightMaps& maps, const RenderOptions& options) {
    beginPass(PASS_LIGHT_SPLATS);
    const float allLight[4] = { 1, 1, 1, 1 };
    glNamedFramebufferDrawBuffer(maps.framebuffer, GL_COLOR_ATTACHMENT0);
    glClearNamedFramebufferfv(maps.framebuffer, GL_COLOR, 0, allLight);
    if (options.splatShadows) {
        RenderOptions footprints;               // one pair per visible splat, without colors or shadows
        footprints.useTiles = false;
        footprints.computeColor = false;
        footprints.meshShadows = false;
        footprints.mipFilter = true;
        projectSplats(maps.camera, maps.size, maps.size, footprints);

        translucentProgram["viewport"].Set(maps.size, maps.size);
        translucentProgram["projection"] = maps.camera.projection;
        translucentProgram["orthographic"] = (int)maps.camera.orthographic;
        translucentProgram["peakDepth"] = (int)options.peakDepth;
        translucentProgram["bias"] = options.shadowBias * maps.offsetScale / maps.camera.focal;
        glEnable(GL_BLEND);
        glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glStencilFunc(GL_EQUAL, 1, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        translucentProgram.Bind();
        glDrawArraysIndirect(GL_TRIANGLE_STRIP, (void*)(INDIRECT_DRAW * sizeof(GLuint)));
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);     // the camera preprocess rewrites the records that the quads read
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    endPass();
}

// True when two sets of options give the same light maps. The splat settings count only when the splats cast shadows.
bool sameMapSettings(const RenderOptions& a, const RenderOptions& b) {
    if (a.splatShadows != b.splatShadows) return false;
    return !a.splatShadows || (a.peakDepth == b.peakDepth && a.shadowBias == b.shadowBias);
}

// Rebuilds the light maps if an object or one of their settings changed since the last build. Call it every frame after
// trackSceneChanges and before the passes that read the maps.
void updateLightMaps(LightMaps& maps, const RenderOptions& options, cy::Vec3f sceneCenter, float sceneExtent) {
    if (maps.version == sceneVersion && sameMapSettings(maps.builtWith, options)) return;
    maps.version = sceneVersion;
    maps.builtWith = options;
    maps.valid = fitLightCamera(maps, sceneCenter, sceneExtent);
    if (!maps.valid) return;
    maps.matrix = mapMatrix(maps.camera);
    glBindFramebuffer(GL_FRAMEBUFFER, maps.framebuffer);
    glViewport(0, 0, maps.size, maps.size);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    drawMeshDepth(maps);
    drawSplatShadows(maps, options);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
}

// Rebuilds the reference of the error view if needed: the translucent map at the peak depth, at 8192x8192, with the
// light camera and the depth offsets of the main map in world units. The maps are created on first use.
void updateReferenceMaps(const RenderOptions& options, cy::Vec3f sceneCenter, float sceneExtent) {
    if (!referenceMaps.framebuffer) {
        createLightMaps(referenceMaps, REFERENCE_MAP_SIZE);
        referenceMaps.offsetScale = float(REFERENCE_MAP_SIZE) / LIGHT_MAP_SIZE;
        glBindTextureUnit(UNIT_REFERENCE_TRANSMITTANCE, referenceMaps.transmittance);
    }
    RenderOptions reference;
    reference.splatShadows = true;
    reference.peakDepth = true;
    reference.shadowBias = options.shadowBias;
    timingEnabled = false;
    updateLightMaps(referenceMaps, reference, sceneCenter, sceneExtent);
    timingEnabled = true;
}

// Fills the deep opacity map of Yuksel and Keyser from the projected splats. The first pass finds the depth where the splats
// begin in each texel. The second adds the optical depth of each splat to its layer and to all layers behind it.
void drawDeepOpacityMap(float layerSpacing) {
    const float noSplat[4] = { NO_MESH, 0, 0, 0 }, zero[4] = { 0, 0, 0, 0 };
    glClearNamedFramebufferfv(splatMap.startFramebuffer, GL_COLOR, 0, noSplat);
    glClearNamedFramebufferfv(splatMap.layersFramebuffer, GL_COLOR, 0, zero);
    glClearNamedFramebufferfv(splatMap.layersFramebuffer, GL_COLOR, 1, zero);
    glViewport(0, 0, SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
    opacityProgram["viewport"].Set(SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
    opacityProgram["projection"] = splatMap.camera.projection;
    opacityProgram["orthographic"] = (int)splatMap.camera.orthographic;
    opacityProgram["peakDepth"] = 0;                    // opacity.frag computes the peak in each texel
    opacityProgram["bias"] = 0.0f;
    opacityProgram["layerSpacing"] = layerSpacing;
    opacityProgram.Bind();
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (bool findStart : { true, false }) {
        glBindFramebuffer(GL_FRAMEBUFFER, findStart ? splatMap.startFramebuffer : splatMap.layersFramebuffer);
        glBlendEquation(findStart ? GL_MIN : GL_FUNC_ADD);
        opacityProgram["findStart"] = (int)findStart;
        glDrawArraysIndirect(GL_TRIANGLE_STRIP, (void*)(INDIRECT_DRAW * sizeof(GLuint)));
    }
    glDisable(GL_BLEND);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);     // the camera preprocess rewrites the records that the quads read
}

// Computes the exact reference for the splats from first to end, from the splats sorted in a view of the light. It takes
// small steps, because Windows resets the GPU when one piece of work takes longer than two seconds.
void traceSplatLight(const Camera& camera, int first, int end, float splatBias, bool lightOutside) {
    const int size = SPLAT_REFERENCE_SIZE;
    referenceProgram["splatCount"] = (GLuint)end;
    referenceProgram["lightOutside"] = (int)lightOutside;
    referenceProgram["view"] = camera.view;
    referenceProgram["eye"] = eyeOf(camera);
    referenceProgram["orthographic"] = (int)camera.orthographic;
    referenceProgram["viewport"].Set(size, size);
    referenceProgram["tilesX"] = (int)groups(size, TILE_SIZE);
    referenceProgram["focal"] = camera.focal;
    referenceProgram["splatBias"] = splatBias;
    for (; first < end; first += SPLAT_REFERENCE_STEP) {
        referenceProgram["firstSplat"] = (GLuint)first;
        dispatch(referenceProgram, groups(SPLAT_REFERENCE_STEP, 64));
        glFinish();
    }
}

// Computes the exact reference. The view of the scene gives the environment without the splat models, whose many small splats
// would share a few tiles. A closer view of each model then gives the model, and the environment that the model can shadow.
void traceScene(const RenderOptions& footprints, float splatBias, cy::Vec3f sceneCenter, float sceneExtent) {
    const int size = SPLAT_REFERENCE_SIZE;
    GLuint pairs[2];
    uploadSplatModels(false);
    do sortSplats(splatMap.camera, size, size, splatMap.tileRangeBuffer, footprints); while (fitSortBuffers(pairs));
    traceSplatLight(splatMap.camera, 0, environmentSplats, splatBias, true);
    uploadSplatModels(true);
    int first = environmentSplats;
    for (int k = 0; k < (int)splatModels.size(); k++) {
        int i = splatObjectIndex(k), end = splatModels[k].end;
        if (i >= 0) {
            float radius = splatModels[k].halfSize.Length() * objects[i].size;
            Camera camera = lightCamera(objects[lightIndex()], objects[i].position, radius, 2 * sceneExtent, size, sceneCenter, sceneExtent);
            do sortSplats(camera, size, size, splatMap.tileRangeBuffer, footprints); while (fitSortBuffers(pairs));
            traceSplatLight(camera, 0, environmentSplats, splatBias, false);
            traceSplatLight(camera, first, end, splatBias * objects[i].size, true);
        }
        first = end;
    }
}

// True when two sets of options give the same splat map. The layer spacing and the bias count only for the methods that
// build with them.
bool sameSplatSettings(const RenderOptions& a, const RenderOptions& b) {
    return a.splatMethod == b.splatMethod && (a.splatMethod != SPLATS_OPACITY || a.layerSpacing == b.layerSpacing) &&
           (a.splatMethod != SPLATS_REFERENCE || a.splatBias == b.splatBias);
}

// Rebuilds the splat map if the light, a splat model or a setting has changed since the last build. A spot light sees its
// cone. A directional light sees the middle of the scene, with 80% of the splats. Call it every frame with L on.
void updateSplatMap(const RenderOptions& options, cy::Vec3f sceneCenter, float sceneRadius, float sceneExtent) {
    const SceneObject& light = objects[lightIndex()];
    if (splatMap.version == splatSceneVersion && sameSplatSettings(splatMap.builtWith, options)) return;
    splatMap.version = splatSceneVersion;
    splatMap.builtWith = options;
    int size = options.splatMethod == SPLATS_REFERENCE ? SPLAT_REFERENCE_SIZE : SPLAT_MAP_SIZE;
    cy::Vec3f direction = -light.rotation.Column(2), up = light.rotation.Column(1);
    if (light.type == OBJECT_SPOT_LIGHT) {
        float zFar = (light.position - sceneCenter).Length() + sceneExtent;
        splatMap.camera = perspectiveCamera(light.position, light.position + direction, up, 2 * (light.cone + 1) * PI / 180,
                                            size, size, zFar, 0.05f * light.reach);
        splatMap.depthRange = cy::Vec2f(0, 3 * light.reach);
    } else {
        splatMap.camera = orthographicCamera(sceneCenter, direction, up, sceneRadius, sceneExtent, size, size);
        float middle = (sceneCenter - splatMap.camera.position) % direction;
        splatMap.depthRange = cy::Vec2f(middle - 0.5f * sceneRadius, middle + 0.5f * sceneRadius);
    }
    splatMap.matrix = mapMatrix(splatMap.camera);

    RenderOptions footprints;                   // no colors, shadows or meshes
    footprints.computeColor = false;
    footprints.meshShadows = false;
    footprints.mipFilter = true;
    footprints.useTiles = options.splatMethod != SPLATS_OPACITY;
    GLuint pairs[2];
    beginPass(PASS_SPLAT_MAP);
    if (options.splatMethod == SPLATS_ISO) {
        do renderSplats(splatMap.camera, splatMap.target, footprints); while (fitSortBuffers(pairs));
    } else if (options.splatMethod == SPLATS_OPACITY) {
        projectSplats(splatMap.camera, size, size, footprints);     // one pair per splat always fits
        drawDeepOpacityMap(options.layerSpacing);
    } else {
        traceScene(footprints, options.splatBias, sceneCenter, sceneExtent);
    }
    endPass();
}

// Copies the light of the scene, the matrices of its maps, the biases and the layer spacing to the uniform block of the
// shaders. Call it every frame, after updateLightMaps and updateSplatMap.
void uploadLights(const RenderOptions& options) {
    LightBlock lights = packLights();
    if (lightMaps.valid) {
        lights.hasLightMaps = 1;
        lights.lightBias = options.shadowBias / lightMaps.camera.focal;     // a texel spans w / focal world units
        std::copy(lightMaps.matrix.cell, lightMaps.matrix.cell + 16, lights.lightMapMatrix);
    }
    if (splatMap.version != ~0u) {
        cy::Vec4f depth = -splatMap.camera.view.GetRow(2);
        lights.splatBias = options.splatBias;
        lights.layerSpacing = options.layerSpacing;
        std::copy(splatMap.matrix.cell, splatMap.matrix.cell + 16, lights.splatMapMatrix);
        std::copy(&depth.x, &depth.x + 4, lights.splatMapDepth);
    }
    glNamedBufferSubData(lightBuffer, 0, sizeof(lights), &lights);
}
