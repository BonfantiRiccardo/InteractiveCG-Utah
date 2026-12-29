# 3D Gaussian Splatting renderer with meshes, lights and shadows

A real-time renderer for 3D Gaussian Splatting (3DGS) scenes in C++ and OpenGL 4.6. It loads captured scenes as `.ply` files, places meshes and other captures in them, relights everything with a movable light, and computes the shadows between all of them.

![The courtyard with three splat models and R2-D2 under a spot light](images/courtyard_lit.png)

**Splat rendering.** Two renderers share the projection of the splats, a GPU prefix sum and a GPU radix sort:
- the **tile renderer**, written in compute shaders, follows the 3DGS rasterizer;
- the **quad renderer** rasterizes one blended quad per splat and serves as a reference.

**Objects.** A mesh can be the teapot or one of five textured Star Wars models. The program composites the meshes with the splats in every pixel. Captured objects can also stand in the scene as splat models. The mouse selects, moves, rotates and scales both.

**Environments.** The first file is the environment, which stays in place. It can be an open scene, such as the garden, or an enclosed one, such as a courtyard or a room.

**Relighting.** A point, spot or directional light adds to the dimmed light of the capture, on the splats and on the meshes.

**Shadows.** Under a spot or directional light, meshes and splats shadow themselves and each other:

| Shadows of | On the meshes | On the splats |
|---|---|---|
| Meshes | Shadow map with filtered depth comparisons | The same map, looked up per splat and pixel, or per splat |
| Splats | Translucent shadow map | Iso-depth map, deep opacity map, or an exact reference per splat |

By default, the splats shadow each other through the deep opacity map while the light or a splat model moves, and through the exact reference once they rest.

[Meshes, lights and shadows](meshes_and_lights.md) explains these methods, the choices between them and their limits.

## Results

### Environments

The table shows each scene before and after relighting, with a flower vase, a LEGO bonsai and a wolf as splat models. The courtyard and the room also hold a mesh, R2-D2. The garden has a directional light from the right; the courtyard and the room have a spot light. The shape of the light is hidden in all pictures.

| | Capture with the objects | Relit, with shadows |
|---|---|---|
| Garden | ![Garden, capture](images/garden_capture.png) | ![Garden, relit](images/garden_lit.png) |
| Courtyard | ![Courtyard, capture](images/courtyard_capture.png) | ![Courtyard, relit](images/courtyard_lit.png) |
| Room | ![Room, capture](images/room_capture.png) | ![Room, relit](images/room_lit.png) |

### Shadows between splats

The garden under the same light, without and with the shadows of the splats on each other. With them, the table shadows the paving, and the surroundings of the garden shadow part of the grass.

| Without | With |
|---|---|
| ![Without shadows between splats](images/garden_no_splat_shadows.png) | ![With shadows between splats](images/garden_lit.png) |

The shadow masks of the three methods show the fraction of the light that reaches each surface. The two maps are close to the exact reference. They differ from it mostly in the vegetation and on the small models.

| Iso-depth map | Deep opacity map | Exact reference |
|---|---|---|
| ![Mask of the iso-depth map](images/mask_iso_depth.png) | ![Mask of the deep opacity map](images/mask_deep_opacity.png) | ![Mask of the exact reference](images/mask_exact.png) |

### Shadows between splats and meshes

Grogu stands beside the vase, under a spot light from the left at 42 degrees above the table. The first image is the capture, without the light. The second has the light without the shadow maps, so only the mesh shadows itself. The third has all shadows: the dried flowers shadow Grogu, and Grogu shadows the table.

| Capture | Relit | Shadows |
|---|---|---|
| ![Capture](images/grogu_capture.png) | ![Relit without shadows](images/grogu_relit.png) | ![Relit with shadows](images/grogu_shadows.png) |

| Close-up | Shadow mask |
|---|---|
| ![Close-up of the flower shadows on Grogu](images/closeup_flowers.png) | ![Shadow mask](images/grogu_mask.png) |

