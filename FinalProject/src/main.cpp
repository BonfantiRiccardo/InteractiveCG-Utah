#include <GL/glew.h>
#include <GL/wglew.h>
#include <GL/freeglut.h>
#include <cctype>
#include <chrono>
#include <cstdio>
#include "lodepng.h"
#include "renderer.h"
#include "shadows.h"

extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement = 1; }     // laptops with two GPUs: use the NVIDIA one

const char* VIEW_NAMES[VIEW_COUNT] = { "image", "splats per tile (red = 4000)", "difference between the renderers x16",
                                       "normals", "flatness", "light without the captured colors", "surface depth",
                                       "shadow mask (1 lit, 0 in shadow)", "light map: depth of the meshes (blue near, red far)",
                                       "light map: transmittance of the splats",
                                       "light map: transmittance minus an 8192x8192 translucent map x4 (red more light, green less)",
                                       "splat map: depth where the splats begin to block the light (blue near, red far)",
                                       "splat map: transmittance of all splats" };
const char* METHOD_NAMES[SPLAT_METHODS] = { "off", "iso-depth map", "deep opacity map", "exact reference", "exact at rest" };
const float REST_TIME = 0.25f;          // seconds without a change before the exact shadows are computed
const float FOV_Y = 50.0f * 3.14159265f / 180.0f;

// Values that the arrow keys change: left and right choose one, up and down change it while held.
enum Setting { SETTING_AMBIENT, SETTING_CONE, SETTING_BIAS, SETTING_SPLAT_BIAS, SETTING_LAYERS, SETTING_COUNT };

const char* HELP_TEXT =
    "W A S D, Q E: move (hold, Shift: faster)   left drag: orbit   right drag, wheel: zoom   R: reset the view\n"
    "1: mesh or splat model at the mouse   N: next model   2 3 4: point, spot, directional light at the mouse (one light: these change its type)\n"
    "Ctrl + click: select   Ctrl + left drag: move   Ctrl + right drag: rotate   Ctrl + wheel, Page Up/Down (hold): raise\n"
    "+ - (hold): size of the selected model, otherwise light intensity   C: color   Delete: remove   G: light shape\n"
    "left and right arrows: choose a setting (ambient, cone, biases, layer spacing)   up and down arrows (hold): change it\n"
    "M: shadows of the meshes on the splats on or off   T: shadows of the splats on the meshes on or off\n"
    "L: shadows of the splats on each other (off, iso-depth map, deep opacity map, exact reference, exact at rest)\n"
    "Tab: tile or quad renderer   V, Shift + V: next or previous view   O: peak or center   B: tight or 3 sigma bounds\n"
    "F1: keys   F2: screenshot   P: timings   F5: self-test   F6: reload shaders   F8: resolution   Esc: quit";

cy::Vec3f sceneCenter, sceneUp;         // estimated by the loader
float     sceneRadius, sceneExtent;
float     casterExtent;                 // splats farther than this from the center cast no shadows. In a courtyard they show the sky
cy::Vec3f target, axisA, axisB;         // orbit center, two horizontal axes perpendicular to sceneUp
float     yaw, pitch, distance;         // orbit angles in radians and distance from the target
float     startYaw = 0;                 // yaw of the start view

RenderOptions options;                  // renderer switches, set from the keys
int    fixedHeight = 0;                // 0 renders at the window size, otherwise 720, 1080 or 1440 lines at 16:9
int    windowWidth = 1280, windowHeight = 720;
int    mouseButton = -1, mouseX, mouseY, pressX, pressY;
bool   mouseOnObjects = false;          // Ctrl was held when the button went down, so the mouse acts on the objects
bool   mouseDragged = false;            // the mouse has moved since the button went down
cy::Vec3f grabOffset;                   // object position minus the grabbed point, so the object does not jump to the cursor
int    setting = SETTING_AMBIENT;       // the setting that the up and down arrows change
int    newModel = 0;                    // what key 1 adds: an index in MODELS, or after those an index in splatModels
bool   showHelp = false;
GLuint framePairs[2];                   // pairs sorted and pairs requested in the previous frame
double frameMs = 0;                     // smoothed time between frames
int    screenshotCount = 0;
bool   screenshotRequested = false;

// Puts the camera above the scene center, looking down at 30 degrees.
void resetCamera() {
    target = sceneCenter;
    yaw = startYaw;
    pitch = 30.0f * 3.14159265f / 180.0f;
    distance = 0.5f * sceneRadius;
}

// Direction from the orbit target to the camera.
cy::Vec3f orbitDirection() {
    return (axisA * std::cos(yaw) + axisB * std::sin(yaw)) * std::cos(pitch) + sceneUp * std::sin(pitch);
}

