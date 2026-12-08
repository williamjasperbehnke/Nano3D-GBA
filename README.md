# Nano3D

Nano3D is a Blender-inspired 3D modelling and animation app for the Game Boy Advance. It brings object and mesh editing, face materials, and keyframe animation to the GBA’s D-pad and buttons. It runs from a cartridge ROM at 240 × 160 and starts in a sample scene with a cube, cone, and sphere. The latest valid cartridge save opens automatically on subsequent boots.

![Nano3D running in mGBA. The selected teal cube is outlined in orange, with the tools on the left and scene hierarchy on the right.](examples/viewport.png)

[![Watch the Nano3D demo on YouTube. The thumbnail reads “3D Modeling on a GBA” and shows Aster Interceptor in the animation timeline.](examples/nano3d-youtube-thumbnail.png)](https://youtu.be/Oy-pJVyVji8)

The recording builds and saves a six-part roadster, demonstrates vertex and edge tools on a cube, and inspects Aster Interceptor from several angles. At **2:38** it selects both wings with **R + A**, moves them together, and restores both with one Undo. At **2:52** it keyframes both wings together and plays the loop. At **3:09** it opens Aster's full flight loop. The video shows the GBA framebuffer at 4× scale.

## Run and build

Open [Nano3D.gba](Nano3D.gba) in a GBA emulator or copy it to a GBA flash cartridge that supports 32 KiB SRAM saves. If your cartridge asks for a save type, select **SRAM / 32 KiB**. The ROM uses the standard GBA cartridge header and requires no external assets.

To build, install devkitARM, libtonc, and devkitPro's GBA tools, including `gbafix`. The Makefile defaults to `/opt/devkitpro` and accepts `DEVKITPRO` and `DEVKITARM` overrides. C++ source files are in `src/` and headers are in `include/`.

```sh
make
```

Run `make test` with Python 3.10+, a host C compiler, and the mGBA development headers and library. Set `MGBA_PREFIX` to the mGBA installation prefix if needed. The test drives the built ROM through normal GBA button input, checks cartridge SRAM and exported OBJ/MTL, and measures viewport flips while orbiting a 288-triangle scene. To keep screenshots and SRAM files from a test run, use `python3 tools/smoke.py --keep build/smoke`. To re-record the demo, install FFmpeg with libx264, then run `python3 tools/record_demo.py examples/nano3d-demo.mp4`.

## Controls

| GBA input | Action |
| --- | --- |
| D-pad | Move the crosshair. Hold a direction to move faster. In menus, move through items. |
| A | Pick under the crosshair, choose a tool, or confirm a modal step. |
| R + A | In Object mode, add or remove the object under the crosshair or on the highlighted Scene row. |
| B | Clear selection, go back in a menu, or cancel a preview. |
| Select | Switch between Object mode and the last mesh selection type. The first mesh mode is Face. |
| Start | Open the context menu. Left and Right switch between **Tools**, **Scene**, **View**, and **File**. |
| L + D-pad | Orbit the camera. |
| R + D-pad | Pan the camera. |
| L + R + Up / Down | Zoom in / out. Camera distance ranges from 1.25 to 64 units. |

The crosshair can reach the toolbar and hierarchy. Press A on a toolbar button or scene row to use it. To hide or reveal a part, select it in **Scene** and choose **Hide active object** or **Show active object** from the same tab. Hidden objects are marked **H** in the hierarchy, stay available in the Scene list, and are skipped by viewport picking. Visibility changes can be undone. The **View** tab controls shading, projection, floor grid, toolbar, hierarchy, fullscreen, axes, and diagnostics. **Axes** toggles the viewport’s colored world axes, transform gizmo, and compass together. The floor grid has its own toggle. The floor grid uses wider spacing as you zoom out. In fullscreen, the bottom bar shows camera and tool controls. Start opens the same menu.

| Solid perspective | Orthographic wireframe |
| --- | --- |
| <img src="examples/roadster-solid.png" width="360" alt="The six-part roadster in a fullscreen solid perspective viewport"> | <img src="examples/roadster-wireframe.png" width="360" alt="The same roadster in orthographic wireframe, showing the cabin, chassis, and wheel geometry"> |

### Modelling tools

1. To start from scratch, use **File → New Empty Scene**, then **Tools → Add Primitive**. New primitives start near the camera target on the floor.
2. In Object mode, pick an object in the viewport or **Scene** tab. Use **Tools** to duplicate, delete, or transform it.
3. For mesh edits, press Select, then choose **Tools → Selection Type** for Vertex, Edge, or Face mode. In Vertex mode, A toggles a vertex. Mark two vertices to enable **Merge 2 Vertices**. Wireframe makes back-facing geometry available for picking.
4. In Face mode, pick a face to extrude it outward by half a unit, subdivide it with a center vertex, or assign a material. The extruded cap stays selected. Use Move to position it precisely. **Delete edge and faces** removes the polygons that share the edge. On a cube it opens two sides, exposing the remaining interior faces. Undo restores the edge and faces. Deleting a vertex removes its incident faces. Any loose vertices can still be edited in Vertex mode.
5. For Move, Rotate, or Scale, choose an axis with **Left for X**, **Right for Y**, or **Up for Z**, then press A to lock it. Up/Right increase the value and Down/Left decrease it. Hold R for finer steps or L for coarser steps. A applies, B cancels, and Select returns to axis choice. Object translations use world axes, object rotations edit XYZ Euler angles, and object scales use local axes. Object scaling holds the object origin fixed. On an off-center mesh, the geometry can appear to shift as it scales around that origin. Mesh transformations use local axes and the selection center as pivot.

Undo and redo cover geometry, material, and object changes. Camera movement and selection navigation are immediate. The hierarchy displays the active transform property in Object mode and the selection's local center in Mesh mode.

| Face extrusion, subdivision, and material | Edge selection |
| --- | --- |
| <img src="examples/face-tools.png" width="360" alt="Face mode on a cube with an extruded and subdivided cap and a material assigned to one triangle"> | <img src="examples/edge-selection.png" width="360" alt="Edge mode highlighting one edge of a solid cube in orange"> |

### Edit multiple objects

Use **R + A** to toggle objects in the viewport, the docked hierarchy, or **Start → Scene**. The Scene menu stays open so you can mark several rows in one pass. **A** selects a single object and **B** in the viewport clears the selection. When several objects are selected, the active object has a gold outline in solid view and the others have orange outlines.

![Both Aster wings are outlined in the viewport and marked in the scene hierarchy. The header shows two selected objects.](examples/multi-selection.png)

Open **Tools** to move, rotate, scale, duplicate, or delete the selection. Move shifts the visible objects together. Rotate and Scale apply the same adjustment about each object's own origin. Duplicate copies all selected visible objects if the scene has room for all of them. In the **Scene** menu, **Hide Selected** hides the group and **Show Selected** brings it back. Delete also works on selected hidden objects.

Each group edit takes one Undo or Redo. Mesh editing uses the active object. Cartridge saves preserve the edits and the active object. The additional selections are session-local.

## Object animation

In Object mode, open **Start → Tools → Animation Timeline**. To try a complete loop, open **Start → File → Open Animated Aster**. All six parts of the interceptor move together through a banking maneuver.

| GBA input | Timeline action |
| --- | --- |
| Left / Right | Scrub one frame at a time. Hold to keep stepping. |
| Up / Down | Cycle through visible objects. |
| Select | Set a keyframe at the playhead for each selected visible object. |
| A | Play or pause. |
| Start | Pause and open tools for posing, keyframes, undo, redo, and saving. |
| B | Return to the scene editor and its base poses. |
| L / R / L + R + D-pad | Orbit, pan, and zoom as in the scene editor. |

Select a visible object, press Select on frame 1 to key its starting pose, then scrub forward and choose **Move Pose**, **Rotate Pose**, or **Scale Pose** from the timeline menu. Use the same axis controls as in Object mode. Confirm with A to key the edited pose. Orange marks show that object's keys on the track.

To key several objects together, select them before opening the timeline. Pose tools, **Set Keyframe**, and **Remove Keyframe** then apply to the selected visible objects. The timeline shows the active object's track. Up or Down returns to a single selection when it picks another object.

| Frame 1 with both wings keyed | Frame 16 with both wings scaled along X |
| --- | --- |
| <img src="examples/timeline-frame-1.png" width="360" alt="Animation timeline at frame 1 with two wings selected and one starting keyframe per wing"> | <img src="examples/timeline-frame-16.png" width="360" alt="Animation timeline at frame 16 with the wings extended and two keyframes per wing"> |

Each object has up to eight keys in a shared 60-frame loop at 15 frames per second. Position and scale interpolate linearly. Each rotation axis follows the shortest turn. Playback interpolates from the last key back to the first. An object with one key holds that pose, and an object with no keys keeps its base pose.

## Save, load, and export

Use **File → Save to Cartridge** or **Save to Cartridge** in the timeline menu. **Load from Cartridge** replaces the current scene after confirmation. **Open Sample Scene** restores the built-in sample. A save includes object transforms, animation keys, per-face materials, the active object, object visibility, and the camera, shading, grid, and axis settings. The undo history is session-local. Existing version 1 saves still load. Older saves that used a camera distance beyond 64 units load at the new limit. Scenes with animation keys save in version 2 and require an animation-capable ROM.

For emulators, first let the emulator flush cartridge SRAM to disk, which usually happens when closing the game. Use the raw `.sav` or `.srm` cartridge file. For hardware, copy the SRAM file from the flash cartridge or save dumper.

```sh
python3 tools/export_obj.py Nano3D.sav model.obj
```

The exporter reads the newest valid scene and writes `model.obj` plus `model.mtl`. Keep both files together. Import the OBJ as Z-up in Blender. Object transforms are baked into vertex coordinates, objects stay separate, and the export retains triangles, quads, and per-face materials. It includes hidden meshes so viewport visibility does not remove model data from an export. The [sample save](examples/sample.sav) and its [OBJ](examples/sample.obj) and [MTL](examples/sample.mtl) are included.

The OBJ contains a single static pose. By default it uses the base pose. Pass a frame number from 1 to 60 to export an evaluated animation frame.

```sh
python3 tools/export_obj.py Nano3D.sav pose.obj --frame 16
```

## Aster Interceptor showcase

Open **Start → File → Open Aster Interceptor** to inspect an original low-poly spacecraft. Aster has a tapered hull, a faceted canopy, swept wings with tail fins, and twin engines with recessed nozzles. Its six meshes are individually editable and use 528 triangles across 264 quads. Select a part in the hierarchy to start editing. The model opens with the axes and floor grid hidden for a clear view.

![Aster Interceptor in the Nano3D viewport, with swept blue wings, a white hull, and gold accents.](examples/aster-interceptor.png)

Use the standalone [cartridge save](examples/aster-interceptor.sav) or import the [OBJ](examples/aster-interceptor.obj) with its [MTL](examples/aster-interceptor.mtl). The authored mesh is in [showcase.cpp](src/showcase.cpp).

## Bastion Walker showcase

Choose **Start → File → Open Bastion Walker** to inspect a detailed survey robot. Its six objects include four separately selectable legs with layered feet and armored joints, a chassis with a segmented cockpit and rear vents, and a tilted radar dish. The feet, shanks, and knees use continuous shells. The scene has **1,112 triangles** across 556 quads. Every part fills its vertex pool, so a topology edit that adds vertices requires freeing some first.

![Bastion Walker in Nano3D, with an amber chassis, cyan windows and radar, and four mechanical legs.](examples/bastion-walker.png)

Reopen the built-in showcase to load the revised geometry, or load the standalone [save](examples/bastion-walker.sav) or import the [OBJ](examples/bastion-walker.obj) with its [MTL](examples/bastion-walker.mtl). The authored mesh is in [walker.cpp](src/walker.cpp).

## Deep Space Nine showcase

Choose **Start → File → Open Deep Space Nine** for a low-poly recreation of the station from *Star Trek*. The docking ring, habitat ring, and operations core are independently editable. The three remaining objects each contain an upper pylon, a lower pylon, and a spoke connecting the rings. The model uses 540 vertices and 1,052 triangles. [Studio model reference](https://www.startrek.com/news/first-look-official-starships-collections-deep-space-9)

![Deep Space Nine in Nano3D, with two concentric rings, a central operations tower, and three pairs of curved docking pylons.](examples/deep-space-nine.png)

Load the [cartridge save](examples/deep-space-nine.sav) or import the [OBJ](examples/deep-space-nine.obj) with its [MTL](examples/deep-space-nine.mtl). The geometry is generated in [deep_space_nine.cpp](src/deep_space_nine.cpp).

## Architecture and limits

- **Rendering** uses fixed-point camera and object transforms, a 256-step sine lookup table, near-plane clipping, backface culling for closed meshes, per-pixel depth testing, flat lighting, and scanline rasterization. Open surfaces such as planes render and can be picked from either side. Perspective keeps the vertical field of view consistent as panels open and fullscreen changes the viewport size. Solid-mode object and face outlines follow visible pixels. Solid-mode face and edge guides use those same depth-tested fragments. Selected faces retain their assigned material color. Screen drawing uses ARM routines in IWRAM, aligned halfword or word writes, and both Mode 4 VRAM pages. A cached base frame keeps cursor and menu redraws independent of 3D scene complexity. World-space geometry and lighting are cached across camera moves.
- **Geometry** uses six preallocated indexed meshes, each with up to 96 vertices and 144 faces. Object origins and the camera target can reach roughly ±64 world units per axis. Faces have three or four corners and one of 16 materials. Edges are derived from faces. Undo uses a ring of 24 object snapshots. A group edit uses one snapshot per affected object and is restored or evicted as a unit. Edits that exceed a mesh limit leave the mesh intact.
- **Memory** uses about 244 KiB of EWRAM for the scene, rendering pools, caches, save staging, and undo. The ROM is about 79 KiB. View diagnostics show the render rate, source and submitted triangle counts, and reserved working memory. Performance depends on coverage, clipping, and the number of visible edges.
- **Occlusion** uses a 16-bit depth buffer with reciprocal depth in perspective and linear depth in orthographic view. It reuses the frame cache as temporary storage and works in strips when the viewport is wider. Exactly coplanar faces can tie at the buffer’s precision. Edit overlays are drawn above the filled scene. Quads are intended for simple low-poly surfaces. Strongly twisted or self-intersecting faces may render differently after export.
- **Topology** includes faces, derived edges, and loose vertices. Subdivision adds a face-center fan without splitting neighboring edges. Extruding a standalone face creates a bottom cap. There are no UVs, texture maps, or smooth normals.
- **Cartridge format** uses two 16 KiB slots in 32 KiB SRAM. Each little-endian header holds the `N3DS` signature, format version, header size, generation, payload size, and payload CRC-32. The payload stores the camera and scene flags, followed by populated object records. Each object record contains its slot, primitive ID, counts, nine fixed-point transform words, vertex triples, and variable-length face indices. Version 2 appends a key count and each key's frame index and nine transform words. Scenes with no keys use version 1. A save verifies the inactive slot before committing its signature. Both loaders can fall back to the previous valid slot.
