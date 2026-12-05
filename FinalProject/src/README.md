# Steps 1 to 3: 3DGS renderer in OpenGL with meshes, lights and shadows

Renders a 3D Gaussian Splatting model (a `.ply` file written by the official 3DGS code) with OpenGL 4.6. There are two renderers, which share the projection of the splats and a GPU radix sort:
- the **tile renderer**, written in compute shaders, which follows the 3DGS rasterizer;
- the **quad renderer**, which rasterizes one blended quad per splat and serves as a reference.

Step 2 adds meshes (teapots) and a light, which can be a point, spot or directional light. The meshes are composited with the splats in every pixel, and the light relights both the splats and the meshes. Step 3 adds shadows. So far, under a spot or directional light, the meshes shadow themselves, each other and the splats, and the splats shadow the meshes.

## Build and run

From this folder, with the same libraries as the other projects:
```
g++ -std=c++17 -O2 -isystem ../../cyCodeBase -isystem ../../lodepng main.cpp -o main.exe -L../../lodepng -llodepng -lfreeglut -lglew32 -lopengl32 -lglu32
main.exe [model.ply]
```
Without an argument the program loads `../models/garden.ply`. `main.cpp` includes the four headers, so it is the only file to compile.

## Controls

The mouse moves the camera, and with Ctrl it acts on the objects. F1 lists every key on screen.

| Input | Camera |
|---|---|
| W A S D, Q E | Move forward, left, back, right, down, up while held. Hold Shift to move 4 times faster |
| Left drag, right drag or wheel | Orbit, zoom |
| R | Reset the view |

| Input | Objects |
|---|---|
| 1 | Add a teapot where the mouse points. It stands on the surface under the mouse and gets selected |
| 2, 3, 4 | Add a point, spot or directional light where the mouse points. The scene has one light, so with a light already there these keys change its type and keep its place and direction |
| Ctrl + click | Select the object under the mouse. On the selected object, or on no object, deselect |
| Ctrl + left drag | Move the selected object horizontally |
| Ctrl + right drag | Rotate it around the up axis (horizontal motion) and around the camera's right axis (vertical motion). This aims a spot or directional light |
| Ctrl + wheel, Page Up and Page Down (held) | Raise or lower it |
| + and - (held) | Make the selected teapot larger or smaller, or, with no teapot selected, the light brighter or dimmer |
| C | Next color of the selected teapot, or of the light |
| Delete, Backspace | Remove the selected object |
| G | Hide or show the shape of the light |

| Input | Settings and views |
|---|---|
| Left and right arrows | Choose a setting: ambient (the light of the capture, set to 0.3 when a light is added), spot cone, shadow bias (in texels of the light map, 0 to 8, default 2), iso threshold (the transmittance that marks the surface of the splats, 0.05 to 0.95, default 0.5), clip threshold (alpha clip, 0.05 to 0.95, default 0.4) or hashed maps (1 to 64, default 16) |
| Up and down arrows (held) | Change the chosen setting. When the arrows are let go, it is rounded to the value shown |
| M | Shadows of the meshes on the splats: off, per splat (R0, the default), per pixel (R1) or per splat and pixel (R2). R1 and R2 use the tile renderer |
| T | Shadows of the splats on the meshes: off, translucent map (the default), alpha clip or hashed |
| O | Compare the splats with the meshes at their peak along each ray, or at their center |
| V, Shift + V | Next or previous view: image, splats per tile, difference between the two renderers, normals, flatness, light without the captured colors, surface depth, shadow mask, and three views of the light maps: the depth of the meshes, the transmittance of the splats, and its difference from an 8192x8192 translucent map. The views of the splats per tile and of the surface depth always use the tile renderer |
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

| File | Content |
|---|---|
| `main.cpp` | Window, camera, mouse and keys, text |
| `splat_loader.h` | Reads the `.ply`, converts the splats to the GPU layout, estimates the scene center and up direction |
| `scene.h` | Objects (meshes and the light), their shapes, the light data for the shaders |
| `renderer.h` | GPU buffers, shader programs, cameras and render targets, the passes of a frame, the self-test |
| `shadows.h` | The light maps: the camera of the light, the depth pass of the meshes, the transmittance pass of the splats, the upload of the light and the matrix of the maps, and the 8192x8192 reference of the error view |
| `shaders/common.glsl` | Constants, binding points and the storage buffers, included by every shader except `present.vert`. The driver allows 16 storage blocks per shader, so the buffers come in groups, and a shader defines the groups it uses (`USE_RECORDS`, ...) before the include |
| `shaders/lighting.glsl` | The light of the scene, its falloff and the matrix of the light map, included by the shaders that relight, shadow or show the light maps |
| `shaders/shadow.glsl` | The lookups in the light maps, included by `mesh.frag`, `preprocess.comp` and `tile_render.comp` |

