#pragma once
#include "renderer.h"

const int LIGHT_MAP_SIZE = 2048;            // texels on each side of a light map
const int REFERENCE_MAP_SIZE = 8192;        // the translucent map that the error view compares with

// The light maps of the spot or directional light: the depth of the meshes and the transmittance of the splats in front
// of them. They are rebuilt only when an object or one of their settings changes.
struct LightMaps {
    int           size = 0;                 // texels on each side
    Camera        camera;                   // the view from the light
    cy::Matrix4f  matrix;                   // world space to map coordinates: xy and depth in [0, 1] after the division by w
    cy::Vec2f     casterDepths;             // map depths of the nearest and farthest point of the bounding sphere of the teapots
    float         offsetScale = 1;          // the reference copies the depth offsets of the main map in world units
    GLuint        depth = 0;                // depth of the meshes, with stencil 1 where a mesh is
    GLuint        transmittance = 0;        // light that the splats let through to the nearest mesh, 1 where no mesh is
    GLuint        hashedBits = 0;           // hashed shadows: bit k is set where the light passes in binary map k
    GLuint        framebuffer = 0;
    bool          valid = false;            // there is a spot or directional light and a teapot
    unsigned      version = ~0u;            // scene version that the maps show
    RenderOptions builtWith;                // options of the last build
};

LightMaps lightMaps, referenceMaps;         // the maps of the light, and the reference of the error view
GLuint    depthValueSampler;                // reads the depth map without the comparison, for the depth view

// Creates the light maps of a size, and the bits of the hashed shadows if asked. The depth map is read with hardware PCF.
// Outside the maps, the border values (depth 1, transmittance 1) leave every point lit.
void createLightMaps(LightMaps& maps, int size, bool hashed) {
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
    if (hashed) {
        glCreateTextures(GL_TEXTURE_2D, 1, &maps.hashedBits);
        glTextureStorage2D(maps.hashedBits, 1, GL_RG32UI, size, size);
        glNamedFramebufferTexture(maps.framebuffer, GL_COLOR_ATTACHMENT1, maps.hashedBits, 0);
    }
}