// Turns the start view of an enclosed scene to the side with the least splats between the camera and the target, so that the
// camera does not start inside a wall.
void findStartView(const SplatData& splats) {
    const int DIRECTIONS = 16;
    float least = 1e30f, best = 0;
    for (int k = 0; k < DIRECTIONS; k++) {
        yaw = 2 * PI * k / DIRECTIONS;
        cy::Vec3f direction = orbitDirection();
        float blocked = 0;
        for (int i = 0; i < environmentSplats; i++) {
            cy::Vec3f p = cy::Vec3f(&splats.positions[4 * i]) - target;
            float along = std::clamp(p % direction, 0.0f, distance);
            if ((p - direction * along).LengthSquared() < 0.01f * distance * distance) blocked += splats.positions[4 * i + 3];
        }
        if (blocked < least) { least = blocked; best = yaw; }
    }
    startYaw = yaw = best;
}

// Camera of the current frame.
Camera currentCamera() {
    cy::Vec3f position = target + orbitDirection() * distance;
    return perspectiveCamera(position, target, sceneUp, FOV_Y, screen.width, screen.height,
                             (position - sceneCenter).Length() + sceneExtent);
}

// The tile renderer is active when it is selected, and also for the debug views that only it can produce.
bool tilesActive() {
    return options.useTiles || options.debugView == VIEW_TILE_LOAD || options.debugView == VIEW_DEPTH;
}

// How the meshes shadow the splats, which depends on the renderer.
const char* meshShadowMode() {
    return !options.meshShadows ? "off" : tilesActive() ? "per splat and pixel (R2)" : "per splat (R0)";
}

// Sets the render size: the window size, or a fixed 16:9 size shown scaled in the window.
void applyResolution() {
    if (fixedHeight) resizeRenderer(fixedHeight * 16 / 9, fixedHeight);
    else resizeRenderer(std::max(windowWidth, 1), std::max(windowHeight, 1));
}

// Converts a window pixel (origin at the top left) to a position in the rendered image (origin at the bottom left).
cy::Vec2f windowToRender(int x, int y) {
    float scale = std::min((float)windowWidth / screen.width, (float)windowHeight / screen.height);
    return cy::Vec2f((x + 0.5f - 0.5f * (windowWidth - screen.width * scale)) / scale,
                     (windowHeight - y - 0.5f - 0.5f * (windowHeight - screen.height * scale)) / scale);
}

// Palette color of a new mesh. Models with their own colors start white, so that their colors show unchanged.
int defaultColor(int model) {
    return MODELS[model].materials ? 0 : PALETTE_SIZE - 1;
}

bool insideImage(cy::Vec2f p) {
    return p.x >= 0 && p.y >= 0 && p.x < screen.width && p.y < screen.height;
}

// Removes the rounding drift of a rotation matrix that has been multiplied many times.
cy::Matrix3f orthonormalize(const cy::Matrix3f& m) {
    cy::Vec3f x = m.Column(0).GetNormalized();
    cy::Vec3f z = (x ^ m.Column(1)).GetNormalized();
    return cy::Matrix3f(x, z ^ x, z);
}

// World-space camera ray through a position of the rendered image. A step of 1 along it adds 1 to the view depth.
cy::Vec3f cameraRay(const Camera& camera, cy::Vec2f p) {
    cy::Vec3f inView((p.x - 0.5f * screen.width) / camera.focal, (p.y - 0.5f * screen.height) / camera.focal, -1);
    return cy::Matrix3f(camera.view).GetTranspose() * inView;
}

// Intersects the camera ray through a window pixel with the horizontal plane through a point. Returns false on a miss.
bool horizontalHit(int x, int y, cy::Vec3f through, cy::Vec3f& hit) {
    Camera camera = currentCamera();
    cy::Vec3f ray = cameraRay(camera, windowToRender(x, y));
    float t = ((through - camera.position) % sceneUp) / (ray % sceneUp);
    if (!(t > 0 && t < sceneExtent)) return false;      // also false for a ray along the plane
    hit = camera.position + ray * t;
    return true;
}

// Index of the object whose splat model has a world point in its box, or -1. The bottom of the box is left out, because the
// surface that the model stands on is there.
int splatObjectAt(cy::Vec3f point) {
    for (int i = 0; i < (int)objects.size(); i++) {
        const SceneObject& object = objects[i];
        if (object.type != OBJECT_SPLATS) continue;
        cy::Vec3f p = object.rotation.GetTranspose() * (point - object.position) / object.size, half = splatModels[object.model].halfSize;
        if (std::abs(p.x) <= half.x && std::abs(p.y) <= half.y && p.z <= half.z && p.z >= -0.95f * half.z) return i;
    }
    return -1;
}