## A frame

A *pair* is a (key, value) entry of the sort: the value is a splat index, the key holds a tile index above a depth code. The tile renderer needs one pair for each tile a splat touches, the quad renderer one pair for each visible splat.

| Pass | Shader | Work |
|---|---|---|
| light depth | `mesh.vert`, `depth.frag` | Depth of the meshes seen from a spot or directional light, only in a frame where an object or a shadow setting has changed |
| light splats | the passes up to duplicate, then `translucent.vert` with `translucent.frag` or `hashed.frag`, and `hashed_mean.comp` | Projects the splats from the light, one pair per visible splat, and draws them as quads in front of the meshes into the transmittance map, only in the frames where the light depth pass runs |
| meshes | `mesh.vert`, `mesh.frag` | Draws the objects into three images: shaded color, view depth and object id |
| preprocess | `preprocess.comp` | Projects each splat (mean, conic, bounding box, color from SH), relights it with the shadow of the meshes (R0) or keeps the light's share of its color apart (R1, R2), and counts its pairs |
| scan | `scan_reduce.comp`, `scan_down.comp`, `setup.comp` | Prefix sum of the counts: where the pairs of each splat go, and their total; the total sets the size of the later passes |
| duplicate | `duplicate.comp` | Writes the pairs |
| sort | `sort_histogram.comp`, `sort_scatter.comp` | Radix sort of the pairs by key: 4 passes of 8 bits |
| ranges | `tile_ranges.comp` | First and last pair of each tile (tile renderer only) |
| render | `tile_render.comp`, or `quad.vert` and `quad.frag` | Blends the splats over the mesh image: per tile, front to back, with early termination; or as quads, back to front. Splats behind a mesh are skipped. The tile renderer also applies the shadow of the meshes in R1 and R2 |
| | `present.vert`, `present.frag` | Debug view (the light map views replace the image) and outline of the selected object, then copy to the window |

The CPU never sorts. It reads back only the timers and the pair count of the previous frame, for the text and to grow the sort buffers when the pairs did not fit. A click or a new object also reads one pixel: the object id, or the surface depth.

The two renderers give the same image with tight bounds, up to rounding (1 or 2 levels of 255). A few pixels differ by up to 5 levels, because the tile renderer, like 3DGS, drops the splat that would bring the transmittance below 0.0001. Without objects and with an ambient scale of 1, the image is identical to that of step 1.

## Meshes and lights

**Compositing.** The mesh pass stores the view depth of the meshes in every pixel. A splat is blended in a pixel only if it is in front of the mesh there. Its depth is either that of its center or, by default, the depth at which it peaks along the ray of the pixel. With the EWA approximation that depth changes linearly across the splat: `depth + slope . (pixel - mean)`, where the slope comes from the covariance between the pixel position and the depth. The peak counts as at most 5% of the depth away from the center (`PEAK_RANGE`). This changes fewer than 0.1% of the visible splats, and it lets a pixel stop behind a mesh as soon as a splat's center lies 5% beyond it, because the list is sorted by depth. The tile renderer also writes the surface depth, the depth where the transmittance falls below the iso threshold (0.5 by default), which places new objects.

**Other views.** A `RenderTarget` holds the images and tile ranges of one view, and a `Camera` can be perspective or orthographic. The screen is one target. `projectSplats` runs the passes up to duplicate for any camera and size; the light maps use it from the light with `computeColor` off, since they need only the footprints and depths of the splats.

**Relighting.** The captured color `c` of a splat is taken as albedo times the light of the sky. The ambient scale `a` dims that light, and the light of the scene adds its own:

`c' = srgb(lin(c) (a + k t L max(0, n . l)))`

- `k` and `t` are the intensity and the tint of the light. An intensity of 1 gives as much light as the sky of the capture.
- `L` is the falloff: 1 for a directional light, and `(reach / d)^2` for a point or spot light at distance `d`. The reach is the height at which the light was created. A spot light also fades toward the edge of its cone.
- `n` is the shortest axis of the Gaussian, turned toward the camera, and `l` is the direction toward the light.
- `lin` and `srgb` convert between the display colors of the capture and linear light.

The meshes use Blinn-Phong shading with the same light, and a sky term scaled by `a` that is brighter from above.