The two light maps show Grogu as seen from the light: its depth, from blue (near) to red (far), and the transmittance of the splats in front of it, where the round parts of the dried flowers leave round soft shadows.

| Depth of the meshes from the light | Transmittance of the splats |
|---|---|
| ![Light depth map](images/grogu_light_depth.png) | ![Transmittance map](images/grogu_transmittance.png) |

### Meshes

Each model stands on the table of the garden, under a spot light from the right at 40 degrees above the table, with all shadows.

| Teapot | BB-8 | R2-D2 |
|---|---|---|
| ![Teapot](images/model_teapot.png) | ![BB-8](images/model_bb-8.png) | ![R2-D2](images/model_r2-d2.png) |

| Grogu | TIE fighter | Millennium Falcon |
|---|---|---|
| ![Grogu](images/model_grogu.png) | ![TIE fighter](images/model_tie_fighter.png) | ![Millennium Falcon](images/model_millennium_falcon.png) |

### Performance

All times are in ms per frame, on an NVIDIA GeForce RTX 5060 Laptop GPU. At 1080p, the tile renderer draws the three environments in 12 to 16 ms.

The first columns show each environment alone, from its start view. The last two add the three splat models (1.5 million splats) and a spot light with all shadows, first at rest and then with a light that turns in every frame.

| Environment | Splats | Renderer | 720p | 1080p | 1440p | Objects, 1080p | Light turning, 1080p |
|---|---|---|---|---|---|---|---|
| Garden | 5.8 M | tile | 14.8 | 16.2 | 18.8 | 22.6 | 42.5 |
| | | quad | 10.7 | 13.0 | 16.1 | | |
| Courtyard | 5.0 M | tile | 9.1 | 11.6 | 15.0 | 22.9 | 40.0 |
| | | quad | 9.8 | 15.3 | 21.9 | | |
| Room | 3.4 M | tile | 10.8 | 13.9 | 17.8 | 24.6 | 40.3 |
| | | quad | 9.5 | 13.9 | 19.6 | | |

With the splat models loaded, the buffers take 1.9, 1.7 and 1.4 GB of GPU memory. The sort buffers grow when the exact shadows need more pairs: in the courtyard, the total then reaches 2.8 GB.

The next table compares the shadow methods in the garden at 1080p, with the tile renderer and a teapot on the table. M stands for the shadows of the meshes on the splats. In the last three columns the light turns in every frame, which also rebuilds the maps of the teapot.

| Tile renderer | Sun | Spot over the table | Spot behind the vase | Sun, turning | Spot, turning | Vase, turning |
|---|---|---|---|---|---|---|
| No shadows on the splats | 16.2 | 16.1 | 16.4 | | | |
| M | 20.2 | 19.2 | 18.0 | 23.7 | 22.5 | 22.5 |
| M, iso-depth map | 25.3 | 22.1 | 19.5 | 38.5 | 31.8 | 32.4 |
| M, deep opacity map | 32.4 | 27.7 | 23.0 | 46.2 | 38.1 | 39.9 |
| M, exact at rest | 20.5 | 20.1 | 18.5 | 34.6 | 30.8 | 35.5 |

The lookups per splat and pixel are expensive, while those per splat cost little. The exact values are stored, so they cost nothing while the light rests. The quad renderer takes 13 ms with and without all shadows, and 25 to 30 ms with a turning light. A turning splat model costs about as much as a turning light: 39 to 41 ms with the tile renderer.

When the light comes to rest, the program pauses for the exact shadows: about 0.1 s with a spot light and 0.8 s with a directional light, or up to 0.4 s and 1.2 s with the three splat models.

### Accuracy

The table gives the mean error of the two maps of the shadows between splats, against the exact reference. The error is the difference in the fraction of light that reaches the visible splats of the garden. The share in parentheses is that of the splats that are off by more than 0.25. The last three columns cover the splats that get between 10% and 90% of the light.

