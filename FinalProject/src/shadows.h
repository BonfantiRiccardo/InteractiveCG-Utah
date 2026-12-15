#pragma once
#include "renderer.h"

const int LIGHT_MAP_SIZE = 2048;            // texels on each side of a light map
const int REFERENCE_MAP_SIZE = 8192;        // the translucent map that the error view compares with
const int SPLAT_MAP_SIZE = 1024;            // texels on each side of the splat map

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

// The splats seen from the spot or directional light, for the shadows of the splats on each other. The splats do not move,
// so the map is rebuilt only when the light does.
struct SplatMap {
    Camera        camera;                   // the view from the light
    cy::Matrix4f  matrix;                   // world space to map coordinates, as in LightMaps
    RenderTarget  target;                   // surfaceImage holds the depth of the splat surface
    cy::Vec2f     depthRange;               // view depths shown as blue and red in the splat depth view
    bool          built = false;            // false until the first build, and after a reload of the shaders
    SceneObject   light;                    // the light of the last build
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
}

// World space to the coordinates of a map drawn with a camera: xy and depth in [0, 1] after the division by w.
cy::Matrix4f mapMatrix(const Camera& camera) {
    return cy::Matrix4f::Translation(cy::Vec3f(0.5f, 0.5f, 0.5f)) * cy::Matrix4f::Scale(0.5f) * camera.projection * camera.view;
}

// Fits the camera of the light to the meshes with a small margin and finds their map depths. The maps hold their
// shadows and the shadows of the splats on them. Returns false when there is no spot or directional light, or no mesh.
bool fitLightCamera(LightMaps& maps, cy::Vec3f sceneCenter, float sceneExtent) {
    Camera& camera = maps.camera;
    int size = maps.size, light = lightIndex();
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

    const SceneObject& source = objects[light];
    cy::Vec3f direction = -source.rotation.Column(2), up = source.rotation.Column(1);
    if (source.type == OBJECT_SPOT_LIGHT) {
        // the narrower of two cones: the spot, which holds every lit point, and the bounding sphere seen from the light,
        // which holds every point that a mesh can shadow
        float distance = (center - source.position).Length(), zFar = distance + radius;
        cy::Vec3f target = source.position + direction;
        float fovY = 2 * (source.cone + 1) * PI / 180;
        if (distance > 1.01f * radius && 2 * std::asin(1.01f * radius / distance) < fovY) {
            target = center;
            fovY = 2 * std::asin(1.01f * radius / distance);
            if (std::abs(up % (center - source.position)) > 0.99f * distance) up = source.rotation.Column(0);
        }
        camera = perspectiveCamera(source.position, target, up, fovY, size, size, zFar, 0.01f * zFar);
    } else {
        float toLight = std::max(radius, (center - sceneCenter) % direction + sceneExtent);   // reaches the scene bounds
        camera = orthographicCamera(center - direction * (0.5f * (toLight - radius)), direction, up, 1.01f * radius,
                                    0.5f * (toLight + radius), size, size);
    }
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

// Rebuilds the splat map if the light has changed since the last build. A spot light sees its cone. A directional light
// sees the middle of the scene, with 80% of the splats. Call it every frame before the passes that read the map.
void updateSplatMap(cy::Vec3f sceneCenter, float sceneRadius, float sceneExtent) {
    const SceneObject& light = objects[lightIndex()];
    if (splatMap.built && sameObject(splatMap.light, light)) return;
    splatMap.built = true;
    splatMap.light = light;
    cy::Vec3f direction = -light.rotation.Column(2), up = light.rotation.Column(1);
    if (light.type == OBJECT_SPOT_LIGHT) {
        float zFar = (light.position - sceneCenter).Length() + sceneExtent;
        splatMap.camera = perspectiveCamera(light.position, light.position + direction, up, 2 * (light.cone + 1) * PI / 180,
                                            SPLAT_MAP_SIZE, SPLAT_MAP_SIZE, zFar, 0.05f * light.reach);
        splatMap.depthRange = cy::Vec2f(0, 3 * light.reach);
    } else {
        splatMap.camera = orthographicCamera(sceneCenter, direction, up, sceneRadius, sceneExtent, SPLAT_MAP_SIZE, SPLAT_MAP_SIZE);
        float middle = (sceneCenter - splatMap.camera.position) % direction;
        splatMap.depthRange = cy::Vec2f(middle - 0.5f * sceneRadius, middle + 0.5f * sceneRadius);
    }
    splatMap.matrix = mapMatrix(splatMap.camera);

    RenderOptions footprints;                   // no colors, shadows or meshes, only the depth of the surface
    footprints.computeColor = false;
    footprints.meshShadows = false;
    footprints.mipFilter = true;
    GLuint pairs[2];
    beginPass(PASS_SPLAT_MAP);
    do renderSplats(splatMap.camera, splatMap.target, footprints); while (fitSortBuffers(pairs));
    endPass();
}

// Copies the light of the scene, the matrices of its maps and the biases to the uniform block of the shaders. Call it every
// frame, after updateLightMaps and updateSplatMap.
void uploadLights(const RenderOptions& options) {
    LightBlock lights = packLights();
    if (lightMaps.valid) {
        lights.hasLightMaps = 1;
        lights.lightBias = options.shadowBias / lightMaps.camera.focal;     // a texel spans w / focal world units
        std::copy(lightMaps.matrix.cell, lightMaps.matrix.cell + 16, lights.lightMapMatrix);
    }
    if (splatMap.built) {
        cy::Vec4f depth = -splatMap.camera.view.GetRow(2);
        lights.splatBias = options.splatBias;
        std::copy(splatMap.matrix.cell, splatMap.matrix.cell + 16, lights.splatMapMatrix);
        std::copy(&depth.x, &depth.x + 4, lights.splatMapDepth);
    }
    glNamedBufferSubData(lightBuffer, 0, sizeof(lights), &lights);
}