// Adds an object where the mouse points and selects it. A model stands on the visible surface and a light floats above it.
// Where there is no surface under the mouse, the object goes at the distance of the orbit center.
// The scene has one light and each splat model once. Adding a light again changes its type, adding a splat model moves it.
void addObject(ObjectType type, int x, int y) {
    int light = lightIndex();
    if (type != OBJECT_MESH && light >= 0) {
        objects[light].type = type;
        selected = light;
        return;
    }
    int splatModel = newModel - (int)MODELS.size();
    if (type == OBJECT_MESH && splatModel >= 0) type = OBJECT_SPLATS;

    Camera camera = currentCamera();
    cy::Vec2f p = windowToRender(x, y);
    if (!insideImage(p)) p = cy::Vec2f(0.5f * screen.width, 0.5f * screen.height);
    float depth = tilesActive() ? readPixel(screen.surfaceImage, int(p.x), int(p.y)).x : 0;
    cy::Vec3f point = camera.position + cameraRay(camera, p) * (depth > 0 ? depth : distance);

    int existing = type == OBJECT_SPLATS ? splatObjectIndex(splatModel) : -1;
    if (existing >= 0) {
        if (splatObjectAt(point) != existing)       // the mouse is not on the model itself
            objects[existing].position = point + sceneUp * (splatModels[splatModel].halfSize.z * objects[existing].size);
        selected = existing;
        return;
    }

    SceneObject object;
    cy::Vec3f right = cy::Matrix3f(camera.view).GetRow(0);     // right axis of the camera, which is horizontal
    object.type = type;
    object.rotation = cy::Matrix3f(right, sceneUp ^ right, sceneUp);    // local x to the right, local z up
    if (type == OBJECT_MESH) {
        object.size = 0.06f * distance;
        object.model = newModel;
        object.color = defaultColor(newModel);
        object.position = point + sceneUp * (shapeOf(object).base * object.size);
    } else if (type == OBJECT_SPLATS) {
        object.size = 0.06f * distance;
        object.model = splatModel;
        object.position = point + sceneUp * (splatModels[splatModel].halfSize.z * object.size);
    } else {
        ambient = 0.3f;                                         // dim the capture so that the new light shows
        object.size = 0.03f * distance;
        object.reach = 0.15f * distance;
        object.position = point + sceneUp * object.reach;
        if (type == OBJECT_DIRECTIONAL_LIGHT)                   // points down, tilted away from the camera
            object.rotation = cy::Matrix3f::Rotation(right, 0.7f) * object.rotation;
    }
    objects.push_back(object);
    selected = (int)objects.size() - 1;
}

// Switches to the next model that was loaded: the selected mesh to another mesh, or with no mesh selected, what key 1 adds.
// A selected mesh keeps its size and, when upright, the height of its lowest point. It gets the default color of the model.
void nextModel() {
    int meshes = (int)MODELS.size();
    if (selected < 0 || objects[selected].type != OBJECT_MESH) {
        do newModel = (newModel + 1) % (meshes + (int)splatModels.size()); while (newModel < meshes && modelShapes[newModel].count == 0);
        return;
    }
    SceneObject& object = objects[selected];
    int& model = object.model;
    int oldModel = model;
    float oldBase = modelShapes[model].base;
    do model = (model + 1) % meshes; while (modelShapes[model].count == 0);
    if (model == oldModel) return;
    object.position += sceneUp * ((modelShapes[model].base - oldBase) * object.size);
    object.color = defaultColor(model);
}

void removeSelected() {
    if (selected >= 0) objects.erase(objects.begin() + selected);
    selected = -1;
}

// Ctrl + click selects the object under the mouse. Clicking the selected object or empty space deselects.
// A splat model is found from the visible surface, which only the tile renderer gives.
void pickObject(int x, int y) {
    cy::Vec2f p = windowToRender(x, y);
    int hit = -1;
    if (insideImage(p)) {
        cy::Vec4f mesh = readPixel(screen.meshInfoImage, int(p.x), int(p.y));
        float depth = tilesActive() ? readPixel(screen.surfaceImage, int(p.x), int(p.y)).x : 0;
        Camera camera = currentCamera();
        if (depth > 0 && depth < mesh.x) hit = splatObjectAt(camera.position + cameraRay(camera, p) * depth);
        if (hit < 0) hit = int(mesh.y) - 1;
    }
    selected = hit == selected || hit >= (int)objects.size() ? -1 : hit;
}

