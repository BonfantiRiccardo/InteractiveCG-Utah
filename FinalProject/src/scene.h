#pragma once
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
#include <cyMatrix.h>
#include <cyTriMesh.h>
#include "splat_loader.h"

const float PI = 3.14159265f;
const int   MAX_SPLAT_MODELS = 8;       // as in shaders/common.glsl
const int   PALETTE_SIZE = 6;
const cy::Vec3f PALETTE[PALETTE_SIZE] = { { 1, 1, 1 }, { 1, 0.75f, 0.5f }, { 0.55f, 0.7f, 1 },
                                          { 1, 0.35f, 0.3f }, { 0.4f, 1, 0.45f }, { 1, 0.62f, 0.62f } };

enum ObjectType { OBJECT_MESH, OBJECT_POINT_LIGHT, OBJECT_SPOT_LIGHT, OBJECT_DIRECTIONAL_LIGHT, OBJECT_SPLATS, OBJECT_TYPES };
const char* OBJECT_NAMES[OBJECT_TYPES] = { "mesh", "point light", "spot light", "directional light", "splat model" };

// Turns from the axes of a file to z up with the front toward -y. Columns: where the x, y and z axes of the file go.
const cy::Matrix3f Z_UP = cy::Matrix3f::Identity();
const cy::Matrix3f Y_UP = cy::Matrix3f(cy::Vec3f(1, 0, 0), cy::Vec3f(0, 0, 1), cy::Vec3f(0, -1, 0));     // front toward +z
const cy::Matrix3f X_DOWN = cy::Matrix3f(cy::Vec3f(0, 0, -1), cy::Vec3f(-1, 0, 0), cy::Vec3f(0, 1, 0));  // front toward -z

// An OBJ model that the meshes can use. The models other than the teapot are optional.
struct Model {
    const char* name;
    const char* file;
    cy::Matrix3f turn;                      // from the axes of the file to z up
    bool materials;                         // use the colors and textures of its materials, otherwise one palette color
    std::vector<std::string> hidden;        // materials to leave out
};
const std::vector<Model> MODELS = {
    { "teapot", "../models/teapot/teapot.obj", Z_UP, false, {} },
    { "BB-8", "../models/BB-8/BB-8.obj", Y_UP, true, { "floor", "shadow", "Smoke" } },
    { "R2-D2", "../models/r2d2/star_wars_r2d2.obj", Y_UP, true, {} },
    { "Grogu", "../models/Grogu/Grogu.obj", X_DOWN, true, {} },
    { "TIE fighter", "../models/tie-fighter/tie_UV.obj", Y_UP, true, {} },
    { "Millennium Falcon", "../models/millennium_falcon/millennium_falcon.obj", Y_UP, true, {} } };

// Splat models that are loaded as objects when the program starts without arguments. The missing ones are left out.
struct SplatFile { const char* name; const char* file; };
const std::vector<SplatFile> SPLAT_FILES = { { "flower vase", "../models/splats/flower_vase/scene.ply" },
                                             { "LEGO bonsai", "../models/splats/bonsai/scene.ply" },
                                             { "wolf", "../models/splats/wolf/scene.ply" } };

// Up directions of the enclosed environments that do not have -y up, by the name of their folder.
struct EnvironmentUp { const char* name; cy::Vec3f up; };
const std::vector<EnvironmentUp> ENVIRONMENT_UPS = { { "drjohnson", cy::Vec3f(0.843f, -0.005f, -0.538f) } };

// A splat model that can stand in the scene as an object, once. Its splats follow those of the environment in the buffers.
struct SplatModel {
    std::string  name;
    int          end;               // one past its last splat
    cy::Matrix4f toShape;           // file to shape space, which has z up, the origin in the middle and a largest side of 2
    cy::Vec3f    halfSize;          // half of the box around the shape
};

// A mesh, a splat model, or a light with the shape that marks it. A light shines along its local -z axis.
struct SceneObject {
    ObjectType   type;
    cy::Vec3f    position;
    cy::Matrix3f rotation;          // columns: the local axes in world space
    float        size;              // half of the largest side of the shape, in world units
    int          model = 0;         // meshes: index in MODELS, splat models: index in splatModels
    int          color = 0;         // index in PALETTE: albedo of a mesh, tint of a light
    float        intensity = 1;     // lights: irradiance at the distance reach, relative to the sky of the capture
    float        reach = 1;         // point and spot lights: distance at which the intensity applies
    float        cone = 25;         // spot lights: half angle in degrees
};

// Vertices of a shape that are drawn with one material.
struct Part {
    int         first, count;
    cy::Vec3f   color = cy::Vec3f(1, 1, 1);     // diffuse color, times the palette color of the object
    std::string textureFile;                    // diffuse texture, empty for none
    unsigned    texture = 0;                    // its OpenGL texture, created by the renderer
};

