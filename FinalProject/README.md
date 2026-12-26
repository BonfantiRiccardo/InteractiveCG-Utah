# Steps 1 to 4: 3DGS renderer in OpenGL with meshes, lights and shadows

Renders a 3D Gaussian Splatting model (a `.ply` file written by the official 3DGS code) with OpenGL 4.6. There are two renderers, which share the projection of the splats and a GPU radix sort:
- the **tile renderer**, written in compute shaders, which follows the 3DGS rasterizer;
- the **quad renderer**, which rasterizes one blended quad per splat and serves as a reference.

Step 2 adds meshes (teapots) and a light, which can be a point, spot or directional light. The meshes are composited with the splats in every pixel, and the light relights both the splats and the meshes. Step 3 adds shadows. So far, under a spot or directional light, the meshes shadow themselves, each other and the splats, and the splats shadow the meshes. Step 4 lets the splats shadow each other (L key). Captured objects can also stand in the scene as splat models, which move like the meshes. A mesh can be the teapot or one of five textured Star Wars models.

## Pictures

Each model on the table of the garden scene, under a spot light from the right at 40 degrees above the table, with both kinds of shadows. The light shape is hidden and the ambient scale is 0.25.

| Teapot | BB-8 | R2-D2 |
|---|---|---|
| ![Teapot](images/model_teapot.png) | ![BB-8](images/model_bb-8.png) | ![R2-D2](images/model_r2-d2.png) |

| Grogu | TIE fighter | Millennium Falcon |
|---|---|---|
| ![Grogu](images/model_grogu.png) | ![TIE fighter](images/model_tie_fighter.png) | ![Millennium Falcon](images/model_millennium_falcon.png) |

Grogu beside the vase, under a spot light from the left at 42 degrees above the table. The first image is the capture, without the light. The second has the light with M and T off, so only the mesh shadows itself. The third has both kinds of shadows: the dried flowers shadow Grogu, and Grogu shadows the table.

| Capture | Relit | Shadows |
|---|---|---|
| ![Capture](images/grogu_capture.png) | ![Relit without shadows](images/grogu_relit.png) | ![Relit with shadows](images/grogu_shadows.png) |

The same scene seen from closer, and three of its debug views. The shadow mask also shows the shadow of Grogu on the paving under the table, because these pictures were taken before step 4, without shadows of the splats on each other. The two light maps show Grogu as seen from the light: its depth, from blue (near) to red (far), and the transmittance of the splats in front of it, where the round parts of the dried flowers leave round soft shadows.

| Close-up | Shadow mask |
|---|---|
| ![Close-up of the flower shadows on Grogu](images/closeup_flowers.png) | ![Shadow mask](images/grogu_mask.png) |

| Depth of the meshes from the light | Transmittance of the splats |
|---|---|
| ![Light depth map](images/grogu_light_depth.png) | ![Transmittance map](images/grogu_transmittance.png) |

## Build and run