// Changes the chosen setting by amount, the time the up arrow was held minus the time the down arrow was.
void changeSetting(float amount) {
    int light = lightIndex();
    if (setting == SETTING_AMBIENT) ambient = std::clamp(ambient + 0.5f * amount, 0.0f, 2.0f);
    if (setting == SETTING_CONE && light >= 0) objects[light].cone = std::clamp(objects[light].cone + 20 * amount, 4.0f, 80.0f);
    if (setting == SETTING_BIAS) options.shadowBias = std::clamp(options.shadowBias + 2 * amount, 0.0f, 8.0f);
    if (setting == SETTING_SPLAT_BIAS) options.splatBias = std::clamp(options.splatBias + 0.1f * amount, 0.0f, 0.5f);
    if (setting == SETTING_LAYERS) options.layerSpacing = std::clamp(options.layerSpacing + 0.1f * amount, 0.01f, 0.5f);
}

// Rounds the settings to the values shown, so that the ambient 1.00 turns relighting off and the maps match the text.
void roundSettings() {
    int light = lightIndex();
    if (light >= 0) objects[light].cone = std::round(objects[light].cone);
    ambient = std::round(ambient * 100) / 100;
    options.shadowBias = std::round(options.shadowBias * 10) / 10;
    options.splatBias = std::round(options.splatBias * 100) / 100;
    options.layerSpacing = std::round(options.layerSpacing * 100) / 100;
}

// True while the key is down and this window has the keyboard focus. Takes a Windows virtual key code.
bool keyDown(int key) {
    return GetFocus() != nullptr && (GetAsyncKeyState(key) & 0x8000) != 0;
}

// Applies the keys that act while held, over the time dt in seconds since the last frame. The camera moves one orbit
// distance per second. When the arrows are let go, the settings are rounded to the values shown.
void updateHeldKeys(float dt) {
    bool fast = keyDown(VK_SHIFT);
    cy::Vec3f forward = (axisA * std::cos(yaw) + axisB * std::sin(yaw)) * -1.0f;    // horizontal, away from the camera
    cy::Vec3f move = forward * float(keyDown('W') - keyDown('S')) + (forward ^ sceneUp) * float(keyDown('D') - keyDown('A')) +
                     sceneUp * float(keyDown('E') - keyDown('Q'));
    if (move.Length() > 0) target += move.GetNormalized() * (distance * (fast ? 4.0f : 1.0f) * dt);

    bool larger = keyDown(VK_OEM_PLUS) || keyDown(VK_ADD), smaller = keyDown(VK_OEM_MINUS) || keyDown(VK_SUBTRACT);
    int grow = int(larger) - int(smaller);      // doubles or halves in a second
    int chosen = selected >= 0 ? selected : lightIndex();
    if (grow != 0 && chosen >= 0) {
        SceneObject& object = objects[chosen];
        (isLight(object) ? object.intensity : object.size) *= std::exp2(grow * dt);
    }
    int raise = int(keyDown(VK_PRIOR)) - int(keyDown(VK_NEXT));
    if (raise != 0 && selected >= 0) objects[selected].position += sceneUp * (0.2f * distance * raise * dt);
    int change = int(keyDown(VK_UP)) - int(keyDown(VK_DOWN));
    if (change != 0) changeSetting(change * dt);
    else roundSettings();
}

// Prints the state of the renderer and the smoothed timings to the console.
void printTimings() {
    std::printf("\n%s renderer, %dx%d, %s bounds, shadows of the meshes on the splats %s, of the splats on the meshes %s, "
                "on each other %s\n",
                tilesActive() ? "tile" : "quad", screen.width, screen.height, options.tightBounds ? "tight" : "3 sigma",
                meshShadowMode(), options.splatShadows ? "on" : "off", METHOD_NAMES[options.splatMethod]);
    std::printf("%d splats, %u pairs, %.2f ms per frame (%.1f fps)\n", splatCount, framePairs[0], frameMs, 1000.0 / frameMs);
    for (int pass = 0; pass < PASS_COUNT; pass++) std::printf("  %-12s %6.2f ms\n", PASS_NAMES[pass], passMs[pass]);
    std::printf("buffers: %.0f MB\n", gpuBytes / 1048576.0);
    if (GLEW_NVX_gpu_memory_info) {
        GLint totalKb = 0, freeKb = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &totalKb);
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &freeKb);
        std::printf("GPU memory in use by all programs: %d of %d MB\n", (totalKb - freeKb) / 1024, totalKb / 1024);
    }
    if (options.debugView == VIEW_DIFFERENCE) {
        int largest;
        double mean;
        compareRenderers(screen, largest, mean);
        std::printf("difference between the renderers: largest %d, mean %.4f (of 255)\n", largest, mean);
    }
}