// Triangles of a model or of the shape of a light inside the vertex buffer, scaled so that the largest side is 2.
struct Shape {
    int   count = 0;                // vertices, 0 for a model that could not be loaded
    float base = 0;                 // distance from the origin of the shape down to its lowest point
    std::vector<Part> parts;        // one per kept material, then one for the faces without a material
};

// Content of the light buffer, in the layout of the uniform block of shaders/lighting.glsl.
struct LightBlock {
    float    light[12];             // position, direction, color: 4 floats each
    unsigned hasLight;
    float    ambient;
    unsigned hasLightMaps;          // the light casts shadows through the light maps of shadows.h
    float    lightBias;             // distance that a point moves toward the light before a lookup, divided by its w
    float    lightMapMatrix[16];    // world space to light map coordinates, column-major
    float    splatMapMatrix[16];    // the same for the splat map of shadows.h, which covers the scene
    float    splatMapDepth[4];      // dot with (point, 1): view depth of a point in the splat map
    float    splatBias;             // distance that a splat moves toward the light before a lookup in the splat map
    float    layerSpacing;          // size of the first layer of the deep opacity map
    float    padding[2];            // the size of the block is a multiple of 16 bytes
};

// Content of the buffer that places the splat models, in the layout of the uniform block of shaders/common.glsl.
struct SplatModelBlock {
    float    toWorld[MAX_SPLAT_MODELS][16];     // splats of a model to world space, column-major
    unsigned models[MAX_SPLAT_MODELS][4];       // one past the last splat, 1 if the model is in the scene
    unsigned environment[4];                    // splats of the environment, 1 if it was trained with the Mip filter
};

std::vector<SceneObject> objects;
std::vector<SplatModel> splatModels;
int   environmentSplats = 0;        // splats of the environment, the first ones in the buffers
bool  environmentMip = false;       // the environment was trained with the Mip filter
Shape shapes[OBJECT_TYPES];         // the shapes of the lights, by type. The meshes use modelShapes
std::vector<Shape> modelShapes;     // one per entry of MODELS
int   selected = -1;                // index in objects, or -1
float ambient = 1;                  // scale of the light of the capture
bool  showLightShapes = true;
unsigned sceneVersion = 0;          // grows whenever an object moves or changes shape, so cached light maps know when to rebuild
unsigned splatSceneVersion = 0;     // the same without the meshes, for the shadows of the splats on each other

// Appends the triangles of an OBJ file as 8 floats per vertex: the position and the texture u, the normal and the texture v.
// A model is centered on the bounding box of its faces and turned z up. The spot light shape keeps the origin of its file.
bool addObjShape(std::vector<float>& vertices, Shape& shape, const char* file, const Model* model) {
    cy::TriMesh mesh;
    bool materials = model && model->materials;
    if (!mesh.LoadFromFileObj(file, materials)) { std::cerr << "Cannot load " << file << std::endl; return false; }
    if (!mesh.HasNormals()) mesh.ComputeNormals();
    cy::Matrix3f turn = model ? model->turn : Z_UP;

    // faces of the kept materials, then the faces without a material
    struct Range { int first, count, material; };
    std::vector<Range> ranges;
    int assigned = 0;
    for (int m = 0; materials && m < (int)mesh.NM(); m++) {
        Range range = { mesh.GetMaterialFirstFace(m), mesh.GetMaterialFaceCount(m), m };
        const char* name = mesh.M(m).name.data;
        if (!name || std::find(model->hidden.begin(), model->hidden.end(), name) == model->hidden.end()) ranges.push_back(range);
        assigned = range.first + range.count;
    }
    if (assigned < (int)mesh.NF()) ranges.push_back({ assigned, (int)mesh.NF() - assigned, -1 });

    cy::Vec3f low(1e30f, 1e30f, 1e30f), high = -low;
    for (const Range& range : ranges)
        for (int face = range.first; face < range.first + range.count; face++)
            for (int corner = 0; corner < 3; corner++) {
                cy::Vec3f p = turn * mesh.V(mesh.F(face).v[corner]);
                for (int k = 0; k < 3; k++) { low[k] = std::min(low[k], p[k]); high[k] = std::max(high[k], p[k]); }
            }
    cy::Vec3f origin = model ? (low + high) * 0.5f : cy::Vec3f(0, 0, 0);
    float scale = 2.0f / (high - low).Max();
    int first = int(vertices.size() / 8);
    shape.base = (origin.z - low.z) * scale;
    std::string folder = std::string(file).substr(0, std::string(file).find_last_of('/') + 1);
    for (const Range& range : ranges) {
        Part part;
        part.first = int(vertices.size() / 8);
        part.count = 3 * range.count;
        if (range.material >= 0) {
            const cy::TriMesh::Mtl& material = mesh.M(range.material);
            part.color = cy::Vec3f(material.Kd[0], material.Kd[1], material.Kd[2]);
            if (material.map_Kd.data && mesh.HasTextureVertices()) part.textureFile = folder + material.map_Kd.data;
        }
        for (int face = range.first; face < range.first + range.count; face++)
            for (int corner = 0; corner < 3; corner++) {
                cy::Vec3f p = (turn * mesh.V(mesh.F(face).v[corner]) - origin) * scale, n = turn * mesh.VN(mesh.FN(face).v[corner]);
                cy::Vec3f t = mesh.HasTextureVertices() ? mesh.VT(mesh.FT(face).v[corner]) : cy::Vec3f(0, 0, 0);
                vertices.insert(vertices.end(), { p.x, p.y, p.z, t.x, n.x, n.y, n.z, t.y });
            }
        shape.parts.push_back(part);
    }
    shape.count = int(vertices.size() / 8) - first;
    return true;
}