// Creates the light maps and binds them to their texture units, the depth map twice: with and without the comparison.
void initLightMaps() {
    createLightMaps(lightMaps, LIGHT_MAP_SIZE, true);
    glBindTextureUnit(UNIT_LIGHT_DEPTH, lightMaps.depth);
    glBindTextureUnit(UNIT_LIGHT_TRANSMITTANCE, lightMaps.transmittance);
    glCreateSamplers(1, &depthValueSampler);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(depthValueSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTextureUnit(UNIT_LIGHT_DEPTH_VALUES, lightMaps.depth);
    glBindSampler(UNIT_LIGHT_DEPTH_VALUES, depthValueSampler);
}

// Fits the camera of the light to the teapots with a small margin and finds their map depths. The maps hold their
// shadows and the shadows of the splats on them. Returns false when there is no spot or directional light, or no teapot.
bool fitLightCamera(LightMaps& maps, cy::Vec3f sceneCenter, float sceneExtent) {
    Camera& camera = maps.camera;
    int size = maps.size, light = lightIndex();
    if (light < 0 || objects[light].type == OBJECT_POINT_LIGHT) return false;
    cy::Vec3f center(0, 0, 0);              // bounding sphere of the teapots, around the mean of their centers
    float radius = 0;
    int teapots = 0;
    for (const SceneObject& object : objects)
        if (object.type == OBJECT_MESH) { center += object.position; teapots++; }
    if (teapots == 0) return false;
    center /= float(teapots);
    for (const SceneObject& object : objects)
        if (object.type == OBJECT_MESH) radius = std::max(radius, (object.position - center).Length() + std::sqrt(3.0f) * object.size);

    const SceneObject& source = objects[light];
    cy::Vec3f direction = -source.rotation.Column(2), up = source.rotation.Column(1);
    if (source.type == OBJECT_SPOT_LIGHT) {
        // the narrower of two cones: the spot, which holds every lit point, and the bounding sphere seen from the light,
        // which holds every point that a teapot can shadow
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

// Transmittance of the splats in front of the meshes, from quads drawn only over the texels with a mesh. Hashed shadows
// keep one bit per binary map, and a compute pass turns the bits into their mean.
void drawSplatShadows(const LightMaps& maps, const RenderOptions& options) {
    beginPass(PASS_LIGHT_SPLATS);
    const float allLight[4] = { 1, 1, 1, 1 };
    glNamedFramebufferDrawBuffer(maps.framebuffer, GL_COLOR_ATTACHMENT0);
    glClearNamedFramebufferfv(maps.framebuffer, GL_COLOR, 0, allLight);
    if (options.casters != CASTERS_OFF) {
        RenderOptions footprints;               // one pair per visible splat, without colors or shadows
        footprints.useTiles = false;
        footprints.computeColor = false;
        footprints.receivers = RECEIVERS_OFF;
        projectSplats(maps.camera, maps.size, maps.size, footprints);

        bool hashed = options.casters == CASTERS_HASHED;
        GLuint samples = (GLuint)std::lround(options.hashedSamples);
        cy::GLSLProgram& program = hashed ? hashedProgram : translucentProgram;
        program["viewport"].Set(maps.size, maps.size);
        program["projection"] = maps.camera.projection;
        program["orthographic"] = (int)maps.camera.orthographic;
        program["peakDepth"] = (int)options.peakDepth;
        program["bias"] = options.shadowBias * maps.offsetScale / maps.camera.focal;
        if (hashed) {
            const GLuint allPass[4] = { ~0u, ~0u, 0, 0 };
            glNamedFramebufferDrawBuffer(maps.framebuffer, GL_COLOR_ATTACHMENT1);
            glClearNamedFramebufferuiv(maps.framebuffer, GL_COLOR, 0, allPass);
            glEnable(GL_COLOR_LOGIC_OP);
            glLogicOp(GL_AND);
            hashedProgram["samples"] = samples;
        } else {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
            translucentProgram["clip"] = int(options.casters == CASTERS_CLIP);
            translucentProgram["clipThreshold"] = options.clipThreshold;
        }
        glDepthMask(GL_FALSE);
        glStencilFunc(GL_EQUAL, 1, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        program.Bind();
        glDrawArraysIndirect(GL_TRIANGLE_STRIP, (void*)(INDIRECT_DRAW * sizeof(GLuint)));
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);     // the camera preprocess rewrites the records that the quads read
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_COLOR_LOGIC_OP);
        if (hashed) {
            glBindImageTexture(IMAGE_HASHED, maps.hashedBits, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RG32UI);
            glBindImageTexture(IMAGE_TRANSMITTANCE, maps.transmittance, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
            hashedMeanProgram["samples"] = samples;
            dispatch(hashedMeanProgram, groups(maps.size, 16), groups(maps.size, 16));
        }
    }
    endPass();
}

// True when two sets of options give the same light maps. The settings of a method count only when it is chosen.
bool sameMapSettings(const RenderOptions& a, const RenderOptions& b) {
    if (a.casters != b.casters) return false;
    if (a.casters == CASTERS_OFF) return true;
    return a.peakDepth == b.peakDepth && a.shadowBias == b.shadowBias &&
           (a.casters != CASTERS_CLIP || a.clipThreshold == b.clipThreshold) &&
           (a.casters != CASTERS_HASHED || std::lround(a.hashedSamples) == std::lround(b.hashedSamples));
}

// Rebuilds the light maps if an object or one of their settings changed since the last build. Call it every frame after
// trackSceneChanges and before the passes that read the maps.
void updateLightMaps(LightMaps& maps, const RenderOptions& options, cy::Vec3f sceneCenter, float sceneExtent) {
    if (maps.version == sceneVersion && sameMapSettings(maps.builtWith, options)) return;
    maps.version = sceneVersion;
    maps.builtWith = options;
    maps.valid = fitLightCamera(maps, sceneCenter, sceneExtent);
    if (!maps.valid) return;
    const Camera& camera = maps.camera;
    cy::Matrix4f toMap = cy::Matrix4f::Translation(cy::Vec3f(0.5f, 0.5f, 0.5f)) * cy::Matrix4f::Scale(0.5f);    // [-1, 1] to [0, 1]
    maps.matrix = toMap * camera.projection * camera.view;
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
        createLightMaps(referenceMaps, REFERENCE_MAP_SIZE, false);
        referenceMaps.offsetScale = float(REFERENCE_MAP_SIZE) / LIGHT_MAP_SIZE;
        glBindTextureUnit(UNIT_REFERENCE_TRANSMITTANCE, referenceMaps.transmittance);
    }
    RenderOptions reference;
    reference.casters = CASTERS_TRANSLUCENT;
    reference.peakDepth = true;
    reference.shadowBias = options.shadowBias;
    timingEnabled = false;
    updateLightMaps(referenceMaps, reference, sceneCenter, sceneExtent);
    timingEnabled = true;
}

// Copies the light of the scene, the matrix of its light maps and the bias to the uniform block of the shaders. Call it every
// frame, after updateLightMaps.
void uploadLights(const RenderOptions& options) {
    LightBlock lights = packLights();
    if (lightMaps.valid) {
        lights.hasLightMaps = 1;
        lights.lightBias = options.shadowBias / lightMaps.camera.focal;     // a texel spans w / focal world units
        std::copy(lightMaps.matrix.cell, lightMaps.matrix.cell + 16, lights.lightMapMatrix);
    }
    glNamedBufferSubData(lightBuffer, 0, sizeof(lights), &lights);
}
