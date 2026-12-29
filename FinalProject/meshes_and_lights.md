# Meshes, lights and shadows

This document explains how meshes, movable splat models, a light and shadows were added to the splat renderer, and gives the measurements behind each choice. The [README](README.md) presents the program, its controls, the results and the [references](README.md#references).

## Meshes

`MODELS` in `scene.h` lists the OBJ files that a mesh can use. Each entry gives a turn from the axes of the file to z up with the front toward the camera, whether to use the materials of the file, and the materials to leave out. Most files have y up; Grogu lies on its side, with its head toward -x. BB-8 leaves out the floor, shadow and smoke decals of the scene it was made for.

cyTriMesh groups the faces by material, and each kept material becomes one part of the shape, drawn with its diffuse color (`Kd`) and texture (`map_Kd`) times the palette color of the mesh. The other maps of the files (normal, metalness, emission) are not used. A shape is centered on the bounding box of its kept faces and scaled so that its largest side is 2, and a new mesh stands with its lowest point on the surface.

The textures are loaded with stb_image as sRGB, with mipmaps and 8x anisotropic filtering. A texture larger than 4096 texels on a side is halved until it fits: Grogu's is 8192x8192. All models load at startup, which takes about 2 s for the OBJ files and 0.9 s for the images. They add 43 MB to the vertex buffer and 213 MB of textures.

## Splat models

The splats of the splat models follow those of the environment in the same buffers, so all shadows, the sort and both renderers treat them alike. `preprocess.comp` moves each model with one matrix: the mean, the covariance and the normal go to world space, and the view direction goes to the space of the model, so that the spherical harmonics turn with it. A model trained with the Mip filter looks the same as an object and as the environment, within 4 of 255 levels, also when the object and the camera turn together.

The files have -y up. `fitSplatModel` finds the box of a model from its splats, weighted by opacity and size, without the outer 0.2% on each side. A new model stands with the bottom of its box on the surface, and a click selects the model whose box holds the visible surface under the mouse.

A model is usually seen much smaller than it was captured. The 0.3 pixel dilation of 3DGS then makes its fine bright splats too wide and the model too pale, so the splat models always use the [Mip filter](#mip-filter). Files that were trained with this filter, which superspl.at marks with `SplatRenderMode: mip`, use it as the environment too.

## Enclosed scenes

The up direction is estimated as the direction in which the scene spreads least, which works for open scenes such as the garden. In a courtyard the walls spread the splats upward. The program therefore divides the variance along the estimated direction by the variance across it. The ratio is 0.08 in the garden and 0.59 in the courtyard. When it is more than a quarter, the program uses -y as up, and it turns the start view to the side with the fewest splats in front of the camera (`findStartView`).

The file of the Dr Johnson rooms does not have -y up: its y axis lies along a wall, 90 degrees from the vertical. The splats alone do not tell a floor from a wall, so `ENVIRONMENT_UPS` in `scene.h` lists the up direction of such environments by the name of their folder. The entry for Dr Johnson is the normal of a plane fitted to the splats of the floor. In these rooms the ceiling blocks a directional light almost completely, so only a spot or point light is useful there.

## Compositing

The mesh pass stores the view depth of the meshes in every pixel. A splat is blended in a pixel only if it is in front of the mesh there. Its depth is either that of its center or, by default, the depth at which it peaks along the ray of the pixel. With the EWA approximation that depth changes linearly across the splat: `depth + slope . (pixel - mean)`, where the slope comes from the covariance between the pixel position and the depth.

The peak counts as at most 5% of the depth away from the center (`PEAK_RANGE`). This changes fewer than 0.1% of the visible splats, and it lets a pixel stop behind a mesh as soon as a splat's center lies 5% beyond it, because the list is sorted by depth.

The tile renderer also writes the surface depth, the depth where the transmittance falls below 0.5 (`ISO_T`), which places new objects.

## Other views

A `RenderTarget` holds the images and tile ranges of one view, and a `Camera` can be perspective or orthographic. The screen is one target, and the splat map of L is another. `projectSplats` runs the passes up to duplicate for any camera and size; the light maps use it from the light with `computeColor` off and `mipFilter` on, since they need only the footprints and depths of the splats.

## Relighting

The captured color `c` of a splat is taken as albedo times the light of the sky. The ambient scale `a` dims that light, and the light of the scene adds its own:

`c' = srgb(lin(c) (a + k t L max(0, n . l)))`

- `k` and `t` are the intensity and the tint of the light. An intensity of 1 gives as much light as the sky of the capture.
- `L` is the falloff: 1 for a directional light, and `(reach / d)^2` for a point or spot light at distance `d`. The reach is the height at which the light was created. A spot light also fades toward the edge of its cone.
- `n` is the shortest axis of the Gaussian, turned toward the camera, and `l` is the direction toward the light.
- `lin` and `srgb` convert between the display colors of the capture and linear light.

The meshes use Blinn-Phong shading with the same light, and a sky term scaled by `a` that is brighter from above.

## Light map

A spot or directional light gets a light map: a 2048x2048 image of the depth of the meshes seen from the light (`shadows.h`). The camera of the light is fitted to the meshes: the depth map holds their shadows, and the transmittance map holds the shadows that fall on them.

A spot light takes the narrower of two cones: its own cone widened by one degree, which holds every lit point, or the bounding sphere of the meshes seen from the light, widened by 1%, which holds every point that a mesh can shadow. A directional light sees that sphere along its direction, and its depth range also reaches the scene bounds toward the light, so that every splat between the light and the meshes can shadow them.

The stencil of the depth map marks the texels with a mesh. The maps are rebuilt only in a frame where an object has moved or changed shape, or a setting that they depend on has changed: T, and while it is on, O and the bias. Color and intensity changes do not rebuild them. The depth pass takes 0.02 to 0.06 ms with two teapots, and P and the on-screen text show the time of the last rebuild. Point lights cast no shadows.

## Meshes on meshes

The mesh shader compares the depth of each point with the map through hardware PCF (`sampler2DShadow` with linear filtering, which filters the comparison over 2x2 texels) and scales the light of the scene by the result. A point beyond the far plane is compared at the far plane, since it lies behind every mesh, and a point outside the map is lit. The cost is not measurable at 1080p.

## Bias

Two offsets keep a surface from shadowing itself:
- **Slope offset:** the depth pass pushes each triangle away from the light by four times its depth slope (`glPolygonOffset(4, 4)`), which covers sloped surfaces.
- **Texel offset:** before the lookup, a point moves toward the light by `shadowBias` texels of the map at that point (2 by default). This covers surfaces that face the light, such as the top of the teapot's knob, where many thin triangles meet. A texel at a point spans w / focal world units, where w is the depth of the point from a spot light, or 1 for a directional light.

The second offset is in texels because a constant depth offset does not scale. For a spot light, whose near plane is at 1% of the far plane, a unit of depth grows with the square of the distance in world space: `glPolygonOffset(4, 1024)` removed 72% of a teapot's self-shadow for a spot light 12 units away. With the texel offset, the bias follows the resolution of the map: about 2 mm near the teapots of the test views, and 11 mm for a spot light 12 units away, where a texel is already 6 mm wide.

In six test setups (spot and directional lights, small teapots, spot lights 6 and 12 units away), at most one isolated dark pixel per view remains on a smooth surface, darker by less than 10 of 255. The shadows keep their area for lights near the teapots and lose 7 to 11% for the distant spot lights.

## Meshes on splats

The same light map shadows the splats. Its lookup gives the visibility V of a point, 0 in shadow and 1 outside. M turns these shadows on or off, and the renderer decides where the splats are looked up:
- **R2, per splat and pixel (tile renderer):** the preprocess keeps the light's share of each splat color, `d' = c' - srgb(lin(c) a)`. Inside the loop, every lit splat is shadowed at the point where it peaks along the ray of the pixel, and blends `c' - (1 - V) d'`. Splats at different depths in one pixel get different visibilities.
- **R0, per splat (quad renderer):** the preprocess looks up V at the mean of the splat and scales its light, so the whole splat has one visibility. A large splat whose mean lies in the shadow of a teapot is darkened whole, which leaves a dark halo around the outline of the teapot as seen from the light.

R2 changes the colors in display space: a pixel at V = 0.5 is halfway between its lit and unlit colors. R0 scales the light itself, so at the edge of a shadow it is a little lighter. With the shadows on, the difference view therefore also shows the difference between R2 and R0.

A third placement, R1, looked up V once per pixel, at the depth where the transmittance falls below a threshold, and darkened the blended `d'` of the pixel. It was measured against R2 with the shadow of a teapot on the paving, the grass and a bush, and removed. It was the noisiest of the three, and it departed most from R2 on fuzzy receivers, where one pixel mixes splats at different depths: on the grass, 20% of the shadow pixels differ from R2 by more than 10 levels, against 1% for R0.

The share `d'` is stored in the record of each splat as three half floats, in the two floats that the depth slope left free. A fifth vector in the record was tried first: the wider record made every frame about 1.7 ms slower at 1080p, also with the shadows off. A separate buffer for `d'` cost 0.4 ms more than the half floats. The lookup of R2 inside the loop made the loop 0.8 ms slower even when it did not run, so the tile renderer is compiled once for each combination of M and the two maps of L. When there is no map to look up, the version without the shadow code runs.

At 1080p, R0 costs nothing measurable. R2 costs 1.4 ms per frame with a spot light beside a teapot on the table, and 4.7 ms with the spot light behind the vase, which lights most of the image. The cost is in the render pass, since the lookup runs for every lit splat in every pixel.

## Splats on meshes

A second map, the transmittance, holds the fraction of the light that the splats let through to the mesh surface nearest to the light (T key). When the maps are rebuilt, the preprocess runs from the light with footprints only and one pair per visible splat, then the scan and duplicate passes write the list of those splats. There is no sort.

Each splat in the list is drawn as a quad over its bounding box in the map, at the depth of its peak (or center, with O) seen from the light. The depth is computed at the corners of the quad and interpolated: exactly for a directional light, closely for a spot light. It is pushed away from the light by the bias, which keeps splats that touch a surface facing the light from shadowing it. On surfaces turned more than about 27 degrees from the light, the slope offset of the depth pass is larger than that bias, so such splats can still shadow them; there the light arrives at a grazing angle and is weak anyway.

The stencil and depth tests keep only the fragments over a mesh and in front of it, so the texels without a mesh keep 1. The blending multiplies the texel by `1 - alpha` of each splat, so the map holds the product over the splats in front of the mesh, in any order: a translucent shadow map.

The mesh shader scales its light by the depth test times the transmittance, read with bilinear filtering. Since the texels without a mesh hold 1, the filter can only lighten the edge of a mesh as seen from the light.

In tests with a teapot behind the vase and its dried flowers, the texels without a mesh stay exactly 1, the splat pixels of the image do not change, and only the teapot gets darker.

## Mip filter

The 3DGS rasterizer adds 0.3 pixel² to the variance of every projected splat and keeps its peak opacity. A texel of the light map is often larger in world units than a pixel of the camera. In the map, this dilation makes thin splats, such as the stems of the dried flowers, cover too much, and the map becomes too dark around them. The light pass therefore scales the opacity of each splat by `sqrt(det(S) / det(S + 0.3 I))`, where S is its 2D covariance before the dilation. The dilated splat then keeps the integral of the original one, as with the 2D filter of Mip-Splatting. The camera keeps the dilation of 3DGS, since the capture was trained with it.

With a directional light through the dried flowers, the filter cut the mean error over the teapot, against an 8192x8192 map without the filter, from 0.020 to 0.009 (from 0.14 to 0.06 near shadow edges). With solid occluders it changes almost nothing.

## Splats on splats

With L on, the splats also shadow each other. They are drawn from the light into a 1024x1024 splat map, without colors or meshes and with the Mip filter. L switches between two kinds of map, an exact reference, and a combination of them. The lookups in the maps take place where those of the mesh shadows do, per splat and pixel (R2) in the tile renderer and per splat (R0) in the quad renderer, and the two visibilities are multiplied. With exact at rest, both renderers use one value per splat. The meshes keep the transmittance map of T.

- **Iso-depth map:** treats the capture as a surface. The tile renderer keeps the depth where the transmittance falls below 0.5 (`ISO_T`), and a splat behind that depth is in shadow. The depths are linear view depths, compared in the shader at the 4 nearest texels and filtered (`textureGather`).
- **Deep opacity map:** treats the capture as a volume, with the method that Yuksel and Keyser developed for hair. The splats are drawn as quads in two passes, without a sort. The first pass finds the depth where the splats begin in each texel. The second adds the optical depth `-ln(1 - alpha)` of each splat to its layer and to all layers behind it. There are 8 layers in two RGBA16F images. Layer k is k times as large as the first one, whose size is the layer spacing, so with the default they cover 1.8 units. The transmittance at a splat is `exp(-sum)`, with the sum interpolated inside the layer, computed in the 4 nearest texels and then filtered. A splat behind the last layer uses the value of the last layer, as in the paper.
- **Exact reference:** for the comparison of the two maps. The splats are sorted into the tiles of a 4096x4096 view from the light. `reference.comp` then walks the list of one tile for each splat and multiplies `1 - alpha` of all splats in front of its mean, without the splat itself. The result is one value per splat, which scales the light on the splat in both renderers. It uses the splat bias, as the maps do. The splats are computed in steps of 65536, because Windows resets the GPU when one piece of work takes longer than two seconds. For 500 random splats and two lights, the values agree with products over all splats on the CPU within 0.0001.

  A splat model packs up to a million splats into a small space, which would fill a few tiles of the view with very long lists: with the three models, the reference took 7 to 9 s with a directional light. The view of the scene therefore leaves the models out, and each model gets a closer 4096x4096 view of its own. That view computes the splats of the model, with a bias scaled by its size (the maps do not scale it), and again those of the environment that it contains, which are all that the model can shadow. This takes 1.2 s. Against products along rays in world space, the values are within 0.008 on average, for splats of the models and of the ground behind them.
- **Exact at rest (the default):** the deep opacity map while the light or a splat model moves, and the exact reference once they and the splat bias have not changed for 0.25 s (`sceneRests` in `main.cpp`). The time does not count while the mouse holds one of them. While something moves, the tile renderer looks the map up once per splat (R0), so the lookups cost little and only the rebuild of the map remains. When it stops, the program pauses for the computation of the reference.

In the paper, the layers start at the first strand of hair. A capture also contains faint splats that float above the surfaces. If those start the layers, the surfaces lie behind the last layer and turn dark: with a sun at 45 degrees, only 2% of the light reached the grass on the far side of the table, against 40% with the iso-depth map. The layers therefore start at the first splat with an alpha of at least 0.1 in that texel, which gives 36%. With a limit of 0.5, light leaks through the table top.

Against the exact reference, limits from 0.02 to 0.3 and spacings from 0.025 to 0.2 units were compared under three lights. The limit of 0.1 with a spacing of 0.05 has the smallest mean error, or one within 0.002 of it, for all three. Texels without such a splat have no layers, and the splats there stay lit. With the lights tested, at most 0.2% of the visible pixels lie on such a texel where the fainter splats block more than 10% of the light.

A spot light sees its cone, widened by one degree. A directional light sees the middle of the scene, a square around the 80% of the splats nearest to the center, with a depth range that covers the whole scene. The splats outside the map stay lit. In an enclosed scene, the splats toward a directional light that are farther than twice that radius cast no shadows, because they show the captured sky.

The map is rebuilt only when the light or a splat model moves or turns, or when one of these settings changes: the type of the light, its cone, the method, the layer spacing (deep opacity map) or the splat bias (exact reference). A rebuild of the iso-depth map takes 11 to 12 ms with a directional light and 7 ms with a spot light, and one of the deep opacity map 8 to 12 ms. If the pairs of the light view do not fit in the sort buffers, the buffers grow and the map is rendered again.

## Splat bias

A surface in the capture is a layer of overlapping splats, and those at the back would be in the shadow of those in front. Before a lookup in either map, a point therefore moves toward the light by a fixed distance. Seen from a spot light over the table, the transmittance falls from 0.9 to 0.1 within 0.08 units (median). For directional lights over the whole garden, the median is 0.3 to 0.9 units, since most of it is vegetation.

Without the bias, 38% of the light on the sunny table top is lost to false shadows with the iso-depth map. With 0.06 units it is 4%, with 0.12 units 1%, and on the grass 13% and 5%. The default is 0.1. The shadow of the table on the paving is the same at every bias up to 0.24.

## Accuracy

The [table in the README](README.md#accuracy) compares the two maps with the exact reference. Most of the error is in the splats that get between 10% and 90% of the light. Splats in full light or full shadow are right within 0.04 on average, except in the bush, where lit splats are 0.08 off. The deep opacity map gains least with the low sun. There, 18% of the splats lie behind its last layer although light reaches them, and they are too dark by 0.27 on average. This is the known weakness of a fixed number of layers. The flatness of the splats makes no difference. With 2048x2048 texels, the mean errors fall by at most 0.004, and the iso-depth map takes 12 to 16 ms to rebuild.

## Other methods, measured and removed

Alpha clip and hashed shadows also filled the map. They were compared over the teapot with an 8192x8192 translucent map without the Mip filter, in four scenes.

Alpha clip counts a splat as opaque where its alpha reaches a threshold and as absent elsewhere, as game engines do. It is biased: with a teapot sunk into a bush, its mean error is 0.15 to 0.42 for thresholds of 0.2 to 0.6, against 0.003 for the translucent map.

Hashed shadows take the mean of N binary maps, in which a splat blocks the light where a hash of the splat, the texel and the map is below its alpha. They are unbiased, but their noise falls only as `1/sqrt(N)`: with 64 maps their error in the bush is still 0.018, and the map takes 1.5 to 2 times as long to build.

## Cost of a rebuild

With the teapot behind the vase, a rebuild takes 4.5 to 6.5 ms. About 1.6 to 1.8 ms of it is the projection from the light; the rest is the rasterization of the quads, which are large at the resolution of the map. A fragment shader that discards everything takes as long, and without the stencil the quads take 11.6 ms instead of 3.1 ms. Moving a spot light in every frame adds about 2.6 ms to the frame time at 1080p.

## Views of the shadows

The shadow mask shows the fraction of the light that reaches each visible surface: the depth test times the transmittance on the meshes, and the visibility from M and L (R2 or R0) on the splats. It does not include the falloff or the angle to the light. The splats blend over the black background, so pixels that they do not cover fully look gray. The three views of the light maps show the 2048x2048 maps as a square in the middle of the image, with the texels without a mesh in dark blue:
- **Depth of the meshes:** from blue, the nearest point of the bounding sphere of the meshes, to red, its farthest point. A sampler object reads the map without the comparison.
- **Transmittance of the splats:** from black (no light passes) to white.
- **Difference from the reference:** the transmittance minus a translucent map at 8192x8192, times 4, in red where the map lets more light through than the reference and in green where it lets less. The reference uses the Mip filter and the peak depth, with the same light camera and the same depth offsets in world units as the 2048x2048 map. The difference therefore shows what the resolution and the depth choice of the map change.

  The reference is created the first time the view is shown with a light map (577 MB of GPU memory) and rebuilt when an object or the bias changes. A rebuild takes about 57 ms with the teapot behind the vase and a spot light, and 32 ms with a directional light; while a teapot moves in this view, a frame takes about 45 ms. Averaged over the teapot, the 2048x2048 map differs from this filtered reference by 0.001 with the spot light behind the vase, and by 0.005 with a directional light through the dried flowers.

The two views of the splat map show its 1024x1024 texels in the same square. The first is the depth of the iso-depth map, or the depth where the layers start, from blue to red. For a spot light the colors cover 3 times its reach, and for a directional light a range around the scene center. Texels without such a depth are dark blue. The second is the transmittance of all splats in the deep opacity map. The iso-depth map holds only a depth, so there it is black behind a surface and white elsewhere. Both views are black with L off, with the exact reference, and with exact at rest once the light rests.

## Limits

- The normals of the splats are noisy where the Gaussians are not flat (grass, bushes). The normals and flatness views show this.
- Baked shading of the capture stays in the colors.
- The meshes are not antialiased.
- At a silhouette, the shading normal can face the light where the surface does not. The shadow test darkens such single pixels, which would otherwise be lit.
- The teapot is open around its lid, so the inside seen through the gap is dark.
- With L off, the splats do not shadow each other, so the shadow of a teapot on the table also reaches the ground under the table.
- A directional light low over the garden reaches the teapots through the hedges and the house, which the capture contains up to its bounds, so a teapot there is almost fully in shadow.