// Saves the rendered image, with its debug view and without the text, as a PNG file.
void saveScreenshot() {
    size_t rowBytes = (size_t)screen.width * 4;
    std::vector<unsigned char> pixels(rowBytes * screen.height), flipped(pixels.size());
    glGetTextureImage(finalImage, 0, GL_RGBA, GL_UNSIGNED_BYTE, (GLsizei)pixels.size(), pixels.data());
    for (int y = 0; y < screen.height; y++)
        std::memcpy(&flipped[y * rowBytes], &pixels[(screen.height - 1 - y) * rowBytes], rowBytes);
    char filename[64];
    std::snprintf(filename, sizeof(filename), "screenshot_%03d.png", screenshotCount++);
    lodepng::encode(filename, flipped, screen.width, screen.height);
    std::printf("saved %s\n", filename);
}

std::string modelName(const SceneObject& object) {
    return object.type == OBJECT_SPLATS ? splatModels[object.model].name : MODELS[object.model].name;
}

// Draws the edges of the box around the selected splat model over the window. The selected meshes have an outline instead.
void drawSelectionBox(const Camera& camera) {
    if (selected < 0 || objects[selected].type != OBJECT_SPLATS) return;
    const SceneObject& object = objects[selected];
    cy::Vec3f half = splatModels[object.model].halfSize;
    cy::Matrix4f toClip = camera.projection * camera.view * cy::Matrix4f(object.rotation * object.size, object.position);
    float scale = std::min((float)windowWidth / screen.width, (float)windowHeight / screen.height);
    int width = int(screen.width * scale), height = int(screen.height * scale);
    glViewport((windowWidth - width) / 2, (windowHeight - height) / 2, width, height);
    glUseProgram(0);
    glColor3f(1.0f, 0.85f, 0.1f);
    glBegin(GL_LINES);
    for (int a = 0; a < 8; a++)
        for (int axis = 0; axis < 3; axis++)
            if (!(a & (1 << axis)))
                for (int corner : { a, a | (1 << axis) }) {
                    cy::Vec4f p = toClip * cy::Vec4f(corner & 1 ? half.x : -half.x, corner & 2 ? half.y : -half.y, corner & 4 ? half.z : -half.z, 1);
                    glVertex4f(p.x, p.y, p.z, p.w);
                }
    glEnd();
    glViewport(0, 0, windowWidth, windowHeight);
}

// Draws the state, the timings and the settings in the top left corner of the window, and every key after F1.
void drawText() {
    int light = lightIndex();
    char selection[96] = "nothing", settings[SETTING_COUNT][32], text[2048];
    if (selected >= 0) {
        const SceneObject& object = objects[selected];
        if (isLight(object)) std::snprintf(selection, sizeof(selection), "%s, intensity %.2f", OBJECT_NAMES[object.type], object.intensity);
        else std::snprintf(selection, sizeof(selection), "%s, size %.2f", modelName(object).c_str(), object.size);
    }
    std::snprintf(settings[SETTING_AMBIENT], 32, "ambient %.2f", ambient);
    if (light >= 0) std::snprintf(settings[SETTING_CONE], 32, "spot cone %.0f", objects[light].cone);
    else std::snprintf(settings[SETTING_CONE], 32, "spot cone -");
    std::snprintf(settings[SETTING_BIAS], 32, "shadow bias %.1f", options.shadowBias);
    std::snprintf(settings[SETTING_SPLAT_BIAS], 32, "splat bias %.2f", options.splatBias);
    std::snprintf(settings[SETTING_LAYERS], 32, "layer spacing %.2f", options.layerSpacing);
    int meshes = (int)MODELS.size();
    std::string adds = newModel < meshes ? MODELS[newModel].name : splatModels[newModel - meshes].name + " (splats)";
    std::string settingLine;        // the chosen setting in brackets
    for (int i = 0; i < SETTING_COUNT; i++)
        settingLine += i == setting ? "[" + std::string(settings[i]) + "]   " : " " + std::string(settings[i]) + "    ";
    std::string timings;            // GPU time of each pass
    for (int pass = 0; pass < PASS_COUNT; pass++) {
        char entry[48];
        std::snprintf(entry, sizeof(entry), "%s%s %.2f", pass > 0 ? "   " : "", PASS_NAMES[pass], passMs[pass]);
        timings += entry;
    }
    std::snprintf(text, sizeof(text),
                  "%s renderer   %dx%d   %s bounds   view: %s   splats meet meshes at their %s\n"
                  "shadows of the meshes on the splats: %s   of the splats on the meshes: %s   of the splats on each other: %s\n"
                  "%d splats   %u pairs%s   %.1f ms per frame (%.0f fps)\n"
                  "%s ms\n"
                  "%d objects   selected: %s   key 1 adds: %s\n"
                  "settings: %s\n"
                  "%s",
                  tilesActive() ? "tile" : "quad", screen.width, screen.height, options.tightBounds ? "tight" : "3 sigma",
                  VIEW_NAMES[options.debugView], options.peakDepth ? "peak" : "center", meshShadowMode(),
                  options.splatShadows ? "on" : "off", METHOD_NAMES[options.splatMethod], splatCount, framePairs[0],
                  framePairs[1] > framePairs[0] ? " (more do not fit in memory)" : "", frameMs, 1000.0 / frameMs, timings.c_str(),
                  (int)objects.size(), selection, adds.c_str(), settingLine.c_str(), showHelp ? HELP_TEXT : "F1: keys");
    glUseProgram(0);
    for (int shadow = 1; shadow >= 0; shadow--) {      // black text one pixel off, then white text on top
        glColor3f(1.0f - shadow, 1.0f - shadow, 1.0f - shadow);
        glWindowPos2i(10 + shadow, windowHeight - 20 - shadow);
        glutBitmapString(GLUT_BITMAP_8_BY_13, (const unsigned char*)text);
    }
}