From the `src` folder, with the same libraries as the other projects:
```
g++ -std=c++17 -O2 -isystem ../../cyCodeBase -isystem ../../lodepng main.cpp -o main.exe -L../../lodepng -llodepng -lfreeglut -lglew32 -lopengl32 -lglu32
main.exe [environment.ply [object.ply ...]]
```
The first `.ply` is the environment, which stays in place. The others are splat models, up to 8, which key 1 places like the meshes. Without arguments the program loads `models/garden.ply` and the three splat models of `SPLAT_FILES` in `scene.h`: a flower vase, a LEGO bonsai and a wolf. The files must be uncompressed 3DGS `.ply` files. The editor of superspl.at writes them with "Compress PLY" off and "Classic 3DGS Layout" on. `main.cpp` includes the other headers, so it is the only file to compile. The repository holds only the teapot and the shape of the spot light. The other models go in `models/` (sources under [Models](#models)), and a model that does not load is left out.

## Controls

The mouse moves the camera, and with Ctrl it acts on the objects. F1 lists every key on screen.

| Input | Camera |
|---|---|
| W A S D, Q E | Move forward, left, back, right, down, up while held. Hold Shift to move 4 times faster |
| Left drag, right drag or wheel | Orbit, zoom |
| R | Reset the view |

| Input | Objects |
|---|---|
| 1 | Add a mesh or a splat model where the mouse points. It stands on the surface under the mouse and gets selected. The text shows which one. Each splat model can be in the scene once, so adding it again moves it |
| N | Next model: of the selected mesh, or, with no mesh selected, of what 1 adds, first the meshes and then the splat models. A selected mesh keeps its size and, when upright, the height of its lowest point, and gets the default color of the model |
| 2, 3, 4 | Add a point, spot or directional light where the mouse points. The scene has one light, so with a light already there these keys change its type and keep its place and direction |
| Ctrl + click | Select the object under the mouse. On the selected object, or on no object, deselect. A selected splat model shows its box. Clicking on splat models needs the tile renderer |
| Ctrl + left drag | Move the selected object horizontally |
| Ctrl + right drag | Rotate it around the up axis (horizontal motion) and around the camera's right axis (vertical motion). This aims a spot or directional light |
| Ctrl + wheel, Page Up and Page Down (held) | Raise or lower it |
| + and - (held) | Make the selected mesh or splat model larger or smaller, or, with none selected, the light brighter or dimmer |
| C | Next color of the selected mesh, or otherwise of the light. A model with its own materials starts white, and the color tints it |
| Delete, Backspace | Remove the selected object |
| G | Hide or show the shape of the light |

| Input | Settings and views |
|---|---|
| Left and right arrows | Choose a setting: ambient (the light of the capture, set to 0.3 when a light is added), spot cone, shadow bias (in texels of the light map, 0 to 8, default 2), splat bias (for L, in world units, 0 to 0.5, default 0.1) or layer spacing (for the deep opacity map, in world units, 0.01 to 0.5, default 0.05) |
| Up and down arrows (held) | Change the chosen setting. When the arrows are let go, it is rounded to the value shown |
| M | Shadows of the meshes on the splats, on (the default) or off. The tile renderer shadows each splat in each pixel (R2), the quad renderer each splat as a whole (R0) |
| T | Shadows of the splats on the meshes, on (the default) or off |
| L | Shadows of the splats on each other: exact at rest (the default), off, iso-depth map, deep opacity map or exact reference |
| O | Compare the splats with the meshes at their peak along each ray, or at their center |
| V, Shift + V | Next or previous view: image, splats per tile, difference between the two renderers, normals, flatness, light without the captured colors, surface depth, shadow mask, and three views of the light maps: the depth of the meshes, the transmittance of the splats, and its difference from an 8192x8192 translucent map. The last two views show the splat map of L: the depth where the splats begin to block the light, and the transmittance of all splats. The views of the splats per tile and of the surface depth always use the tile renderer |
| Tab | Switch between the tile and the quad renderer |
| B | Bounding box of a splat: tight (where alpha is at least 1/255) or the 3 sigma square of 3DGS |

| Input | Tools |
|---|---|
| F1 | Show or hide every key on screen |
| F2 | Save a screenshot |
| P | Print the timings (and, in the difference view, the largest difference) |
| F5 | Test the GPU prefix sum and sort against the CPU |
| F6 | Reload the shaders |
| F8 | Next render size: the window, 720p, 1080p, 1440p (scaled to the window) |
| Esc | Quit |

New objects use the surface depth of the tile renderer. With the quad renderer, they appear at the distance of the orbit center.

## Files

| File in `src` | Content |
|---|---|
| `main.cpp` | Window, camera, mouse and keys, text |
| `splat_loader.h` | Reads the `.ply`, converts the splats to the GPU layout, estimates the scene center and up direction and whether the scene is flat |
| `scene.h` | Objects (meshes, splat models and the light), the places of the splat models, the list of models and the loading of their OBJ files, the shapes of the lights, the light data for the shaders |
| `renderer.h` | GPU buffers, textures of the models, shader programs, cameras and render targets, the passes of a frame, the self-test |
| `stb_image.h` | Image loader by Sean Barrett, for the textures of the models. Only its JPEG and PNG decoders are compiled |
| `shadows.h` | The light maps: the camera of the light, the depth pass of the meshes, the transmittance pass of the splats, the upload of the light and the matrix of the maps, the 8192x8192 reference of the error view, and the splat map |
| `shaders/common.glsl` | Constants, binding points and the storage buffers, included by every shader except `present.vert`. The driver allows 16 storage blocks per shader, so the buffers come in groups, and a shader defines the groups it uses (`USE_RECORDS`, ...) before the include |
| `shaders/lighting.glsl` | The light of the scene, its falloff and the matrices of the light map and the splat map, included by the shaders that relight, shadow or show the light maps |
| `shaders/shadow.glsl` | The lookups in the light maps and the splat map, included by `mesh.frag`, `preprocess.comp` and `tile_render.comp` |

## A frame

A *pair* is a (key, value) entry of the sort: the value is a splat index, the key holds a tile index above a depth code. The tile renderer needs one pair for each tile a splat touches, the quad renderer one pair for each visible splat.

| Pass | Shader | Work |
|---|---|---|
| light depth | `mesh.vert`, `depth.frag` | Depth of the meshes seen from a spot or directional light, only in a frame where an object or a shadow setting has changed |
| light splats | the passes up to duplicate, then `translucent.vert` and `translucent.frag` | Projects the splats from the light with the Mip filter, one pair per visible splat, and draws them as quads in front of the meshes into the transmittance map, only in the frames where the light depth pass runs |
| splat map | the passes up to render, with `tile_render.comp`, or the passes up to duplicate, then `translucent.vert` and `opacity.frag` | With L on, renders the splats of the scene from the light into the iso-depth map or the deep opacity map, only in the frames where the light, a splat model, the method or a setting of the method has changed. For the exact reference, `reference.comp` follows the passes up to ranges |
| meshes | `mesh.vert`, `mesh.frag` | Draws the objects into three images: shaded color, view depth and object id |
| preprocess | `preprocess.comp` | Moves the splats of the splat models to their places, projects each splat (mean, conic, bounding box, color from SH), relights it with the shadows that have one value per splat (R0, the quad renderer, the exact reference and exact at rest), or keeps the light's share of its color apart (R2, tile renderer), and counts its pairs |
| scan | `scan_reduce.comp`, `scan_down.comp`, `setup.comp` | Prefix sum of the counts: where the pairs of each splat go, and their total; the total sets the size of the later passes |
| duplicate | `duplicate.comp` | Writes the pairs |
| sort | `sort_histogram.comp`, `sort_scatter.comp` | Radix sort of the pairs by key: 4 passes of 8 bits |
| ranges | `tile_ranges.comp` | First and last pair of each tile (tile renderer only) |
| render | `tile_render.comp`, or `quad.vert` and `quad.frag` | Blends the splats over the mesh image: per tile, front to back, with early termination; or as quads, back to front. Splats behind a mesh are skipped. The tile renderer also applies the shadows of M and L (R2) |
| | `present.vert`, `present.frag` | Debug view (the light map views replace the image) and outline of the selected object, then copy to the window |

The CPU never sorts. It reads back only the timers and the pair count of the previous frame, for the text and to grow the sort buffers when the pairs did not fit. A rebuild of the iso-depth map or the exact reference reads its own pair count at once. A click or a new object also reads one pixel: the object id, or the surface depth.

With M and L off, the two renderers give the same image with tight bounds, up to rounding (1 or 2 levels of 255). A few pixels differ by up to 5 levels, because the tile renderer, like 3DGS, drops the splat that would bring the transmittance below 0.0001. Without objects and with an ambient scale of 1, the image is identical to that of step 1.

## Meshes and lights

**Models.** `MODELS` in `scene.h` lists the OBJ files that a mesh can use. Each entry gives a turn from the axes of the file to z up with the front toward the camera, whether to use the materials of the file, and the materials to leave out. Most files have y up; Grogu lies on its side, with its head toward -x. BB-8 leaves out the floor, shadow and smoke decals of the scene it was made for. cyTriMesh groups the faces by material, and each kept material becomes one part of the shape, drawn with its diffuse color (`Kd`) and texture (`map_Kd`) times the palette color of the mesh. The other maps of the files (normal, metalness, emission) are not used. A shape is centered on the bounding box of its kept faces and scaled so that its largest side is 2, and a new mesh stands with its lowest point on the surface. The textures are loaded with stb_image as sRGB, with mipmaps and 8x anisotropic filtering. A texture larger than 4096 texels on a side is halved until it fits: Grogu's is 8192x8192. All models load at startup, which takes about 2 s for the OBJ files and 0.9 s for the images. They add 43 MB to the vertex buffer and 213 MB of textures.

**Splat models.** The splats of the splat models follow those of the environment in the same buffers, so all shadows, the sort and both renderers treat them alike. `preprocess.comp` moves each model with one matrix: the mean, the covariance and the normal go to world space, and the view direction goes to the space of the model, so that the spherical harmonics turn with it. A model trained with the Mip filter looks the same as an object and as the environment, within 4 of 255 levels, also when the object and the camera turn together. The files have -y up. `fitSplatModel` finds the box of a model from its splats, weighted by opacity and size, without the outer 0.2% on each side. A new model stands with the bottom of its box on the surface, and a click selects the model whose box holds the visible surface under the mouse.

A model is usually seen much smaller than it was captured. The 0.3 pixel dilation of 3DGS then makes its fine bright splats too wide and the model too pale, so the splat models always use the Mip filter (below). Files that were trained with this filter, which superspl.at marks with `SplatRenderMode: mip`, use it as the environment too.

**Enclosed scenes.** The up direction is estimated as the direction in which the scene spreads least, which works for open scenes such as the garden. In a courtyard the walls spread the splats upward. When the variance along the estimated direction is more than a quarter of the variance across it (0.08 in the garden, 0.59 in the courtyard), the program uses -y as up, and it turns the start view to the side with the fewest splats in front of the camera (`findStartView`).

**Compositing.** The mesh pass stores the view depth of the meshes in every pixel. A splat is blended in a pixel only if it is in front of the mesh there. Its depth is either that of its center or, by default, the depth at which it peaks along the ray of the pixel. With the EWA approximation that depth changes linearly across the splat: `depth + slope . (pixel - mean)`, where the slope comes from the covariance between the pixel position and the depth. The peak counts as at most 5% of the depth away from the center (`PEAK_RANGE`). This changes fewer than 0.1% of the visible splats, and it lets a pixel stop behind a mesh as soon as a splat's center lies 5% beyond it, because the list is sorted by depth. The tile renderer also writes the surface depth, the depth where the transmittance falls below 0.5 (`ISO_T`), which places new objects.

**Other views.** A `RenderTarget` holds the images and tile ranges of one view, and a `Camera` can be perspective or orthographic. The screen is one target, and the splat map of L is another. `projectSplats` runs the passes up to duplicate for any camera and size; the light maps use it from the light with `computeColor` off and `mipFilter` on, since they need only the footprints and depths of the splats.

**Relighting.** The captured color `c` of a splat is taken as albedo times the light of the sky. The ambient scale `a` dims that light, and the light of the scene adds its own:

`c' = srgb(lin(c) (a + k t L max(0, n . l)))`

- `k` and `t` are the intensity and the tint of the light. An intensity of 1 gives as much light as the sky of the capture.
- `L` is the falloff: 1 for a directional light, and `(reach / d)^2` for a point or spot light at distance `d`. The reach is the height at which the light was created. A spot light also fades toward the edge of its cone.
- `n` is the shortest axis of the Gaussian, turned toward the camera, and `l` is the direction toward the light.
- `lin` and `srgb` convert between the display colors of the capture and linear light.

The meshes use Blinn-Phong shading with the same light, and a sky term scaled by `a` that is brighter from above.

**Light map.** A spot or directional light gets a light map: a 2048x2048 image of the depth of the meshes seen from the light (`shadows.h`). The camera of the light is fitted to the meshes: the depth map holds their shadows, and the transmittance map holds the shadows that fall on them. A spot light takes the narrower of two cones: its own cone widened by one degree, which holds every lit point, or the bounding sphere of the meshes seen from the light, widened by 1%, which holds every point that a mesh can shadow. A directional light sees that sphere along its direction, and its depth range also reaches the scene bounds toward the light, so that every splat between the light and the meshes can shadow them. The stencil of the depth map marks the texels with a mesh. The maps are rebuilt only in a frame where an object has moved or changed shape, or a setting that they depend on has changed: T, and while it is on, O and the bias. Color and intensity changes do not rebuild them. The depth pass takes 0.02 to 0.06 ms with two teapots, and P and the on-screen text show the time of the last rebuild. Point lights cast no shadows yet.

**Meshes on meshes.** The mesh shader compares the depth of each point with the map through hardware PCF (`sampler2DShadow` with linear filtering, which filters the comparison over 2x2 texels) and scales the light of the scene by the result. A point beyond the far plane is compared at the far plane, since it lies behind every mesh, and a point outside the map is lit. The cost is not measurable at 1080p.

**Bias.** Two offsets keep a surface from shadowing itself. The depth pass pushes each triangle away from the light by four times its depth slope (`glPolygonOffset(4, 4)`), which covers sloped surfaces. Before the lookup, a point moves toward the light by `shadowBias` texels of the map at that point (2 by default), which covers surfaces that face the light, such as the top of the knob, where many thin triangles meet. A texel at a point spans w / focal world units, where w is the depth of the point from a spot light, or 1 for a directional light. The second offset is in texels because a constant depth offset does not scale. For a spot light, whose near plane is at 1% of the far plane, a unit of depth grows with the square of the distance in world space: `glPolygonOffset(4, 1024)` removed 72% of a teapot's self-shadow for a spot light 12 units away. With the texel offset, the bias follows the resolution of the map: about 2 mm near the teapots of the test views, and 11 mm for a spot light 12 units away, where a texel is already 6 mm wide. In six test setups (spot and directional lights, small teapots, spot lights 6 and 12 units away), at most one isolated dark pixel per view remains on a smooth surface, darker by less than 10 of 255. The shadows keep their area for lights near the teapots and lose 7 to 11% for the distant spot lights.

**Meshes on splats.** The same light map shadows the splats. Its lookup gives the visibility V of a point, 0 in shadow and 1 outside. M turns these shadows on or off, and the renderer decides where the splats are looked up:
- **R2, per splat and pixel (tile renderer):** the preprocess keeps the light's share of each splat color, `d' = c' - srgb(lin(c) a)`. Inside the loop, every lit splat is shadowed at the point where it peaks along the ray of the pixel, and blends `c' - (1 - V) d'`. Splats at different depths in one pixel get different visibilities.
- **R0, per splat (quad renderer):** the preprocess looks up V at the mean of the splat and scales its light, so the whole splat has one visibility. A large splat whose mean lies in the shadow of a teapot is darkened whole, which leaves a dark halo around the outline of the teapot as seen from the light.

R2 changes the colors in display space: a pixel at V = 0.5 is halfway between its lit and unlit colors. R0 scales the light itself, so at the edge of a shadow it is a little lighter. With the shadows on, the difference view therefore also shows the difference between R2 and R0.

A third placement, R1, looked up V once per pixel, at the depth where the transmittance falls below a threshold, and darkened the blended `d'` of the pixel. It was measured against R2 with the shadow of a teapot on the paving, the grass and a bush, and removed. It was the noisiest of the three, and it departed most from R2 on fuzzy receivers, where one pixel mixes splats at different depths: on the grass, 20% of the shadow pixels differ from R2 by more than 10 levels, against 1% for R0.

The share `d'` is stored in the record of each splat as three half floats, in the two floats that the depth slope left free. A fifth vector in the record was tried first: the wider record made every frame about 1.7 ms slower at 1080p, also with the shadows off. A separate buffer for `d'` cost 0.4 ms more than the half floats. The lookup of R2 inside the loop made the loop 0.8 ms slower even when it did not run, so the tile renderer is compiled once for each combination of M and the two maps of L. Without a map for them, the version without the shadow code runs. At 1080p, R0 costs nothing measurable. R2 costs 1.4 ms per frame with a spot light beside a teapot on the table, and 4.7 ms with the spot light behind the vase, which lights most of the image. The cost is in the render pass, since the lookup runs for every lit splat in every pixel.

**Splats on meshes.** A second map, the transmittance, holds the fraction of the light that the splats let through to the mesh surface nearest to the light (T key). When the maps are rebuilt, the preprocess runs from the light with footprints only and one pair per visible splat, then the scan and duplicate passes write the list of those splats. There is no sort. Each splat in the list is drawn as a quad over its bounding box in the map, at the depth of its peak (or center, with O) seen from the light. The depth is computed at the corners of the quad and interpolated: exactly for a directional light, closely for a spot light. It is pushed away from the light by the bias, which keeps splats that touch a surface facing the light from shadowing it. On surfaces turned more than about 27 degrees from the light, the slope offset of the depth pass is larger than that bias, so such splats can still shadow them; there the light arrives at a grazing angle and is weak anyway. The stencil and depth tests keep only the fragments over a mesh and in front of it, so the texels without a mesh keep 1. The blending multiplies the texel by `1 - alpha` of each splat, so the map holds the product over the splats in front of the mesh, in any order: a translucent shadow map.

The mesh shader scales its light by the depth test times the transmittance, read with bilinear filtering. Since the texels without a mesh hold 1, the filter can only lighten the edge of a mesh as seen from the light, never darken it.

In tests with a teapot behind the vase and its dried flowers, the texels without a mesh stay exactly 1, the splat pixels of the image do not change, and only the teapot gets darker.

**Mip filter.** The 3DGS rasterizer adds 0.3 pixel² to the variance of every projected splat and keeps its peak opacity. A texel of the light map is often larger in world units than a pixel of the camera, so in the map this dilation makes thin splats, such as the stems of the dried flowers, cover too much, and the map too dark around them. The light pass therefore scales the opacity of each splat by `sqrt(det(S) / det(S + 0.3 I))`, where S is its 2D covariance before the dilation. The dilated splat then keeps the integral of the original one, as with the 2D filter of Mip-Splatting. The camera keeps the dilation of 3DGS, since the capture was trained with it. With a directional light through the dried flowers, the filter cut the mean error over the teapot, against an 8192x8192 map without the filter, from 0.020 to 0.009 (from 0.14 to 0.06 near shadow edges). With solid occluders it changes almost nothing.

**Splats on splats.** With L on, the splats also shadow each other. They are drawn from the light into a 1024x1024 splat map, without colors or meshes and with the Mip filter. L switches between two kinds of map, an exact reference, and a combination of them. The lookups in the maps take place where those of the mesh shadows do, per splat and pixel (R2) in the tile renderer and per splat (R0) in the quad renderer, and the two visibilities are multiplied. With exact at rest, both renderers use one value per splat. The meshes keep the transmittance map of T.

- **Iso-depth map:** treats the capture as a surface. The tile renderer keeps the depth where the transmittance falls below 0.5 (`ISO_T`), and a splat behind that depth is in shadow. The depths are linear view depths, compared in the shader at the 4 nearest texels and filtered (`textureGather`).
- **Deep opacity map:** treats the capture as a volume, with the method that Yuksel and Keyser developed for hair. The splats are drawn as quads in two passes, without a sort. The first pass finds the depth where the splats begin in each texel. The second adds the optical depth `-ln(1 - alpha)` of each splat to its layer and to all layers behind it. There are 8 layers in two RGBA16F images. Layer k is k times as large as the first one, whose size is the layer spacing, so with the default they cover 1.8 units. The transmittance at a splat is `exp(-sum)`, with the sum interpolated inside the layer, computed in the 4 nearest texels and then filtered. A splat behind the last layer uses the value of the last layer, as in the paper.
- **Exact reference:** for the comparison of the two maps. The splats are sorted into the tiles of a 4096x4096 view from the light. `reference.comp` then walks the list of one tile for each splat and multiplies `1 - alpha` of all splats in front of its mean, without the splat itself. The result is one value per splat, which scales the light on the splat in both renderers. It uses the splat bias, as the maps do. The splats are computed in steps of 65536, because Windows resets the GPU when one piece of work takes longer than two seconds. For 500 random splats and two lights, the values agree with products over all splats on the CPU within 0.0001. A splat model packs up to a million splats into a small space, which would fill a few tiles of the view with very long lists: with the three models, the reference took 7 to 9 s with a directional light. So the view of the scene leaves the models out, and each model gets a closer 4096x4096 view of its own. That view computes the splats of the model, with a bias scaled by its size (the maps do not scale it), and again those of the environment that it contains, which are all that the model can shadow. This takes 1.2 s. Against products along rays in world space, the values are within 0.008 on average, for splats of the models and of the ground behind them.
- **Exact at rest (the default):** the deep opacity map while the light or a splat model moves, and the exact reference once they and the splat bias have not changed for 0.25 s (`sceneRests` in `main.cpp`). The time does not count while the mouse holds one of them. While something moves, the tile renderer looks the map up once per splat (R0), so the lookups cost little and only the rebuild of the map remains. When it stops, the program pauses for the computation of the reference.

In the paper, the layers start at the first strand of hair. A capture also contains faint splats that float above the surfaces. If those start the layers, the surfaces lie behind the last layer and turn dark: with a sun at 45 degrees, only 2% of the light reached the grass on the far side of the table, against 40% with the iso-depth map. The layers therefore start at the first splat with an alpha of at least 0.1 in that texel, which gives 36%. With a limit of 0.5, light leaks through the table top. Against the exact reference, limits from 0.02 to 0.3 and spacings from 0.025 to 0.2 units were compared under three lights. The limit of 0.1 with a spacing of 0.05 has the smallest mean error, or one within 0.002 of it, for all three. Texels without such a splat have no layers, and the splats there stay lit. With the lights tested, at most 0.2% of the visible pixels lie on such a texel where the fainter splats block more than 10% of the light.

A spot light sees its cone, widened by one degree. A directional light sees the middle of the scene, a square around the 80% of the splats nearest to the center, with a depth range that covers the whole scene. The splats outside the map stay lit. In an enclosed scene, the splats toward a directional light that are farther than twice that radius cast no shadows, because they show the captured sky. The map is rebuilt only when the light or a splat model moves or turns, or when the type of the light, its cone, the method, the layer spacing (deep opacity map) or the splat bias (exact reference) changes. A rebuild of the iso-depth map takes 11 to 12 ms with a directional light and 7 ms with a spot light, and one of the deep opacity map 8 to 12 ms. If the pairs of the light view do not fit in the sort buffers, the buffers grow and the map is rendered again.

**Splat bias.** A surface in the capture is a layer of overlapping splats, and those at the back would be in the shadow of those in front. Before a lookup in either map, a point therefore moves toward the light by a fixed distance. Seen from a spot light over the table, the transmittance falls from 0.9 to 0.1 within 0.08 units (median). For directional lights over the whole garden, the median is 0.3 to 0.9 units, since most of it is vegetation. Without the bias, 38% of the light on the sunny table top is lost to false shadows with the iso-depth map. With 0.06 units it is 4%, with 0.12 units 1%, and on the grass 13% and 5%. The default is 0.1. The shadow of the table on the paving is the same at every bias up to 0.24.

**Cost.** Frame times in ms at 1080p, with a teapot on the table. The lookups per splat and pixel are expensive, those per splat are not. The exact values are stored, so they cost nothing while the light rests. In the last three columns the light turns in every frame, which also rebuilds the maps of the teapot.

| Tile renderer | Sun | Spot over the table | Spot behind the vase | Sun, turning | Spot, turning | Vase, turning |
|---|---|---|---|---|---|---|
| M and L off | 16.2 | 16.1 | 16.4 | | | |
| M | 20.2 | 19.2 | 18.0 | 23.7 | 22.5 | 22.5 |
| M, iso-depth map | 25.3 | 22.1 | 19.5 | 38.5 | 31.8 | 32.4 |
| M, deep opacity map | 32.4 | 27.7 | 23.0 | 46.2 | 38.1 | 39.9 |
| M, exact at rest | 20.5 | 20.1 | 18.5 | 34.6 | 30.8 | 35.5 |

With the three splat models of the garden (1.5 million splats), a frame takes 25 ms at rest, against 16 ms without them, and 39 to 41 ms while one of them turns. The quad renderer takes 13 ms with and without all shadows, and 25 to 30 ms with a turning light. The exact reference takes about 0.1 s to compute with a spot light and 0.8 s with a directional light. With 2048x2048 texels, the iso-depth map takes 12 to 16 ms to rebuild and the mean errors over all splats below fall by at most 0.004.

**Accuracy.** Mean error of the two maps at the means of the visible splats inside the map, against the exact reference, with the share of splats that are off by more than 0.25. The lookups are per splat (R0), with a splat bias of 0.1.

| Light | Iso-depth map | Deep opacity map | Partly lit splats | Their error, iso | Their error, opacity |
|---|---|---|---|---|---|
| Spot over the table | 0.024 (2.0%) | 0.019 (0.9%) | 7% | 0.207 | 0.143 |
| Spot behind the bush | 0.130 (12.8%) | 0.118 (8.8%) | 51% | 0.199 | 0.176 |
| Directional, 28 degrees | 0.090 (12.0%) | 0.088 (11.1%) | 31% | 0.233 | 0.227 |
| Directional, 60 degrees | 0.044 (5.0%) | 0.037 (3.2%) | 14% | 0.222 | 0.177 |

Most of the error is in the splats that get between 10% and 90% of the light. Splats in full light or full shadow are right within 0.04 on average, except in the bush, where lit splats are 0.08 off. The deep opacity map gains least with the low sun. There, 18% of the splats lie behind its last layer although light reaches them, and they are too dark by 0.27 on average. This is the known weakness of a fixed number of layers. The flatness of the splats makes no difference.

**Other methods, measured and removed.** Alpha clip and hashed shadows also filled the map. They were compared over the teapot with an 8192x8192 translucent map without the Mip filter, in four scenes. Alpha clip counts a splat as opaque where its alpha reaches a threshold and as absent elsewhere, as game engines do. It is biased: with a teapot sunk into a bush, its mean error is 0.15 to 0.42 for thresholds of 0.2 to 0.6, against 0.003 for the translucent map. Hashed shadows take the mean of N binary maps, in which a splat blocks the light where a hash of the splat, the texel and the map is below its alpha. They are unbiased, but their noise falls only as `1/sqrt(N)`: with 64 maps their error in the bush is still 0.018, and the map takes 1.5 to 2 times as long to build.

**Cost of a rebuild.** With the teapot behind the vase, a rebuild takes 4.5 to 6.5 ms. About 1.6 to 1.8 ms of it is the projection from the light; the rest is the rasterization of the quads, which are large at the resolution of the map. A fragment shader that discards everything takes as long, and without the stencil the quads take 11.6 ms instead of 3.1 ms. Moving a spot light in every frame adds about 2.6 ms to the frame time at 1080p.

**Views of the shadows.** The shadow mask shows the fraction of the light that reaches each visible surface: the depth test times the transmittance on the meshes, and the visibility from M and L (R2 or R0) on the splats. It does not include the falloff or the angle to the light. The splats blend over the black background, so pixels that they do not cover fully look gray. The three views of the light maps show the 2048x2048 maps as a square in the middle of the image, with the texels without a mesh in dark blue:
- **Depth of the meshes:** from blue, the nearest point of the bounding sphere of the meshes, to red, its farthest point. A sampler object reads the map without the comparison.
- **Transmittance of the splats:** from black (no light passes) to white.
- **Difference from the reference:** the transmittance minus a translucent map at 8192x8192, times 4, in red where the map lets more light through than the reference and in green where it lets less. The reference uses the Mip filter and the peak depth, with the same light camera and the same depth offsets in world units as the 2048x2048 map, so the difference shows what the resolution and the depth choice of the map change. It is created the first time the view is shown with a light map (577 MB of GPU memory) and rebuilt when an object or the bias changes. A rebuild takes about 57 ms with the teapot behind the vase and a spot light, and 32 ms with a directional light; while a teapot moves in this view, a frame takes about 45 ms. Averaged over the teapot, the 2048x2048 map differs from this filtered reference by 0.001 with the spot light behind the vase, and by 0.005 with a directional light through the dried flowers.

The two views of the splat map show its 1024x1024 texels in the same square. The first is the depth of the iso-depth map, or the depth where the layers start, from blue to red. For a spot light the colors cover 3 times its reach, and for a directional light a range around the scene center. Texels without such a depth are dark blue. The second is the transmittance of all splats in the deep opacity map. The iso-depth map holds only a depth, so there it is black behind a surface and white elsewhere. Both views are black with L off, with the exact reference, and with exact at rest once the light rests.

**Limits.** The normals of the splats are noisy where the Gaussians are not flat (grass, bushes); the normals and flatness views show this. Baked shading of the capture stays in the colors. The meshes are not antialiased. At a silhouette the shading normal can face the light where the surface does not; the shadow test then darkens such single pixels, which were wrongly lit before. The teapot is open around its lid, so the inside seen through the gap is now dark. With L off, the splats do not shadow each other, so the shadow of a teapot on the table also reaches the ground under the table. A directional light low over the garden reaches the teapots through the hedges and the house, which the capture contains up to its bounds, so a teapot there is almost fully in shadow.

## References

### Gaussian splatting

- B. Kerbl, G. Kopanas, T. Leimkühler, G. Drettakis. *3D Gaussian Splatting for Real-Time Radiance Field Rendering.* ACM Transactions on Graphics 42(4), SIGGRAPH 2023. [Project page](https://repo-sam.inria.fr/fungraph/3d-gaussian-splatting/), [arXiv](https://arxiv.org/abs/2308.04079).
  The scene representation and the tile renderer: 16x16 tiles, keys with the tile above the depth, front-to-back blending, the alpha limits (1/255 and 0.99) and the early termination.
- Official 3DGS code: [gaussian-splatting](https://github.com/graphdeco-inria/gaussian-splatting) (the `.ply` format and the pretrained models) and its CUDA rasterizer [diff-gaussian-rasterization](https://github.com/graphdeco-inria/diff-gaussian-rasterization).
  Its `cuda_rasterizer/forward.cu` contains the details that the paper omits: the 1.3 clamp in the Jacobian, the 0.3 pixel dilation, the 3 sigma square, and the SH evaluation with the 0.5 offset.
- M. Zwicker, H. Pfister, J. van Baar, M. Gross. *EWA Volume Splatting.* IEEE Visualization 2001. [PDF](https://www.cs.umd.edu/~zwicker/publications/EWAVolumeSplatting-VIS01.pdf), [DOI](https://doi.org/10.1109/VISUAL.2001.964490).
  The projection of a 3D Gaussian to a 2D Gaussian, Σ' = J W Σ Wᵀ Jᵀ, where J is the Jacobian of the local affine approximation of the perspective projection. 3DGS cites this paper for it.
- M. Zwicker, H. Pfister, J. van Baar, M. Gross. *EWA Splatting.* IEEE Transactions on Visualization and Computer Graphics 8(3), 2002. [PDF](https://www.cs.umd.edu/~zwicker/publications/EWASplatting-TVCG02.pdf), [DOI](https://doi.org/10.1109/TVCG.2002.1021576).
  The journal version, for volume and surface data. It adds a screen-space low-pass filter to the projected Gaussian; the 0.3 pixel dilation of 3DGS is a similar filter that keeps the peak opacity unchanged.
- Z. Yu et al. *Mip-Splatting: Alias-free 3D Gaussian Splatting.* CVPR 2024. [arXiv](https://arxiv.org/abs/2311.16493).
  The 2D Mip filter (Eq. 10): the dilation with the opacity scaled by `sqrt(det(S) / det(S + sI))`, which keeps the integral of the Gaussian. The light pass uses it with the 0.3 pixel dilation of 3DGS.
- C. Yuksel, J. Keyser. *Deep Opacity Maps.* Computer Graphics Forum 27(2), Eurographics 2008. [PDF](https://www.cemyuksel.com/research/deepopacity/deepopacitymaps.pdf).
  The layers of the deep opacity map (L key), which follow the depth where the splats begin, their linearly growing sizes, and the treatment of points behind the last layer.
- A. Hanson et al. *Speedy-Splat: Fast 3D Gaussian Splatting with Sparse Pixels and Sparse Primitives.* CVPR 2025. [Paper](https://openaccess.thecvf.com/content/CVPR2025/html/Hanson_Speedy-Splat_Fast_3D_Gaussian_Splatting_with_Sparse_Pixels_and_Sparse_CVPR_2025_paper.html), [arXiv](https://arxiv.org/abs/2412.00578).
  The tight bounds (B key) are its SnugBox: the bounding box of the ellipse where alpha reaches 1/255. They remove pairs without changing the image.
- J. T. Barron, B. Mildenhall, D. Verbin, P. P. Srinivasan, P. Hedman. *Mip-NeRF 360: Unbounded Anti-Aliased Neural Radiance Fields.* CVPR 2022. [Project page](https://jonbarron.info/mipnerf360/).
  The dataset that contains the garden scene.
- Y. Jiang et al. *GaussianShader: 3D Gaussian Splatting with Shading Functions for Reflective Surfaces.* CVPR 2024. [arXiv](https://arxiv.org/abs/2311.17977).
  The shortest axis of a Gaussian as its approximate normal.
- L. Radl et al. *StopThePop: Sorted Gaussian Splatting for View-Consistent Real-time Rendering.* SIGGRAPH 2024. [Project page](https://r4dl.github.io/StopThePop).
  The depth of a splat in a pixel as the point of its highest contribution along the ray. The slope used here is the linear version of that depth under the EWA approximation.

### Spherical harmonics

- P.-P. Sloan. *Stupid Spherical Harmonics (SH) Tricks.* Game Developers Conference 2008. [PDF](https://www.ppsloan.org/publications/StupidSH36.pdf).
  Appendix A2 lists the real SH basis as polynomials in x, y, z. The constants and signs in `preprocess.comp` are those of bands 0 to 3, rewritten with x² + y² + z² = 1.

### GPU prefix sum and sort

- M. Harris, S. Sengupta, J. D. Owens. *Parallel Prefix Sum (Scan) with CUDA.* GPU Gems 3, Chapter 39, 2007. [Online](https://developer.nvidia.com/gpugems/gpugems3/part-vi-gpu-computing/chapter-39-parallel-prefix-sum-scan-cuda).
  The prefix sum of a large array in blocks, with the block sums scanned at the next level, and its use in a radix sort.
- N. Satish, M. Harris, M. Garland. *Designing Efficient Sorting Algorithms for Manycore GPUs.* IPDPS 2009. [DOI](https://doi.org/10.1109/IPDPS.2009.5161005).
  The structure of the radix sort: one digit histogram per block, stored digit-major, so that a single prefix sum gives each block the output position of each digit; then a scatter.
- [VkRadixSort](https://github.com/MircoWerner/VkRadixSort), a radix sort in Vulkan and GLSL.
  The scatter ranks each key with per-digit bit masks in shared memory and `bitCount`, as its `multi_radixsort.comp` does. There the digit offsets come from subgroup operations; here they come from the prefix sum.

### Captures

The captures from superspl.at are not in the repository. Each goes in its own folder of `models/splats/` as `scene.ply`: `flower_vase`, `bonsai`, `wolf` and `palazzo`. All are licensed under [CC BY 4.0](http://creativecommons.org/licenses/by/4.0/).
- "CK Flower Vase" ([SuperSplat](https://superspl.at/scene/841c8f72)) by Nikolaos Patsis.
- "LEGO Bonsai Tree v1 - Gaussian splat isolated with SAM 3" ([SuperSplat](https://superspl.at/scene/d5f3e59a)) by omar egeh, from the photos of the Mip-NeRF 360 bonsai scene.
- "Handmade Wolf" ([SuperSplat](https://superspl.at/scene/5a7dcf0b)) by Eric Cornwell.
- "Palazzo Falson Courtyard" ([SuperSplat](https://superspl.at/scene/84d72944)) by David Fletcher, an environment.

### Libraries

- [cyCodeBase](https://github.com/cemyuksel/cyCodeBase) by Cem Yuksel (cyGL, cyMatrix, cyVector, cyTriMesh), FreeGLUT, GLEW and [LodePNG](https://github.com/lvandeve/lodepng).
- [stb_image](https://github.com/nothings/stb) 2.34 by Sean Barrett, public domain or MIT license, for the textures of the models.

### Models

The models other than the teapot are not in the repository. Each one goes in its own folder of `models/`, with the names in `MODELS`.
- The Utah teapot, from the course files.
- "BB-8 Droid (STAR WARS) Edited by Alex.Ka." (Free 3D Model, prepared for Sketchfab by Alex.Ka.). The download has no license file. Its OBJ file names a material file that the download does not contain, so `BB-8.mtl` is copied to `BB-8 Droid (STAR WARS) Edited by Alex.Ka..mtl`, with one space after "Droid", because cyTriMesh merges repeated spaces in the name.
- R2-D2 (`star_wars_r2d2.obj`). The download has no source or license file.
- "Star Wars - Grogu" ([Sketchfab](https://skfb.ly/ot6Nv)) by ஜCIHIRISஜ, licensed under [CC BY 4.0](http://creativecommons.org/licenses/by/4.0/).
- "3D T.I.E Fighter - Star Wars model" ([Sketchfab](https://skfb.ly/Q98Y)) by Mickael Boitte, licensed under [CC BY 4.0](http://creativecommons.org/licenses/by/4.0/). The download does not contain the `tie_UV.mtl` that its OBJ file names. The one used here gives `Material.001` the texture `tie_sphere.jpg` (the cockpit), `Material.002` the texture `tie_attach.jpg` (the wing arms) and `Material.003` the texture `tie_aile.jpg` (the wings).
- "Millennium Falcon" ([Sketchfab](https://skfb.ly/osqyH)) by fredbear1211, licensed under [CC BY 4.0](http://creativecommons.org/licenses/by/4.0/).