**Light map.** A spot or directional light gets a light map: a 2048x2048 image of the depth of the meshes seen from the light (`shadows.h`). The camera of the light is fitted to the teapots: the depth map holds their shadows, and the transmittance map holds the shadows that fall on them. A spot light takes the narrower of two cones: its own cone widened by one degree, which holds every lit point, or the bounding sphere of the teapots seen from the light, widened by 1%, which holds every point that a teapot can shadow. A directional light sees that sphere along its direction, and its depth range also reaches the scene bounds toward the light, so that every splat between the light and the teapots can shadow them. The stencil of the depth map marks the texels with a mesh. The maps are rebuilt only in a frame where an object has moved or changed shape, or a setting that they depend on has changed: T, and while a casting method is on, O, the bias and the clip threshold or the number of hashed maps of that method. Color and intensity changes do not rebuild them. The depth pass takes 0.02 to 0.06 ms with two teapots, and P and the on-screen text show the time of the last rebuild. Point lights cast no shadows yet.

**Meshes on meshes.** The mesh shader compares the depth of each point with the map through hardware PCF (`sampler2DShadow` with linear filtering, which filters the comparison over 2x2 texels) and scales the light of the scene by the result. A point beyond the far plane is compared at the far plane, since it lies behind every mesh, and a point outside the map is lit. The cost is not measurable at 1080p.

**Bias.** Two offsets keep a surface from shadowing itself. The depth pass pushes each triangle away from the light by four times its depth slope (`glPolygonOffset(4, 4)`), which covers sloped surfaces. Before the lookup, a point moves toward the light by `shadowBias` texels of the map at that point (2 by default), which covers surfaces that face the light, such as the top of the knob, where many thin triangles meet. A texel at a point spans w / focal world units, where w is the depth of the point from a spot light, or 1 for a directional light. The second offset is in texels because a constant depth offset does not scale. For a spot light, whose near plane is at 1% of the far plane, a unit of depth grows with the square of the distance in world space: `glPolygonOffset(4, 1024)` removed 72% of a teapot's self-shadow for a spot light 12 units away. With the texel offset, the bias follows the resolution of the map: about 2 mm near the teapots of the test views, and 11 mm for a spot light 12 units away, where a texel is already 6 mm wide. In six test setups (spot and directional lights, small teapots, spot lights 6 and 12 units away), at most one isolated dark pixel per view remains on a smooth surface, darker by less than 10 of 255. The shadows keep their area for lights near the teapots and lose 7 to 11% for the distant spot lights.

**Meshes on splats.** The same light map shadows the splats. Its lookup gives the visibility V of a point, 0 in shadow and 1 outside. The M key chooses where the splats are looked up:
- **R0, per splat:** the preprocess looks up V at the mean of the splat and scales its light, so the whole splat has one visibility. Both renderers show it.
- **R1, per pixel:** the light's share of each splat color, `d' = c' - srgb(lin(c) a)`, is blended into a second sum next to the color. After the loop, the tile renderer looks up V at the surface point of the pixel (the depth where the transmittance falls below the iso threshold, or the mesh depth) and subtracts `1 - V` times that sum from the color.
- **R2, per splat and pixel:** inside the loop, every lit splat is shadowed at the point where it peaks along the ray of the pixel, so splats at different depths in one pixel get different visibilities.

R1 and R2 change the colors in display space: a pixel at V = 0.5 is halfway between its lit and unlit colors. R0 scales the light itself, so at the edge of a shadow it is a little lighter. The quad renderer cannot do R1 and R2, so in those modes the difference view compares them with R0.

The share `d'` is stored in the record of each splat as three half floats, in the two floats that the depth slope left free. A fifth vector in the record was tried first: the wider record made every frame about 1.7 ms slower at 1080p, also with the shadows off. A separate buffer for `d'` cost 0.4 ms more in R1 and R2 than the half floats. The lookup of R2 inside the loop made the loop 0.8 ms slower even when it did not run. So the tile renderer is compiled once per receiver mode, and the shadow code of one mode costs nothing in the others. At 1080p with two teapots and a spot light, R0 costs nothing measurable, R1 about 0.9 ms and R2 about 2.5 ms, both in the render pass. A check on the CPU looks up the map at the surface point of every pixel (nearest texel, no bias): each splat pixel that R1 darkens by more than 10 levels is in shadow there, or within 2 pixels of a pixel in shadow.