// True when the light, the splat models and the splat bias have not changed for REST_TIME. The time does not count while the
// mouse holds one of them. Call it every frame with a splat map, with the time of the frame in seconds.
bool sceneRests(float dt) {
    static unsigned lastVersion = ~0u;
    static float lastBias = 0, rest = 0;
    bool held = mouseOnObjects && mouseButton >= 0 && selected >= 0 && objects[selected].type != OBJECT_MESH;
    if (lastVersion != splatSceneVersion || lastBias != options.splatBias) rest = 0;
    else if (!held) rest += dt;
    lastVersion = splatSceneVersion;
    lastBias = options.splatBias;
    return rest >= REST_TIME;
}

// My display callback: renders a frame, presents it, draws the text and swaps the buffers.
void myDisplay() {
    static auto lastTime = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(now - lastTime).count();
    frameMs += 0.1 * (ms - frameMs);
    lastTime = now;
    float dt = float(std::min(ms, 100.0)) / 1000;      // seconds, capped so that a long pause does not make a jump
    updateHeldKeys(dt);

    // read the results of the previous frame and grow the sort buffers if its pairs did not fit
    updateTimers();
    if (frameIndex > 0) fitSortBuffers(framePairs);

    trackSceneChanges();
    uploadSplatModels();
    updateLightMaps(lightMaps, options, sceneCenter, casterExtent);
    if (options.debugView == VIEW_TRANSMITTANCE_ERROR && lightMaps.valid) updateReferenceMaps(options, sceneCenter, casterExtent);
    int light = lightIndex();
    bool splatMapUsed = options.splatMethod != SPLATS_OFF && light >= 0 && objects[light].type != OBJECT_POINT_LIGHT;
    Camera camera = currentCamera();
    RenderOptions shown = options;         // options of this frame: the active renderer and splat map, the selection, the depth scales
    bool resting = splatMapUsed && sceneRests(dt);
    if (options.splatMethod == SPLATS_AT_REST) {
        shown.splatMethod = resting ? SPLATS_REFERENCE : SPLATS_OPACITY;
        shown.splatsPerSplat = true;
    }
    if (splatMapUsed) updateSplatMap(shown, sceneCenter, sceneRadius, casterExtent);
    shown.useTiles = tilesActive();
    shown.meshShadows = options.meshShadows && lightMaps.valid;
    if (splatMapUsed) shown.splatDepthRange = splatMap.depthRange;
    else shown.splatMethod = SPLATS_OFF;
    shown.selectedId = selected + 1;
    shown.depthRange = 2 * distance;
    shown.lightDepthRange = lightMaps.casterDepths;
    uploadLights(options);
    renderMeshes(camera, screen, sceneUp, shown);
    if (shown.debugView == VIEW_DIFFERENCE) {     // the other renderer first, without timers
        RenderOptions other = shown;
        other.useTiles = !shown.useTiles;
        timingEnabled = false;
        renderSplats(camera, screen, other);
        timingEnabled = true;
    }
    renderSplats(camera, screen, shown);
    present(shown, windowWidth, windowHeight);
    if (screenshotRequested) saveScreenshot();
    screenshotRequested = false;
    drawSelectionBox(camera);
    drawText();
    glutSwapBuffers();
    frameIndex++;
}