// Appends a surface of revolution around the z axis, with one normal per face. The profile is a list of (radius, z).
void addRevolvedShape(std::vector<float>& vertices, Shape& shape, const std::vector<cy::Vec2f>& profile) {
    const int SIDES = 16;
    auto point = [&](int i, int side) {
        float angle = 2 * PI * side / SIDES;
        return cy::Vec3f(profile[i].x * std::cos(angle), profile[i].x * std::sin(angle), profile[i].y);
    };
    int first = int(vertices.size() / 8);
    shape.base = 1;
    for (int i = 0; i + 1 < (int)profile.size(); i++)
        for (int side = 0; side < SIDES; side++) {
            cy::Vec3f quad[4] = { point(i, side), point(i + 1, side), point(i + 1, side + 1), point(i, side + 1) };
            cy::Vec3f n = ((quad[2] - quad[0]) ^ (quad[3] - quad[1])).GetNormalized();
            for (int corner : { 0, 1, 2, 0, 2, 3 }) {
                cy::Vec3f p = quad[corner];
                vertices.insert(vertices.end(), { p.x, p.y, p.z, 1, n.x, n.y, n.z, 0 });
            }
        }
    shape.count = int(vertices.size() / 8) - first;
    shape.parts = { Part{ first, shape.count } };
}

// Builds the vertices of the shapes: the models (all optional but the teapot), a sphere, the pyramid of light.obj (apex at
// the origin, open toward -z) and an arrow that points along -z.
bool buildShapes(std::vector<float>& vertices) {
    std::vector<cy::Vec2f> sphere, arrow = { { 0, 1 }, { 0.07f, 1 }, { 0.07f, -0.3f }, { 0.25f, -0.3f }, { 0, -1 } };
    for (int i = 0; i <= 8; i++) sphere.push_back(cy::Vec2f(std::sin(PI * i / 8), std::cos(PI * i / 8)));
    modelShapes.resize(MODELS.size());
    for (size_t m = 0; m < MODELS.size(); m++)
        if (!addObjShape(vertices, modelShapes[m], MODELS[m].file, &MODELS[m]) && m == 0) return false;
    addRevolvedShape(vertices, shapes[OBJECT_POINT_LIGHT], sphere);
    if (!addObjShape(vertices, shapes[OBJECT_SPOT_LIGHT], "../models/light/light.obj", nullptr)) return false;
    addRevolvedShape(vertices, shapes[OBJECT_DIRECTIONAL_LIGHT], arrow);
    return true;
}

// Fits the shape of a splat model, whose file has -y up, to its splats. Each splat counts with its opacity times its size, and
// 0.2% are left out on each side, because captured objects have faint splats around them.
SplatModel fitSplatModel(const std::string& name, const SplatData& splats, int end) {
    const cy::Matrix3f turn(cy::Vec3f(1, 0, 0), cy::Vec3f(0, 0, -1), cy::Vec3f(0, 1, 0));      // columns: where x, y and z go
    cy::Vec3f low(0, 0, 0), high(0, 0, 0);
    std::vector<std::pair<float, float>> values(splats.count);     // coordinate and weight of each splat
    for (int axis = 0; axis < 3; axis++) {
        double total = 0, sum = 0;
        for (int i = 0; i < splats.count; i++) {
            const float* covariance = &splats.covariances[6 * i];
            float weight = splats.positions[4 * i + 3] * (covariance[0] + covariance[3] + covariance[5]);
            if (!(weight > 0)) weight = 0;      // also for a splat with a broken rotation
            values[i] = { (turn * cy::Vec3f(&splats.positions[4 * i]))[axis], weight };
            total += weight;
        }
        std::sort(values.begin(), values.end());
        for (const auto& value : values) {
            if (sum <= 0.002 * total) low[axis] = value.first;
            if (sum <= 0.998 * total) high[axis] = value.first;
            sum += value.second;
        }
    }
    float scale = 2.0f / std::max((high - low).Max(), 1e-6f);
    return { name, end, cy::Matrix4f(turn * scale, (low + high) * (-0.5f * scale)), (high - low) * (0.5f * scale) };
}