| Light | Iso-depth map | Deep opacity map | Partly lit splats | Their error, iso | Their error, opacity |
|---|---|---|---|---|---|
| Spot over the table | 0.024 (2.0%) | 0.019 (0.9%) | 7% | 0.207 | 0.143 |
| Spot behind the bush | 0.130 (12.8%) | 0.118 (8.8%) | 51% | 0.199 | 0.176 |
| Directional, 28 degrees | 0.090 (12.0%) | 0.088 (11.1%) | 31% | 0.233 | 0.227 |
| Directional, 60 degrees | 0.044 (5.0%) | 0.037 (3.2%) | 14% | 0.222 | 0.177 |

The deep opacity map has the smaller error under all four lights, but it gains little with a low sun. Most of the error of both maps is in the partly lit splats. The other checks:
- **Exact reference:** within 0.0001 of products over all splats on the CPU, for 500 random splats and two lights.
- **Renderers:** without shadows on the splats, both give the same image up to rounding (1 or 2 levels of 255), except for a few pixels that differ by up to 5 levels.
- **Sort and prefix sum:** the self-test (F5) compares both with the CPU.

## Build and run

From the `src` folder, with the same libraries as the other projects:
```
g++ -std=c++17 -O2 -isystem ../../cyCodeBase -isystem ../../lodepng main.cpp -o main.exe -L../../lodepng -llodepng -lfreeglut -lglew32 -lopengl32 -lglu32
main.exe [environment.ply [object.ply ...]]
```
The first `.ply` is the environment, which stays in place. The others are splat models, up to 8, which key 1 places like the meshes. Without arguments the program loads `models/garden.ply` and the three splat models of `SPLAT_FILES` in `scene.h`: a flower vase, a LEGO bonsai and a wolf. To load another environment with them, give all the files:
```
main.exe ../models/splats/drjohnson/scene.ply ../models/splats/flower_vase/scene.ply ../models/splats/bonsai/scene.ply ../models/splats/wolf/scene.ply
```
In a room, use a spot light (key 3), because the ceiling blocks a directional light. The files must be uncompressed 3DGS `.ply` files. The editor of superspl.at writes them with "Compress PLY" off and "Classic 3DGS Layout" on. `main.cpp` includes the other headers, so it is the only file to compile. The repository holds only the teapot and the shape of the spot light. The others go in `models/` (sources under [Captures](#captures) and [Models](#models)), and a model that does not load is left out.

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
| Left and right arrows | Choose a setting: ambient, spot cone, shadow bias, splat bias or layer spacing. Ambient is the light of the capture, set to 0.3 when a light is added. The shadow bias is in texels of the light map (0 to 8, default 2). The splat bias, for L, is in world units (0 to 0.5, default 0.1). The layer spacing, for the deep opacity map, is also in world units (0.01 to 0.5, default 0.05) |
| Up and down arrows (held) | Change the chosen setting. When the arrows are let go, it is rounded to the value shown |
| M | Shadows of the meshes on the splats, on (the default) or off. The tile renderer shadows each splat in each pixel (R2), and the quad renderer shadows each splat as a whole (R0) |
| T | Shadows of the splats on the meshes, on (the default) or off |
| L | Shadows of the splats on each other: exact at rest (the default), off, iso-depth map, deep opacity map or exact reference |
| O | Compare the splats with the meshes at their peak along each ray, or at their center |
| V, Shift + V | Next or previous view: image, splats per tile, difference between the two renderers, normals, flatness, light without the captured colors, surface depth, shadow mask, three views of the light maps and two of the splat map of L. The light map views show the depth of the meshes, the transmittance of the splats, and its difference from an 8192x8192 translucent map. The splat map views show the depth where the splats begin to block the light, and the transmittance of all splats. The views of the splats per tile and of the surface depth always use the tile renderer |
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
| `scene.h` | Objects (meshes, splat models and the light), the places of the splat models, the lists of models and of the up directions of environments, the loading of the OBJ files, the shapes of the lights, the light data for the shaders |
| `renderer.h` | GPU buffers, textures of the models, shader programs, cameras and render targets, the passes of a frame, the self-test |
| `stb_image.h` | Image loader by Sean Barrett, for the textures of the models. Only its JPEG and PNG decoders are compiled |
| `shadows.h` | The light maps: the camera of the light, the depth pass of the meshes, the transmittance pass of the splats, the upload of the light and the matrix of the maps, the 8192x8192 reference of the error view, and the splat map |
| `shaders/common.glsl` | Constants, binding points and the storage buffers, included by every shader except `present.vert`. The driver allows 16 storage blocks per shader, so the buffers come in groups, and a shader defines the groups it uses (`USE_RECORDS`, ...) before the include |
| `shaders/lighting.glsl` | The light of the scene, its falloff and the matrices of the light map and the splat map, included by the shaders that relight, shadow or show the light maps |
| `shaders/shadow.glsl` | The lookups in the light maps and the splat map, included by `mesh.frag`, `preprocess.comp` and `tile_render.comp` |

## A frame

A *pair* is a (key, value) entry of the sort: the value is a splat index, the key holds a tile index above a depth code. The tile renderer needs one pair for each tile a splat touches, and the quad renderer needs one pair for each visible splat.

| Pass | Shader | Work |
|---|---|---|
| light depth | `mesh.vert`, `depth.frag` | Depth of the meshes seen from a spot or directional light, only in a frame where an object or a shadow setting has changed |
| light splats | the passes up to duplicate, then `translucent.vert` and `translucent.frag` | Projects the splats from the light with the Mip filter, one pair per visible splat, and draws them as quads in front of the meshes into the transmittance map. It runs only in the frames where the light depth pass runs |
| splat map | the passes up to render, with `tile_render.comp`, or the passes up to duplicate, then `translucent.vert` and `opacity.frag` | With L on, renders the splats of the scene from the light into the iso-depth map or the deep opacity map. It runs only in the frames where the light, a splat model, the method or a setting of the method has changed. For the exact reference, `reference.comp` follows the passes up to ranges |
| meshes | `mesh.vert`, `mesh.frag` | Draws the objects into three images: shaded color, view depth and object id |
| preprocess | `preprocess.comp` | Moves the splats of the splat models to their places, projects each splat (mean, conic, bounding box, color from SH) and counts its pairs. It relights the splat with the shadows that have one value per splat (R0, the quad renderer, the exact reference and exact at rest), or keeps the light's share of its color apart (R2, tile renderer) |
| scan | `scan_reduce.comp`, `scan_down.comp`, `setup.comp` | Prefix sum of the counts: where the pairs of each splat go, and their total; the total sets the size of the later passes |
| duplicate | `duplicate.comp` | Writes the pairs |
| sort | `sort_histogram.comp`, `sort_scatter.comp` | Radix sort of the pairs by key: 4 passes of 8 bits |
| ranges | `tile_ranges.comp` | First and last pair of each tile (tile renderer only) |
| render | `tile_render.comp`, or `quad.vert` and `quad.frag` | Blends the splats over the mesh image: per tile, front to back, with early termination; or as quads, back to front. Splats behind a mesh are skipped. The tile renderer also applies the shadows of M and L (R2) |
| | `present.vert`, `present.frag` | Debug view (the light map views replace the image) and outline of the selected object, then copy to the window |

The CPU never sorts. It reads back only the timers and the pair count of the previous frame, for the text and to grow the sort buffers when the pairs did not fit. A rebuild of the iso-depth map or the exact reference reads its own pair count at once. A click or a new object also reads one pixel: the object id, or the surface depth.

With M and L off, the two renderers give the same image with tight bounds, up to rounding (1 or 2 levels of 255). A few pixels differ by up to 5 levels, because the tile renderer, like 3DGS, drops the splat that would bring the transmittance below 0.0001. Without objects and with an ambient scale of 1, the image is the plain rendering of the capture: the code for the objects, the light and the shadows changes no pixel.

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
- A. Hanson et al. *Speedy-Splat: Fast 3D Gaussian Splatting with Sparse Pixels and Sparse Primitives.* CVPR 2025. [Paper](https://openaccess.thecvf.com/content/CVPR2025/html/Hanson_Speedy-Splat_Fast_3D_Gaussian_Splatting_with_Sparse_Pixels_and_Sparse_CVPR_2025_paper.html), [arXiv](https://arxiv.org/abs/2412.00578).
  The tight bounds (B key) are its SnugBox: the bounding box of the ellipse where alpha reaches 1/255. They remove pairs without changing the image.
- J. T. Barron, B. Mildenhall, D. Verbin, P. P. Srinivasan, P. Hedman. *Mip-NeRF 360: Unbounded Anti-Aliased Neural Radiance Fields.* CVPR 2022. [Project page](https://jonbarron.info/mipnerf360/).
  The dataset that contains the garden scene.
- Y. Jiang et al. *GaussianShader: 3D Gaussian Splatting with Shading Functions for Reflective Surfaces.* CVPR 2024. [arXiv](https://arxiv.org/abs/2311.17977).
  The shortest axis of a Gaussian as its approximate normal.
- L. Radl et al. *StopThePop: Sorted Gaussian Splatting for View-Consistent Real-time Rendering.* SIGGRAPH 2024. [Project page](https://r4dl.github.io/StopThePop).
  The depth of a splat in a pixel as the point of its highest contribution along the ray. The slope used here is the linear version of that depth under the EWA approximation.

### Shadows

- C. Yuksel, J. Keyser. *Deep Opacity Maps.* Computer Graphics Forum 27(2), Eurographics 2008. [PDF](https://www.cemyuksel.com/research/deepopacity/deepopacitymaps.pdf).
  The layers of the deep opacity map (L key), which follow the depth where the splats begin, their linearly growing sizes, and the treatment of points behind the last layer.
- D. Filion, R. McNaughton. *StarCraft II: Effects & Techniques.* Chapter 5 of the course Advances in Real-Time Rendering in 3D Graphics and Games, SIGGRAPH 2008. [PDF](https://www.advances.realtimerendering.com/s2008/SIGGRAPH2008%20-%20StarCraftII.pdf).
  The translucent shadow map (T key), which holds the light that the splats let through to the nearest mesh surface. As in the chapter, the opaque objects are drawn from the light first, and their depth then limits which translucent ones count.
- E. Enderton, E. Sintorn, P. Shirley, D. Luebke. *Stochastic Transparency.* ACM SIGGRAPH Symposium on Interactive 3D Graphics and Games (I3D) 2010. [PDF](https://www.cse.chalmers.se/~d00sint/StochasticTransparency_I3D2010.pdf).
  The basis of the hashed shadows, which were measured and removed: a splat blocks the light in a binary map with a probability equal to its alpha, so the mean of many maps approaches the transmittance.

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

The captures are not in the repository. The garden goes in `models/` as `garden.ply`. Each of the others goes in its own folder of `models/splats/` as `scene.ply`: `drjohnson`, `palazzo`, `flower_vase`, `bonsai` and `wolf`.

The garden and the room are [pretrained models](https://repo-sam.inria.fr/fungraph/3d-gaussian-splatting/) of the 3DGS paper. The [license](https://github.com/graphdeco-inria/gaussian-splatting/blob/main/LICENSE.md) of the 3DGS code allows non-commercial research and evaluation. In the archive, the files are `point_cloud/iteration_30000/point_cloud.ply` in the folders `garden` and `drjohnson`.
- "Garden", from the photos of the Mip-NeRF 360 dataset.
- "Dr Johnson", from the photos of the Deep Blending dataset: P. Hedman, J. Philip, T. Price, J.-M. Frahm, G. Drettakis, G. Brostow. *Deep Blending for Free-Viewpoint Image-Based Rendering.* ACM Transactions on Graphics 37(6), SIGGRAPH Asia 2018. [Project page](https://repo-sam.inria.fr/fungraph/deep-blending/).

The captures from superspl.at are licensed under [CC BY 4.0](http://creativecommons.org/licenses/by/4.0/):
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