**Splats on meshes.** A second map, the transmittance, holds the fraction of the light that the splats let through to the mesh surface nearest to the light (T key). When the maps are rebuilt, the preprocess runs from the light with footprints only and one pair per visible splat, then the scan and duplicate passes write the list of those splats. There is no sort. Each splat in the list is drawn as a quad over its bounding box in the map, at the depth of its peak (or center, with O) seen from the light. The depth is computed at the corners of the quad and interpolated: exactly for a directional light, closely for a spot light. It is pushed away from the light by the bias, which keeps splats that touch a surface facing the light from shadowing it. On surfaces turned more than about 27 degrees from the light, the slope offset of the depth pass is larger than that bias, so such splats can still shadow them; there the light arrives at a grazing angle and is weak anyway. The stencil and depth tests keep only the fragments over a mesh and in front of it, so the texels without a mesh keep 1. Three methods fill the map:
- **Translucent map (default):** the blending multiplies the texel by `1 - alpha` of each splat, so the result is the product over the splats in front of the mesh, in any order.
- **Alpha clip:** a splat counts as opaque where its alpha reaches the clip threshold (0.4 by default) and as absent elsewhere, as game engines do; the map holds only 0 and 1 before filtering.
- **Hashed shadows:** the N binary maps (16 by default, up to 64) are the bits of a 64-bit texel. In map k a splat blocks the light where a hash of the splat, the texel and k is below its alpha, and the logic operation AND keeps a bit only where no splat blocks the light. A compute pass then turns the bits into their mean.

The mesh shader scales its light by the depth test times the transmittance, read with bilinear filtering. Since the texels without a mesh hold 1, the filter can only lighten the edge of a mesh as seen from the light, never darken it.

In tests with a teapot behind the vase and its dried flowers, the texels without a mesh stay exactly 1, the splat pixels of the image do not change, and only the teapot gets darker. The hashed maps are unbiased: against the translucent map, their mean error is below 0.0002, and their mean squared error is 1.00 to 1.02 times the variance `T (1 - T) / N` of N independent binary maps, for N from 1 to 64. Alpha clip lets more light through there: the mean transmittance is 0.125 against 0.096 for the translucent map.

**Cost of a rebuild.** At 1080p with the teapot behind the vase, a rebuild takes 5 to 6.5 ms with the translucent map or alpha clip, 5 to 7 ms with 16 hashed maps and 8.6 to 13 ms with 64. About 1.6 to 1.8 ms of it is the projection from the light; the rest is the rasterization of the quads, which are large at the resolution of the map. A fragment shader that discards everything takes as long, and without the stencil the quads take 11.6 ms instead of 3.1 ms. While a key moves a spot light, the frame takes 18.3 ms instead of 15.7 ms.

**Views of the shadows.** The shadow mask shows the fraction of the light that reaches each visible surface: the depth test times the transmittance on the meshes, and the visibility of the receiver mode on the splats. It does not include the falloff or the angle to the light. The splats blend over the black background, so pixels that they do not cover fully look gray. The three views of the light maps show the 2048x2048 maps as a square in the middle of the image, with the texels without a mesh in dark blue:
- **Depth of the meshes:** from blue, the nearest point of the bounding sphere of the teapots, to red, its farthest point. A sampler object reads the map without the comparison.
- **Transmittance of the splats:** the map of the method chosen with T, from black (no light passes) to white.
- **Difference from the reference:** the transmittance minus a translucent map at 8192x8192, times 4, in red where the map lets more light through than the reference and in green where it lets less. The reference always uses the peak depth, with the same light camera and the same depth offsets in world units as the 2048x2048 map, so the difference shows what the resolution, the method and the depth choice of the map change. It is created the first time the view is shown with a light map (577 MB of GPU memory) and rebuilt when an object or the bias changes. A rebuild takes about 57 ms with the teapot behind the vase and a spot light, and 32 ms with a directional light; while a teapot moves in this view, a frame takes about 45 ms. With the teapot behind the vase, the 2048x2048 translucent map differs from the reference by 0.002 on average over the teapot, and it is darker almost everywhere: the mean transmittance is 0.0957 against 0.0975.

**Limits.** The normals of the splats are noisy where the Gaussians are not flat (grass, bushes); the normals and flatness views show this. Baked shading of the capture stays in the colors. The meshes are not antialiased. At a silhouette the shading normal can face the light where the surface does not; the shadow test then darkens such single pixels, which were wrongly lit before. The teapot is open around its lid, so the inside seen through the gap is now dark. The splats do not cast shadows on each other until step 4, so the shadow of a teapot on the table also reaches the ground under the table. In R1, a pixel whose splats never reach the threshold and have no mesh behind them has no surface point, so its splats stay lit. Thin grass against the background can therefore stay lit in R1 where R0 and R2 darken it. A directional light low over the garden reaches the teapots through the hedges and the house, which the capture contains up to its bounds, so a teapot there is almost fully in shadow.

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

### Libraries

- [cyCodeBase](https://github.com/cemyuksel/cyCodeBase) by Cem Yuksel (cyGL, cyMatrix, cyVector), FreeGLUT, GLEW and [LodePNG](https://github.com/lvandeve/lodepng).