// Loads a splat model and appends its splats to those loaded before. A model that does not load is left out.
void addSplatModel(SplatData& splats, const std::string& name, const char* file) {
    SplatData model;
    if ((int)splatModels.size() == MAX_SPLAT_MODELS) { std::cerr << "Too many splat models for " << file << std::endl; return; }
    if (!loadPly(file, model)) return;
    splats.count += model.count;
    splats.positions.insert(splats.positions.end(), model.positions.begin(), model.positions.end());
    splats.covariances.insert(splats.covariances.end(), model.covariances.begin(), model.covariances.end());
    splats.normals.insert(splats.normals.end(), model.normals.begin(), model.normals.end());
    splats.sh.insert(splats.sh.end(), model.sh.begin(), model.sh.end());
    splatModels.push_back(fitSplatModel(name, model, splats.count));
}

bool isLight(const SceneObject& object) {
    return object.type == OBJECT_POINT_LIGHT || object.type == OBJECT_SPOT_LIGHT || object.type == OBJECT_DIRECTIONAL_LIGHT;
}

// The shape of an object: its model for a mesh, the shape of its type for a light.
const Shape& shapeOf(const SceneObject& object) {
    return object.type == OBJECT_MESH ? modelShapes[object.model] : shapes[object.type];
}

// True when two objects have the same type, model, transform, size and cone, everything that the light maps depend on.
bool sameObject(const SceneObject& a, const SceneObject& b) {
    return a.type == b.type && a.model == b.model && a.position == b.position && a.rotation == b.rotation &&
           a.size == b.size && a.cone == b.cone;
}

// Replaces the first list of objects by the second. Returns true if they were not the same.
bool updateObjects(std::vector<SceneObject>& last, const std::vector<SceneObject>& now) {
    if (last.size() == now.size() && std::equal(now.begin(), now.end(), last.begin(), sameObject)) return false;
    last = now;
    return true;
}

// Starts a new version of the scene, and of the scene without the meshes, if an object changed since the last call. Call it
// once per frame.
void trackSceneChanges() {
    static std::vector<SceneObject> last, lastWithoutMeshes;
    std::vector<SceneObject> withoutMeshes;
    for (const SceneObject& object : objects) if (object.type != OBJECT_MESH) withoutMeshes.push_back(object);
    if (updateObjects(last, objects)) sceneVersion++;
    if (updateObjects(lastWithoutMeshes, withoutMeshes)) splatSceneVersion++;
}

// Index of the light among the objects, or -1 if there is none. The scene has at most one light.
int lightIndex() {
    for (int i = 0; i < (int)objects.size(); i++) if (isLight(objects[i])) return i;
    return -1;
}

// Index of the object that shows a splat model, or -1 if the model is not in the scene.
int splatObjectIndex(int model) {
    for (int i = 0; i < (int)objects.size(); i++) if (objects[i].type == OBJECT_SPLATS && objects[i].model == model) return i;
    return -1;
}

// Packs the places of the splat models for the shaders.
SplatModelBlock packSplatModels() {
    SplatModelBlock block = {};
    block.environment[0] = environmentSplats;
    block.environment[1] = environmentMip;
    for (int k = 0; k < (int)splatModels.size(); k++) {
        int i = splatObjectIndex(k);
        block.models[k][0] = splatModels[k].end;
        block.models[k][1] = i >= 0;
        if (i < 0) continue;
        cy::Matrix4f toWorld = cy::Matrix4f(objects[i].rotation * objects[i].size, objects[i].position) * splatModels[k].toShape;
        std::copy(toWorld.cell, toWorld.cell + 16, block.toWorld[k]);
    }
    return block;
}

// Packs the light of the scene for the shaders.
LightBlock packLights() {
    LightBlock block = {};
    block.ambient = ambient;
    int i = lightIndex();
    if (i < 0) return block;
    const SceneObject& object = objects[i];
    bool directional = object.type == OBJECT_DIRECTIONAL_LIGHT, spot = object.type == OBJECT_SPOT_LIGHT;
    cy::Vec3f direction = -object.rotation.Column(2);
    cy::Vec3f p = directional ? -direction : object.position;       // a directional light stores the direction toward it
    cy::Vec3f color = PALETTE[object.color] * object.intensity;
    float values[12] = { p.x, p.y, p.z, directional ? 0.0f : 1.0f,
                         direction.x, direction.y, direction.z, spot ? std::cos(object.cone * PI / 180) : -2.0f,
                         color.x, color.y, color.z, object.reach };
    std::copy(values, values + 12, block.light);
    block.hasLight = 1;
    return block;
}