void myIdle() {
    glutPostRedisplay();
}

void myReshape(int width, int height) {
    windowWidth = width;
    windowHeight = height;
    applyResolution();
}

// Keys that act once per press. The keys that act while held are applied every frame by updateHeldKeys.
// With Ctrl held, letters arrive as control codes (Ctrl + H as Backspace), so these are ignored.
void myKeyboard(unsigned char key, int x, int y) {
    if (key < 32 && (glutGetModifiers() & GLUT_ACTIVE_CTRL)) return;
    int chosen = selected >= 0 && objects[selected].type != OBJECT_SPLATS ? selected : lightIndex();   // what C colors
    switch (std::tolower(key)) {
        case 27: glutLeaveMainLoop(); break;
        case 'r': resetCamera(); break;
        case '1': case '2': case '3': case '4': addObject(ObjectType(key - '1'), x, y); break;
        case 'n': nextModel(); break;
        case 'c': if (chosen >= 0) objects[chosen].color = (objects[chosen].color + 1) % PALETTE_SIZE; break;
        case 127: case 8: removeSelected(); break;
        case 'g': showLightShapes = !showLightShapes; break;
        case 'm': options.meshShadows = !options.meshShadows; break;
        case 't': options.splatShadows = !options.splatShadows; break;
        case 'l': options.splatMethod = (options.splatMethod + 1) % SPLAT_METHODS; break;
        case 'o': options.peakDepth = !options.peakDepth; break;
        case 'v': options.debugView = (options.debugView + (key == 'V' ? VIEW_COUNT - 1 : 1)) % VIEW_COUNT; break;
        case '\t': options.useTiles = !options.useTiles; break;
        case 'b': options.tightBounds = !options.tightBounds; break;
        case 'p': printTimings(); break;
    }
}

// Special keys that act once per press: the tools on the function keys and the choice of a setting.
void mySpecialKeys(int key, int x, int y) {
    switch (key) {
        case GLUT_KEY_F1: showHelp = !showHelp; break;
        case GLUT_KEY_F2: screenshotRequested = true; break;
        case GLUT_KEY_F5: selfTest(); break;
        case GLUT_KEY_F6: std::printf(buildPrograms() ? "shaders reloaded\n" : "shader errors\n");
                          lightMaps.version = referenceMaps.version = ~0u; splatMap.version = ~0u; break;
        case GLUT_KEY_F8: fixedHeight = fixedHeight == 0 ? 720 : fixedHeight == 720 ? 1080 : fixedHeight == 1080 ? 1440 : 0;
                          applyResolution(); break;
        case GLUT_KEY_LEFT: setting = (setting + SETTING_COUNT - 1) % SETTING_COUNT; break;
        case GLUT_KEY_RIGHT: setting = (setting + 1) % SETTING_COUNT; break;
    }
}

// With Ctrl the mouse acts on the objects (click to select, drag to move or rotate). Without Ctrl it moves the camera.
void myMouse(int button, int state, int x, int y) {
    if (state == GLUT_DOWN) {
        mouseButton = button;
        mouseOnObjects = (glutGetModifiers() & GLUT_ACTIVE_CTRL) != 0;
        mouseDragged = false;
        pressX = x;
        pressY = y;
        cy::Vec3f hit;
        grabOffset.Zero();
        if (mouseOnObjects && selected >= 0 && horizontalHit(x, y, objects[selected].position, hit))
            grabOffset = objects[selected].position - hit;
    } else {
        if (mouseOnObjects && !mouseDragged && button == GLUT_LEFT_BUTTON) pickObject(x, y);
        mouseButton = -1;
    }
    mouseX = x;
    mouseY = y;
}

void myMotion(int x, int y) {
    float dx = float(x - mouseX), dy = float(y - mouseY);
    if (std::abs(x - pressX) + std::abs(y - pressY) > 3) mouseDragged = true;
    if (mouseOnObjects && selected >= 0 && mouseDragged) {
        SceneObject& object = objects[selected];
        cy::Vec3f hit;
        if (mouseButton == GLUT_LEFT_BUTTON && horizontalHit(x, y, object.position, hit)) object.position = hit + grabOffset;
        if (mouseButton == GLUT_RIGHT_BUTTON) {     // around the up axis and around the right axis of the camera
            cy::Vec3f right = cy::Matrix3f(currentCamera().view).GetRow(0);
            object.rotation = orthonormalize(cy::Matrix3f::Rotation(sceneUp, 0.01f * dx) * cy::Matrix3f::Rotation(right, 0.01f * dy) *
                                             object.rotation);
        }
    }
    if (!mouseOnObjects && mouseButton == GLUT_LEFT_BUTTON) {
        yaw -= 0.005f * dx;
        pitch = std::clamp(pitch + 0.005f * dy, -1.5f, 1.5f);
    }
    if (!mouseOnObjects && mouseButton == GLUT_RIGHT_BUTTON) distance *= std::exp(0.005f * dy);
    mouseX = x;
    mouseY = y;
}

// The wheel zooms. With Ctrl it raises or lowers the selected object.
void myMouseWheel(int wheel, int direction, int x, int y) {
    if ((glutGetModifiers() & GLUT_ACTIVE_CTRL) && selected >= 0) objects[selected].position += sceneUp * (0.02f * distance * direction);
    else distance *= std::exp(-0.1f * direction);
}

// Prints the OpenGL errors.
void GLAPIENTRY myDebugMessage(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message,
                               const void* user) {
    if (type == GL_DEBUG_TYPE_ERROR) std::cerr << "OpenGL error: " << message << std::endl;
}

// Name of a splat model: its file name, or its folder when the file is called scene.ply, as in the downloads of superspl.at.
// std::filesystem would throw on a path with accents.
std::string splatModelName(std::string file) {
    file = file.substr(0, file.rfind(".ply"));
    size_t slash = file.find_last_of("/\\");
    if (slash != std::string::npos && file.substr(slash) == file.substr(slash, 1) + "scene") {
        file = file.substr(0, slash);
        slash = file.find_last_of("/\\");
    }
    return slash == std::string::npos ? file : file.substr(slash + 1);
}

int main(int argc, char** argv) {
    // Load the environment and the splat models, from the command line or the default paths, and initialize the camera.
    const char* modelFile = argc > 1 ? argv[1] : "../models/garden.ply";
    std::printf("Loading %s\n", modelFile);
    SplatData splats;
    if (!loadPly(modelFile, splats)) return 1;
    estimateFrame(splats);
    for (const EnvironmentUp& e : ENVIRONMENT_UPS) if (splatModelName(modelFile) == e.name) splats.up = e.up.GetNormalized();
    environmentSplats = splats.count;
    environmentMip = splats.mip;
    if (argc < 2) for (const SplatFile& model : SPLAT_FILES) addSplatModel(splats, model.name, model.file);
    for (int i = 2; i < argc; i++) addSplatModel(splats, splatModelName(argv[i]), argv[i]);
    sceneCenter = splats.center;
    sceneUp = splats.up;
    sceneRadius = splats.radius;
    sceneExtent = splats.extent;
    casterExtent = splats.flat ? sceneExtent : std::min(sceneExtent, 2 * sceneRadius);
    axisA = (sceneUp ^ (std::abs(sceneUp.x) < 0.9f ? cy::Vec3f(1, 0, 0) : cy::Vec3f(0, 1, 0))).GetNormalized();
    axisB = sceneUp ^ axisA;
    resetCamera();
    if (!splats.flat) findStartView(splats);

    // Initialize OpenGL, create the window and the renderer, and enter the main loop.
    glutInit(&argc, argv);
    glutInitContextVersion(4, 6);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);     // the text is drawn with fixed-function OpenGL
    glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE);
    glutInitWindowSize(windowWidth, windowHeight);
    glutCreateWindow("Final project");
    if (glewInit() != GLEW_OK) { std::cerr << "GLEW failed" << std::endl; return 1; }
    std::printf("%s, OpenGL %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    glEnable(GL_DEBUG_OUTPUT);
    glDebugMessageCallback(myDebugMessage, nullptr);
    if (WGLEW_EXT_swap_control) wglSwapIntervalEXT(0);      // no vsync: the frame time shows the real cost
    glutIgnoreKeyRepeat(1);

    if (!initRenderer(splats)) return 1;
    initLightMaps();
    options.splatMethod = SPLATS_AT_REST;
    splats = SplatData();                                   // the model now lives on the GPU
    applyResolution();
    std::printf("%d splats, %.0f MB of buffers\n", splatCount, gpuBytes / 1048576.0);
    std::printf("%s\n", HELP_TEXT);

    //Register GLUT callbacks
    glutDisplayFunc(myDisplay);
    glutIdleFunc(myIdle);
    glutReshapeFunc(myReshape);
    glutKeyboardFunc(myKeyboard);
    glutSpecialFunc(mySpecialKeys);
    glutMouseFunc(myMouse);
    glutMotionFunc(myMotion);
    glutMouseWheelFunc(myMouseWheel);
    glutMainLoop();                 //Enter the main loop
    return 0;
}
