#!/usr/bin/env python3
"""Exercise the built retail Nano3D ROM through mGBA's input and SRAM interfaces."""

from __future__ import annotations

import argparse
from pathlib import Path
import os
import shlex
import struct
import subprocess
import sys
import tempfile
import zlib

from export_obj import (FORMAT_VERSION, HEADER, MAX_DISTANCE, MAX_PAYLOAD, PROJECT_BANK_SIZE, PROJECT_SLOTS,
                        at_frame, read_scene, sine, world)

ROOT = Path(__file__).resolve().parents[1]
A, B, SELECT, START, RIGHT, LEFT, UP, DOWN, R, L = (1 << bit for bit in range(10))


class Game:
    def __init__(self, directory: Path):
        self.directory = directory
        self.commands = []

    def run(self, count: int, keys: int = 0):
        self.commands.append(f"run {count} {keys:x}")

    def tap(self, keys: int, repeat: int = 1):
        for _ in range(repeat):
            self.run(5, keys)
            self.run(8)

    def nudge(self, direction: int, repeat: int):
        for _ in range(repeat):
            self.run(1, direction)
            self.run(5)

    def menu(self, tab: int = 0, row: int = 0):
        self.tap(START)
        self.tap(RIGHT, tab)
        self.tap(DOWN, row)
        self.tap(A)

    def file(self, row: int):
        self.menu(tab=3, row=row)
        if row != 0:
            self.tap(DOWN)
            self.tap(A)
            self.run(24)

    def bundle(self, index: int):
        self.menu(tab=3,row=3)
        self.run(90)
        self.tap(RIGHT,index)
        self.tap(A)
        self.tap(DOWN)
        self.tap(A)
        self.run(24)

    def shot(self, name: str):
        self.commands.append(f"shot {self.directory / (name + '.ppm')}")

    def project_picker(self, row: int, slot: int = 0, timeline: bool = False):
        self.menu(tab=0 if timeline else 3,row=row)
        self.run(55)
        self.tap(RIGHT,slot)

    def load(self, slot: int = 0):
        self.project_picker(1,slot)
        self.tap(A)
        self.tap(DOWN)
        self.tap(A)
        self.run(28)

    def save_to(self, slot: int = 0, occupied: bool = True, timeline: bool = False):
        self.project_picker(7 if timeline else 0,slot,timeline)
        self.tap(A)
        if occupied:
            self.tap(DOWN)
            self.tap(A)
        self.run(24)

    def save(self, name: str, slot: int = 0):
        self.save_to(slot)
        self.commands.append(f"save {self.directory / (name + '.sav')}")

    def scene(self, name: str):
        return read_scene((self.directory / (name + ".sav")).read_bytes())

    def execute(self, runner: Path, sram: Path | None = None):
        command = [str(runner), str(ROOT / "Nano3D.gba")]
        if sram is not None:
            command.append(str(sram))
        result = subprocess.run(command, input="\n".join(self.commands) + "\n", text=True,
                                capture_output=True, check=True, cwd=self.directory)
        self.commands.clear()
        return result.stdout


def build_runner() -> Path:
    output = ROOT / "build" / "mgba_runner"
    candidates = ("/opt/homebrew", "/usr/local", "/usr")
    default = next((p for p in candidates if Path(p, "include/mgba/flags.h").exists()), "/usr")
    prefix = Path(os.environ.get("MGBA_PREFIX", default))
    cc = shlex.split(os.environ.get("CC", "cc"))
    subprocess.run(cc + ["-O2", "-Wall", "-Wextra", "-I" + str(prefix / "include"),
                        "-L" + str(prefix / "lib"), str(ROOT / "tools/mgba_runner.c"),
                        "-lmgba", "-o", str(output)], check=True)
    return output


def workflow(runner: Path, directory: Path):
    game = Game(directory)
    game.run(100)
    game.shot("viewport")
    game.commands.append(f"save {directory / 'sample.sav'}")  # Project 1 is seeded at boot.
    game.file(2)
    game.menu(row=3)
    game.tap(A)  # Add cube.
    game.menu()  # Move.
    game.tap(LEFT)
    game.tap(A)
    game.tap(UP)
    game.tap(A)
    game.menu(row=6)  # Undo translation.
    game.menu(row=7)  # Redo translation.
    game.menu(row=1)  # Rotate preview, then cancel.
    game.tap(UP)
    game.tap(A)
    game.tap(UP)
    game.tap(B)
    game.tap(SELECT)  # Face mode.
    game.tap(A)
    game.menu(row=4)  # Extrude.
    game.menu(row=5)  # Subdivide the displaced cap.
    game.menu(row=6)  # Material palette.
    game.tap(DOWN, 2)
    game.tap(A)
    game.menu(row=8)  # Undo material.
    game.menu(row=9)  # Redo material.
    game.shot("edited")
    game.save("edited")
    game.file(2)
    game.load()  # Load through the cartridge browser.
    game.save("loaded")
    game.commands.append("reset")
    game.run(80)
    game.save("rebooted")
    game.tap(START)
    game.tap(RIGHT, 2)
    game.shot("view-menu")
    game.tap(A)  # Wireframe.
    game.menu(tab=2, row=1)  # Orthographic.
    game.menu(tab=2, row=5)  # Fullscreen.
    game.run(35, L | RIGHT)
    game.run(12, R | UP)
    game.run(20, R | L | DOWN)
    game.run(12)
    game.shot("fullscreen-wire")
    game.save("viewed")
    game.execute(runner)

    sample, edited = game.scene("sample"), game.scene("edited")
    assert [mesh.kind for mesh in sample.meshes] == [0, 5, 4], sample
    assert len(edited.meshes) == 1, edited
    cube = edited.meshes[0]
    assert cube.position == (32, 0, 256), cube.position
    assert cube.angle == (0, 0, 0), cube.angle
    assert len(cube.vertices) == 13 and len(cube.faces) == 13, cube
    assert sum(face.material == 9 for face in cube.faces) == 1, cube.faces
    assert sum(len(face.indices) == 3 for face in cube.faces) == 4, cube.faces
    assert game.scene("loaded").meshes == game.scene("rebooted").meshes == edited.meshes
    viewed = game.scene("viewed")
    assert viewed.flags & 3 == 3 and viewed.target != edited.target and viewed.camera != edited.camera
    assert viewed.meshes == edited.meshes

    damaged = bytearray((directory / "rebooted.sav").read_bytes())
    newest = game.scene("rebooted").offset
    damaged[newest + 20] ^= 1
    assert read_scene(damaged).sequence == game.scene("loaded").sequence
    (directory / "damaged.sav").write_bytes(damaged)
    game.run(50)
    game.save("fallback")
    game.execute(runner, directory / "damaged.sav")
    assert game.scene("fallback").meshes == edited.meshes

    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "rebooted.sav"), str(directory / "model.obj")], check=True)
    obj = (directory / "model.obj").read_text()
    mtl = (directory / "model.mtl").read_text()
    assert obj.count("\nv ") == obj.count("\nf ") == 13
    assert "\nv -0.87500000 -1.00000000 0.00000000\n" in obj
    assert "\nusemtl Sky\n" in obj and "\nnewmtl Sky\n" in mtl
    assert obj.startswith("# Nano3D scene ") and "\nmtllib model.mtl\n" in obj
    print("Verified creation, modal apply/cancel, undo/redo, extrusion, subdivision, material, "
          "SRAM load/reset/fallback, camera controls, and OBJ/MTL export.")


def mesh_and_capacity(runner: Path, directory: Path):
    game = Game(directory)
    game.run(50)
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.tap(SELECT)
    game.menu(row=3)
    game.tap(DOWN)  # Face -> Vertex, wrapping the mode list.
    game.tap(A)
    game.tap(A)  # Pick the near top corner under the cursor.
    game.nudge(LEFT, 10)
    game.nudge(UP, 6)
    game.tap(A)
    game.menu(row=4)  # Merge the two marked corners.
    game.save("merged")
    game.menu(row=6)  # Undo merge.
    game.menu(row=3)
    game.tap(DOWN)  # Vertex -> Edge.
    game.tap(A)
    game.nudge(RIGHT, 5)
    game.nudge(DOWN, 3)
    game.tap(A)
    game.menu(row=4)  # Delete the edge and its two incident faces.
    game.save("edge-deletion")

    game.file(2)
    for kind in range(6):
        game.menu(row=3)
        game.tap(DOWN, kind)
        game.tap(A)
    game.menu(row=3)  # An attempted seventh object leaves the scene intact.
    game.save("primitives")
    game.menu(row=5)  # Delete selected sphere.
    game.menu(tab=1)  # Select the cube from the hierarchy.
    game.menu(row=4)  # Duplicate the cube into the vacated slot.
    game.save("duplicated")
    game.menu(row=1)  # Rotate the duplicate around Z.
    game.tap(UP)
    game.tap(A)
    game.tap(UP)
    game.tap(A)
    game.menu(row=2)  # Scale the duplicate along local X.
    game.tap(LEFT)
    game.tap(A)
    game.tap(UP)
    game.tap(A)
    game.save("transformed")
    game.execute(runner)

    merged = game.scene("merged").meshes[0]
    assert len(merged.vertices) == 7 and (-256, 0, 256) in merged.vertices, merged
    edge = game.scene("edge-deletion").meshes[0]
    assert len(edge.vertices) == 8 and len(edge.faces) == 4, edge
    primitives = game.scene("primitives").meshes
    assert [mesh.kind for mesh in primitives] == list(range(6))
    assert [len(mesh.faces) for mesh in primitives] == [6, 1, 5, 24, 16, 32]
    duplicated = game.scene("duplicated").meshes
    assert [mesh.kind for mesh in duplicated] == [0, 1, 2, 3, 4, 0]
    assert duplicated[-1].faces == duplicated[0].faces
    assert duplicated[-1].position != duplicated[0].position
    final = game.scene("transformed").meshes[-1]
    assert final.angle == (0, 0, 4) and final.scale == (272, 256, 256), final
    assert final.position == duplicated[-1].position, (duplicated[-1].position, final.position)
    print("Verified axis rotation and scaling, vertex picking and merge, edge picking and deletion, six primitives, "
          "object limits, hierarchy selection, duplication, and deletion.")


def save_fixture(payload: bytes) -> bytes:
    prefix = struct.pack("<HHII",FORMAT_VERSION,HEADER.size|(1<<8),1,len(payload))
    record = b"N3DP" + prefix + struct.pack("<I",zlib.crc32(payload,zlib.crc32(prefix))) + payload
    return record.ljust((PROJECT_SLOTS+1)*PROJECT_BANK_SIZE,b"\xff")


def project_slots(runner: Path, directory: Path):
    # Each mesh uses its entire allocation, including eight animation keys.
    payload = bytearray(struct.pack("<6h4B",0,0,0,0,0,2250,255,8,6,0))
    pose = struct.pack("<9h",0,0,0,0,0,0,256,256,256)
    quad = struct.pack("<I",(3<<21)|(2<<14)|(1<<7))
    for i in range(6):
        payload += bytes((i|128,0,96,144)) + pose + bytes(96*6)
        payload += quad*144 + bytes((8,))
        for frame in range(8):
            payload += bytes((frame,)) + pose
    fixture = directory / "full-project.sav"
    fixture.write_bytes(save_fixture(payload))
    original = read_scene(fixture.read_bytes())

    game = Game(directory)
    game.run(65)
    game.menu(tab=3,row=0)  # Save to cartridge.
    game.run(55)
    game.tap(R)
    game.tap(A)  # Empty Project 2 should save directly.
    game.run(35)
    game.commands.append(f"save {directory / 'two-full-projects.sav'}")
    game.bundle(0)
    game.save("project-two-aster",slot=1)

    game.menu(tab=3,row=0)
    game.run(55)
    game.tap(A)  # Existing Project 1 requires confirmation.
    game.tap(A)  # Keep editing.
    game.tap(START)
    game.commands.append(f"save {directory / 'project-overwrite-cancel.sav'}")
    game.load()
    game.save("project-one-opened")
    game.load(1)
    game.save("project-two-opened",slot=1)
    game.menu(tab=3,row=0)
    game.run(55)
    game.tap(A)
    game.tap(DOWN)
    game.tap(A)
    game.run(45)
    game.commands.append(f"save {directory / 'project-overwrite-confirmed.sav'}")
    game.execute(runner,fixture)

    full = (directory / "two-full-projects.sav").read_bytes()
    assert read_scene(full,1).meshes == read_scene(full,2).meshes == original.meshes
    assert read_scene(full).project == 2
    updated = (directory / "project-two-aster.sav").read_bytes()
    assert (directory / "project-overwrite-cancel.sav").read_bytes() == updated
    assert read_scene(updated,1).meshes == original.meshes and len(read_scene(updated,2).meshes[0].keys) == 4
    assert game.scene("project-one-opened").project == 1
    assert game.scene("project-one-opened").meshes == original.meshes
    aster = read_scene(updated,2).meshes
    assert game.scene("project-two-opened").project == 2 and game.scene("project-two-opened").meshes == aster
    replaced = (directory / "project-overwrite-confirmed.sav").read_bytes()
    assert read_scene(replaced).project == 1
    assert read_scene(replaced,1).meshes == read_scene(replaced,2).meshes == aster

    corrupted = bytearray(updated)
    newest = read_scene(updated)
    corrupted[newest.offset+7] ^= 3  # Even a project-number change fails the checksum.
    damaged = directory / "project-update-damaged.sav"
    damaged.write_bytes(corrupted)
    assert read_scene(corrupted,2).meshes == original.meshes
    game.run(65)
    game.save("project-fallback",slot=1)
    game.execute(runner,damaged)
    fallback = game.scene("project-fallback")
    assert fallback.project == 2 and fallback.meshes == original.meshes

    obj = directory / "second-project.obj"
    subprocess.run([sys.executable,str(ROOT / "tools/export_obj.py"),str(directory / "project-two-aster.sav"),
                    str(obj),"--project","2"],check=True)
    assert "\no Hull_01\n" in obj.read_text()

    game.run(75)
    game.menu(tab=3,row=0)
    game.run(70)
    game.tap(L)  # Wrap left from Project 1 to Project 3.
    game.tap(A)
    game.run(90)
    game.commands.append(f"save {directory / 'three-full-projects.sav'}")
    game.execute(runner,directory / "two-full-projects.sav")
    result = (directory / "three-full-projects.sav").read_bytes()
    for project in range(1,PROJECT_SLOTS+1):
        scene = read_scene(result,project)
        assert scene.meshes == original.meshes
        assert HEADER.unpack_from(result,scene.offset)[1:5:3] == (FORMAT_VERSION,MAX_PAYLOAD)
    assert read_scene(result).project == 3
    print("Verified three full-size projects, slot switching, overwrite confirmation, and recovery.")


def near_clip(runner: Path, directory: Path):
    data = bytearray((directory / "rebooted.sav").read_bytes())
    scene = read_scene(data)
    offset = scene.offset
    _, _, _, _, length, _ = HEADER.unpack_from(data, offset)
    begin = offset + HEADER.size
    distance = 520
    struct.pack_into("<h", data, begin + 10, distance)
    seed = zlib.crc32(data[offset+4:offset+16])
    struct.pack_into("<I", data, offset + 16, zlib.crc32(data[begin:begin + length], seed))
    fixture = directory / "near-plane-input.sav"
    fixture.write_bytes(data)
    scene = read_scene(data)
    yaw, pitch, distance = scene.camera
    mesh = scene.meshes[0]
    depths = []
    for point in mesh.vertices:
        x, y, z = (axis - target for axis, target in zip(world(mesh, point), scene.target))
        along = (x * sine(yaw) + y * sine(yaw + 64)) >> 12
        depths.append(distance + ((along * sine(pitch + 64) - z * sine(pitch)) >> 12))
    assert any(min(depths[i] for i in face.indices) < 96 < max(depths[i] for i in face.indices)
               for face in mesh.faces)
    game = Game(directory)
    game.run(90)
    game.shot("near-plane-crossing")
    game.save("near-plane-roundtrip")
    game.execute(runner, fixture)
    ppm = (directory / "near-plane-crossing.ppm").read_bytes()
    pixels = ppm.split(b"\n", 3)[3]
    assert len(pixels) == 240 * 160 * 3
    rendered_teal = sum(g > 80 and g > r + 45 and abs(g - b) < 30
                        for r, g, b in zip(pixels[::3], pixels[1::3], pixels[2::3]))
    assert rendered_teal > 1000, rendered_teal
    assert game.scene("near-plane-roundtrip").camera[2] == distance
    print("Verified rendering and saving with mesh faces crossing the perspective near plane.")


def underside_and_wide_view(runner: Path, directory: Path):
    game = Game(directory)
    game.run(50)
    game.file(2)
    game.menu(row=3)
    game.tap(DOWN)  # Add a plane at the origin.
    game.tap(A)
    game.tap(SELECT)
    game.tap(A)
    game.menu(row=6)
    game.tap(DOWN, 6)  # Give the filled face a distinctive green material.
    game.tap(A)
    game.tap(SELECT)
    game.shot("plane-above")
    game.run(45, L | DOWN)
    game.run(20)
    game.shot("plane-below")
    game.tap(SELECT)
    game.tap(A)
    game.menu(row=6)  # The same face must remain selectable from underneath.
    game.tap(DOWN)
    game.tap(A)
    game.tap(SELECT)
    game.save("underside")

    game.menu(row=3)
    game.tap(A)  # Add a cube.
    game.menu()
    game.tap(LEFT)
    game.tap(A)
    game.run(330, L | UP)  # Move well outside the old 32-unit scene bound.
    game.run(10)
    game.tap(A)
    game.run(240, L | R | DOWN)
    game.run(20)
    game.shot("wide-scene")
    game.save("wide")
    game.commands.append("reset")
    game.run(70)
    game.save("wide-reloaded")
    game.execute(runner)

    for name in ("plane-above", "plane-below"):
        raw = (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]
        green = 0
        for y in range(34, 111):
            row = raw[(y * 240 + 38) * 3:(y * 240 + 178) * 3]
            green += sum(r < 100 and g > r + 35 and g > b + 12 and b > 60
                         for r, g, b in zip(row[::3], row[1::3], row[2::3]))
        assert green > 60, (name, green)
    underside = game.scene("underside")
    assert underside.camera[1] < 0 and underside.meshes[0].faces[0].material == 7
    wide = game.scene("wide")
    assert wide.camera[2] == MAX_DISTANCE and wide.meshes[1].position[0] > 8191, wide
    reloaded = game.scene("wide-reloaded")
    assert reloaded.camera == wide.camera and reloaded.meshes == wide.meshes
    print("Verified solid rendering and face editing below a plane, revised zoom limit, "
          "and wide-scene SRAM reload.")

def showcase_and_overlays(runner: Path, directory: Path):
    game = Game(directory)
    game.run(50)
    game.shot("axes-on")
    game.menu(tab=2, row=6)
    game.shot("axes-off")
    game.save("axes-hidden")
    game.commands.append("reset")
    game.run(65)
    game.shot("axes-reloaded")

    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.menu(tab=2, row=6)
    game.tap(SELECT)
    game.tap(A)
    game.shot("face-border")

    game.bundle(0)
    game.run(33, LEFT)
    game.run(155)
    game.shot("aster-front")
    game.save("aster-interceptor")
    game.commands.append("reset")
    game.run(80)
    game.save("aster-reloaded")
    game.run(150, L | RIGHT)
    game.run(140)
    game.shot("aster-orbit")
    game.execute(runner)

    def view_pixels(name: str):
        raw = (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]
        for y in range(33, 139):
            row = raw[(y * 240 + 35) * 3:(y * 240 + 181) * 3]
            yield from zip(row[::3], row[1::3], row[2::3])

    def reds(name: str):
        return sum(r > 230 and 65 < g < 135 and abs(g-b) < 16 for r,g,b in view_pixels(name))

    assert reds("axes-on") > 50 and reds("axes-off") == reds("axes-reloaded") == 0
    assert game.scene("axes-hidden").flags == 12  # Grid on, axes hidden.
    outlined = list(view_pixels("face-border"))
    amber = sum(r > 230 and 135 < g < 185 and b < 100 for r,g,b in outlined)
    teal = sum(g > 80 and g > r + 45 and abs(g-b) < 30 for r,g,b in outlined)
    assert 20 <= amber <= 120 and teal > 120, (amber, teal)

    aster = game.scene("aster-interceptor")
    assert aster.flags == 8 and [mesh.kind for mesh in aster.meshes] == [6, 7, 8, 8, 9, 9]
    assert sum(len(face.indices)-2 for mesh in aster.meshes for face in mesh.faces) == 528
    restored = game.scene("aster-reloaded")
    assert restored.meshes == aster.meshes and restored.flags == aster.flags
    destination = directory / "aster-interceptor.obj"
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "aster-interceptor.sav"), str(destination)], check=True)
    contents = destination.read_text()
    assert contents.count("\no ") == 6 and "\no Canopy_02\n" in contents
    print("Verified the face silhouette, independent axis visibility, and Aster's "
          "528-triangle SRAM and OBJ round trip.")

def visibility_and_walker(runner: Path, directory: Path):
    game = Game(directory)
    game.run(50)
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.run(140)
    game.shot("cube-visible")
    game.menu(tab=1, row=2)
    game.run(140)
    game.shot("cube-hidden")
    game.save("hidden")
    game.commands.append("reset")
    game.run(65)
    game.save("hidden-reloaded")
    game.tap(A)  # Picking at the hidden cube's origin should deselect it.
    game.save("hidden-unpicked")
    game.menu(tab=1)  # Hidden objects are still available in the Scene list.
    game.menu(tab=1, row=2)
    game.save("shown")
    game.menu(row=6)  # Undo the visibility change.
    game.save("hide-undo")
    game.menu(row=7)
    game.save("show-redo")

    game.bundle(1)
    game.run(155)
    game.shot("bastion-walker")
    game.save("bastion-walker")
    game.execute(runner)
    hidden, restored = game.scene("hidden"), game.scene("hidden-reloaded")
    assert hidden.meshes == restored.meshes and hidden.meshes[0].hidden
    assert game.scene("hidden-unpicked").active == 255
    assert not game.scene("shown").meshes[0].hidden
    assert game.scene("hide-undo").meshes[0].hidden
    assert not game.scene("show-redo").meshes[0].hidden

    def teal_pixels(name: str):
        raw = (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]
        count = 0
        for y in range(35, 118):
            row = raw[(y * 240 + 38) * 3:(y * 240 + 176) * 3]
            count += sum(g > 80 and g > r + 45 and abs(g - b) < 30
                         for r, g, b in zip(row[::3], row[1::3], row[2::3]))
        return count

    assert teal_pixels("cube-visible") > 120 and teal_pixels("cube-hidden") == 0
    walker = game.scene("bastion-walker")
    assert [mesh.kind for mesh in walker.meshes] == [10, 11, 12, 12, 12, 12]
    assert sum(len(face.indices)-2 for mesh in walker.meshes for face in mesh.faces) == 1112
    obj = directory / "bastion-walker.obj"
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "bastion-walker.sav"), str(obj)], check=True)
    assert obj.read_text().count("\nf ") == 556
    hidden_obj = directory / "hidden.obj"
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "hidden.sav"), str(hidden_obj)], check=True)
    assert hidden_obj.read_text().count("\nf ") == 6

    print("Verified object visibility, undo/redo, and Bastion's 1,112-triangle export.")

def depth_and_toolbar(runner: Path, directory: Path):
    # Two planes cover the same screen rectangle and pass through one another.
    # The nearer material changes halfway across each scanline.
    payload = bytearray(struct.pack("<6h4B", 0, 0, 0, 0, 0, 1400, 255, 9, 2, 0))
    for slot, material in enumerate((7, 2)):
        tilt = 160 if slot else -160
        payload.extend(struct.pack("<4B9h", slot, 1, 4, 1, 0, 0, 0, 0, 0, 0, 256, 256, 256))
        for x, y, z in [(-470, tilt, -340), (470, -tilt, -340),
                        (470, -tilt, 340), (-470, tilt, 340)]:
            payload.extend(struct.pack("<3h", x, y, z))
        payload.extend(struct.pack("<IB",(material<<28)|(3<<21)|(2<<14)|(1<<7),0))
    fixture = directory / "crossing-planes.sav"
    fixture.write_bytes(save_fixture(payload))

    game = Game(directory)
    game.run(85)
    game.shot("depth-ortho")
    game.menu(tab=2, row=1)
    game.shot("depth-persp")
    game.menu(tab=2, row=5)
    game.shot("depth-fullscreen")
    game.execute(runner, fixture)

    def rgb_at(name: str, x: int, y: int):
        pixels = (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]
        start = (240*y+x)*3
        return tuple(pixels[start:start+3])

    for shot, x_center, ys in (("depth-ortho", 108, (69, 91)),
                                ("depth-persp", 108, (69, 91)),
                                ("depth-fullscreen", 120, (69, 91))):
        for y in ys:
            lr, lg, lb = rgb_at(shot, x_center-18, y)
            rr, rg, rb = rgb_at(shot, x_center+18, y)
            assert lg > lr + 35 and lb > lr + 35, (shot, y, lr, lg, lb)
            assert rr > rg + 50 and rr > rb + 50, (shot, y, rr, rg, rb)

    # A single selected face must render exactly like the same selected
    # object, including where an unrelated face covers part of its outline.
    payload[12] = 0
    border_fixture = directory / "partially-occluded-face.sav"
    border_fixture.write_bytes(save_fixture(payload))
    game.run(80)
    game.shot("outline-object")
    game.tap(SELECT)
    game.tap(A)
    game.shot("outline-face")
    game.menu(tab=2, row=5)
    game.shot("outline-face-fullscreen")
    game.tap(SELECT)
    game.shot("outline-object-fullscreen")
    game.run(90, DOWN)
    game.run(30)
    game.shot("fullscreen-footer-after-cursor")
    game.execute(runner, border_fixture)

    def viewport_pixels(name: str, rect: tuple[int, int, int, int]):
        image = (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]
        x0, y0, x1, y1 = rect
        return b"".join(image[(y*240+x0)*3:(y*240+x1)*3] for y in range(y0, y1))

    for suffix, rect in (("", (35, 33, 181, 139)), ("-fullscreen", (0, 0, 240, 145))):
        face = viewport_pixels("outline-face" + suffix, rect)
        obj = viewport_pixels("outline-object" + suffix, rect)
        assert face == obj, f"selected face outline does not match object outline{suffix}"
        amber = sum(r > 230 and 135 < g < 185 and b < 100 for r,g,b in zip(face[::3], face[1::3], face[2::3]))
        assert amber > 30, (suffix, amber)

    footer = (0, 149, 240, 160)
    resting = viewport_pixels("outline-object-fullscreen", footer)
    assert resting == viewport_pixels("fullscreen-footer-after-cursor", footer)
    assert len(set(zip(resting[::3], resting[1::3], resting[2::3]))) == 4

    game.run(65)
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.nudge(LEFT, 42)
    game.nudge(UP, 14)
    game.tap(A)  # y=45 now hits Move. The original layout hit Turn here.
    game.tap(LEFT)
    game.tap(A)
    game.tap(UP)
    game.tap(A)
    game.save("toolbar-moved")
    game.execute(runner)
    moved = game.scene("toolbar-moved").meshes[0]
    assert moved.position == (32, 0, 256) and moved.angle == (0, 0, 0)
    print("Verified depth in both projections, matching fullscreen outlines, unobstructed fullscreen text, and toolbar hitboxes.")

def edge_render_and_delete(runner: Path, directory: Path):
    game = Game(directory)
    game.run(65)
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.menu(tab=2, row=6)  # Remove the gizmo from the pixel comparison.
    game.tap(SELECT)
    game.menu(row=3)
    game.tap(UP)  # Face -> Edge.
    game.tap(A)
    game.nudge(LEFT, 5)
    game.nudge(UP, 3)
    game.run(26)
    game.shot("edge-guide-before-pick")
    game.tap(A)
    game.run(30)
    game.shot("edge-guide-selected")
    game.menu(row=4)  # Delete edge and faces.
    game.run(45)
    game.shot("edge-guide-open-cube")
    game.save("edge-guide-cut")
    game.menu(row=5)  # Undo restores both faces and the selection.
    game.run(45)
    game.shot("edge-guide-restored")
    game.save("edge-guide-original")
    game.execute(runner)

    def crop(name: str):
        image = (directory / f"{name}.ppm").read_bytes().split(b"\n", 3)[3]
        pixels = b"".join(image[(y*240+35)*3:(y*240+181)*3] for y in range(34, 135))
        return list(zip(pixels[::3], pixels[1::3], pixels[2::3]))

    guide, chosen, opened, restored = (crop(name) for name in (
        "edge-guide-before-pick", "edge-guide-selected", "edge-guide-open-cube", "edge-guide-restored"))
    colored = [(a, b) for a, b in zip(guide, chosen) if a != b]
    assert len(colored) >= 10, colored
    for old, (r, g, b) in colored:
        assert r > 240 and 135 < g < 185 and b < 100, (old, r, g, b)
        assert all(abs(a-b) <= 2 for a,b in zip(old, (24,24,33))), old
    assert opened != chosen and chosen == restored

    original = game.scene("edge-guide-original").meshes[0]
    cut = game.scene("edge-guide-cut").meshes[0]
    assert original.vertices == cut.vertices
    assert len(original.faces) == 6 and len(cut.faces) == 4
    deleted = [face for face in original.faces if face not in cut.faces]
    assert len(deleted) == 2 and len(set(deleted[0].indices) & set(deleted[1].indices)) == 2
    print("Verified pixel-aligned edge selection, removal of exactly two incident faces, and visual Undo.")


def animation_workflow(runner: Path, directory: Path):
    game = Game(directory)
    game.run(65)
    game.file(2)
    game.menu(row=3)
    game.tap(A)  # Cube.
    game.menu(row=8)  # Animation timeline.
    game.tap(SELECT)  # Pose at frame 1.
    game.shot("timeline-first")
    game.tap(RIGHT, 15)

    game.menu(row=0)  # Move pose on X.
    game.tap(LEFT)
    game.tap(A)
    game.tap(L | UP, 4)
    game.tap(A)
    game.menu(row=1)  # Rotate pose around Z, crossing from 0 to 240.
    game.tap(UP)
    game.tap(A)
    game.tap(L | DOWN)
    game.tap(A)
    game.menu(row=2)  # Scale pose along Y.
    game.tap(RIGHT)
    game.tap(A)
    game.tap(L | UP, 2)
    game.tap(A)
    game.shot("timeline-last")

    game.menu(row=4)  # Remove the key and verify that undo/redo can swap tracks.
    game.menu(row=5)
    game.menu(row=6)
    game.menu(row=5)
    game.save_to(timeline=True)
    game.commands.append(f"save {directory / 'animation.sav'}")
    game.tap(LEFT, 7)
    game.shot("timeline-between")
    game.tap(A)
    game.run(48)
    game.shot("timeline-playing")
    game.run(40)
    game.shot("timeline-advanced")
    game.run(200)
    game.shot("timeline-loop")
    game.tap(B)
    game.commands.append("reset")
    game.run(65)
    game.menu(row=8)
    game.save_to(timeline=True)
    game.commands.append(f"save {directory / 'animation-reloaded.sav'}")
    game.tap(B)

    game.bundle(0)  # The single preset opens in the editor with its flight track.
    game.save("aster-with-flight")
    game.menu(row=8)
    game.shot("aster-rest")
    game.tap(A)
    game.run(45)
    game.shot("aster-flight")
    game.save_to(timeline=True)
    game.commands.append(f"save {directory / 'aster-flight.sav'}")
    game.execute(runner)

    authored = game.scene("animation")
    mesh = authored.meshes[0]
    assert (mesh.position, mesh.angle, mesh.scale) == ((0, 0, 256), (0, 0, 0), (256, 256, 256))
    assert [key.frame for key in mesh.keys] == [0, 15], mesh.keys
    assert (mesh.keys[1].position, mesh.keys[1].angle, mesh.keys[1].scale) == (
        (512, 0, 256), (0, 0, 240), (256, 384, 256))
    assert game.scene("animation-reloaded").meshes == authored.meshes
    flight = game.scene("aster-flight")
    assert flight.meshes == game.scene("aster-with-flight").meshes
    assert len(flight.meshes) == 6 and all([key.frame for key in part.keys] == [0, 15, 30, 45]
                                          for part in flight.meshes)

    def screenshot(name: str):
        return (directory / (name + ".ppm")).read_bytes().split(b"\n", 3)[3]

    def marker(name: str):
        row = screenshot(name)[130*720:131*720]
        positions = [i for i in range(240) if min(row[i*3:i*3+3]) > 245]
        assert len(positions) == 1, (name, positions)
        return positions[0]

    assert marker("timeline-first") == 5
    assert marker("timeline-last") == 63
    assert marker("timeline-between") == 36
    initial_play, advanced, looped = map(marker, ("timeline-playing", "timeline-advanced", "timeline-loop"))
    assert advanced > initial_play + 20 and abs(looped-initial_play) <= 8, (initial_play, advanced, looped)
    view = slice(35*720, 115*720)
    assert screenshot("aster-rest")[view] != screenshot("aster-flight")[view]
    first, between, last = (screenshot(name)[view] for name in (
        "timeline-first", "timeline-between", "timeline-last"))
    assert len({first, between, last}) == 3

    sample = at_frame(mesh, 8)
    assert (sample.position, sample.angle, sample.scale) == ((273, 0, 256), (0, 0, 248), (256, 324, 256))
    output = directory / "animation-frame.obj"
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"), "--frame", "9",
                    str(directory / "animation.sav"), str(output)], check=True)
    expected = "v " + " ".join(f"{axis / 256:.8f}" for axis in world(sample, mesh.vertices[0]))
    assert expected in output.read_text().splitlines()
    print("Verified animation authoring, interpolation, loop timing, undo/redo, SRAM reload, and sampled OBJ export.")


def stress(runner: Path, directory: Path):
    game = Game(directory)
    game.run(50)
    game.file(2)
    for _ in range(6):
        game.menu(row=3)
        game.tap(DOWN, 5)
        game.tap(A)
    game.save("stress")
    game.menu(tab=2, row=7)  # Diagnostics.
    game.run(60, LEFT | L)
    game.commands.append("rate")
    game.run(180, RIGHT | L)
    game.commands.append("rate")
    game.run(50, UP | L | R)  # Move the camera into the scene.
    game.run(25, LEFT | L)
    game.run(20)
    game.shot("near-clip")
    output = game.execute(runner)
    scene = game.scene("stress")
    assert sum(len(face.indices) - 2 for mesh in scene.meshes for face in mesh.faces) == 288
    orbit = output.strip().splitlines()[-1]
    flips = int(orbit.split()[0])
    assert flips >= 30, orbit
    print(f"Verified a 288-triangle scene and close camera traversal; orbit rendered {flips / 3:.1f} FPS.")


def menu_shoulders_and_audio(runner: Path, directory: Path):
    game = Game(directory)
    game.run(65)
    game.commands.append("sound")
    for _ in range(2):
        game.run(1, START)
        game.commands.append("sound")
    game.run(15)
    game.commands.append("sound")
    game.tap(L)  # Tools wraps backward to File.
    game.tap(A)  # Save to Cartridge.
    game.run(55)
    game.tap(A)
    game.tap(DOWN)
    game.tap(A)
    game.run(20)
    game.commands.append(f"save {directory / 'shoulder-save.sav'}")
    game.tap(START)
    game.tap(R,3)  # Tools -> Scene -> View -> File.
    game.tap(UP)  # Sounds is last.
    game.tap(A)
    game.run(20)
    game.commands.append("sound")
    game.menu(tab=3,row=4)  # Mute music too.
    game.commands.append("sound")
    game.menu(tab=3,row=5)  # Re-enable effects while the music stays muted.
    game.commands.append("sound")
    game.run(20)
    game.commands.append("sound")
    game.menu(tab=3,row=4)
    game.run(20)
    game.commands.append("sound")
    output = game.execute(runner)
    states = [int(line.split()[1],16) for line in output.splitlines() if line.startswith("Sound ")]
    assert states[0] == 1 and 3 in states[1:3], states
    assert states[3:] == [1, 1, 0, 2, 0, 1], states
    assert len(game.scene("shoulder-save").meshes) == 3
    print("Verified L/R menu tabs, PCM effects over the music, and independent mute toggles.")


def deep_space_nine(runner: Path, directory: Path):
    game = Game(directory)
    game.run(65)
    game.menu(tab=3,row=3)
    game.run(90)
    game.tap(R)
    game.shot("bundled-shoulder")
    game.tap(L)
    game.tap(RIGHT)
    game.shot("bundled-projects")
    game.tap(A)
    game.tap(B)
    game.shot("bundled-back")
    game.tap(START)
    game.save("bundled-cancelled")
    game.bundle(2)
    game.run(140)
    game.shot("deep-space-nine")
    game.save("deep-space-nine")
    game.menu(tab=1, row=3)
    game.menu(tab=1, row=7)  # Hide one upper/lower pylon pair and its spoke.
    game.save("station-pylon-hidden")
    game.load()
    game.commands.append("reset")
    game.run(65)
    game.save("station-reloaded")
    game.menu(tab=2, row=5)
    game.run(12, L | DOWN)
    game.run(50)
    game.shot("station-underside")
    game.execute(runner)

    assert (directory / "bundled-projects.ppm").read_bytes() == (directory / "bundled-back.ppm").read_bytes()
    assert (directory / "bundled-projects.ppm").read_bytes() == (directory / "bundled-shoulder.ppm").read_bytes()
    assert [mesh.kind for mesh in game.scene("bundled-cancelled").meshes] == [0, 5, 4]
    scene = game.scene("deep-space-nine")
    assert [mesh.kind for mesh in scene.meshes] == [13, 14, 15, 16, 16, 16]
    hidden = game.scene("station-pylon-hidden").meshes
    assert [mesh.hidden for mesh in hidden] == [False, False, False, True, False, False]
    assert game.scene("station-reloaded").meshes == hidden
    assert [len(mesh.vertices) for mesh in scene.meshes] == [90] * 6
    assert sum(len(face.indices)-2 for mesh in scene.meshes for face in mesh.faces) == 1052

    output = directory / "deep-space-nine.obj"
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "deep-space-nine.sav"), str(output)], check=True)
    obj = output.read_text().splitlines()
    assert sum(line.startswith("o ") for line in obj) == 6
    assert sum(line.startswith("f ") for line in obj) == 534
    print("Verified Deep Space Nine, pylon visibility, SRAM reload, and OBJ export.")


def multi_object_workflow(runner: Path, directory: Path):
    game = Game(directory)
    game.run(65)
    game.save("group-original")
    game.menu(tab=2, row=6)  # Remove gizmos from the outline check.
    game.tap(START)
    game.tap(R)  # Scene, with the cube already selected.
    game.tap(DOWN)
    game.run(8,R)  # Hold the modifier before pressing A.
    game.tap(R | A)  # Add the sphere.
    game.tap(DOWN)
    game.tap(R | A)  # Add and remove the cone, leaving it untouched.
    game.tap(R | A)
    game.tap(B)
    game.tap(R | A)  # The viewport crosshair still rests on the cube.
    game.shot("group-viewport-single")
    game.tap(R | A)
    game.shot("group-selected")

    def transform(row: int, axis: int, apply=A):
        game.menu(row=row)
        game.tap(axis)
        game.tap(A)
        game.tap(L | UP)
        game.tap(apply)

    transform(0, LEFT, B)
    game.save("group-cancelled")
    transform(0, LEFT)
    game.save("group-moved")
    game.menu(row=6)
    game.save("group-undo")
    game.menu(row=7)
    transform(1, UP)
    transform(2, RIGHT)
    game.save("group-transformed")

    game.menu(tab=1, row=4)
    game.save("group-hidden")
    game.menu(tab=1, row=4)
    game.menu(row=4)
    game.save("group-copied")
    game.menu(row=4)  # There is only one free slot. Duplicate must be atomic.
    game.tap(B)  # Close the Tools menu left by the disabled command.
    game.save("group-full")
    game.menu(row=5)
    game.save("group-deleted")
    game.menu(row=6)
    game.save("group-delete-undo")
    game.menu(row=7)
    game.save("group-delete-redo")

    # Create a group track and verify key deletion and Undo as one action.
    game.tap(START)
    game.tap(RIGHT)
    game.tap(R | A)
    game.tap(DOWN)
    game.tap(R | A)
    game.tap(B)
    game.menu(row=8)
    game.tap(SELECT)
    game.tap(RIGHT, 15)
    transform(0, UP)
    game.menu(row=4)
    game.menu(row=5)
    game.save_to(timeline=True)
    game.commands.append(f"save {directory / 'group-keyed.sav'}")
    game.tap(B)
    for _ in range(13):
        transform(0, LEFT)
    for _ in range(13):
        game.menu(row=6)
    game.save("group-history-floor")
    for _ in range(12):
        game.menu(row=7)
    game.save("group-history-tip")
    game.execute(runner)

    original = game.scene("group-original").meshes
    assert game.scene("group-cancelled").meshes == game.scene("group-undo").meshes == original
    moved = game.scene("group-moved").meshes
    transformed = game.scene("group-transformed").meshes
    for before, after, final in zip(original[:2], moved[:2], transformed[:2]):
        x, y, z = before.position
        assert after.position == final.position == (x+128, y, z)
        assert final.angle == (before.angle[0], before.angle[1], (before.angle[2]+16)%256)
        sx, sy, sz = before.scale
        assert final.scale == (sx, sy*320//256, sz)
    assert original[2] == moved[2] == transformed[2]
    assert [part.hidden for part in game.scene("group-hidden").meshes] == [True, True, False]
    copied = game.scene("group-copied").meshes
    assert len(copied) == 5 and copied[:3] == transformed
    assert game.scene("group-full").meshes == copied
    for source, copy in zip(transformed, copied[3:]):
        assert copy.vertices == source.vertices and copy.faces == source.faces
        assert copy.position == (source.position[0]+128, *source.position[1:])
    assert game.scene("group-deleted").meshes == game.scene("group-delete-redo").meshes == transformed
    assert game.scene("group-delete-undo").meshes == copied

    keyed = game.scene("group-keyed").meshes
    for part, before in zip(keyed[:2], transformed[:2]):
        assert [key.frame for key in part.keys] == [0, 15]
        x, y, z = before.position
        assert part.keys[1].position == (x, y, z+128)
    assert keyed[2] == original[2]
    for name, steps in (("group-history-floor", 1), ("group-history-tip", 13)):
        meshes = game.scene(name).meshes
        for before, after in zip(keyed[:2], meshes[:2]):
            x, y, z = before.position
            assert after.position == (x+128*steps, y, z)
            assert after.keys == before.keys
        assert meshes[2] == keyed[2]

    def colors_at(name: str):
        image = (directory / f"{name}.ppm").read_bytes().split(b"\n", 3)[3]
        pixels = b"".join(image[(y*240+35)*3:(y*240+181)*3] for y in range(33, 136))
        return list(zip(pixels[::3], pixels[1::3], pixels[2::3]))

    colors = colors_at("group-selected")
    assert colors.count((255, 165, 66)) > 10  # Orange outline.
    assert colors.count((255, 206, 132)) > 10  # Gold active outline.
    assert (255, 206, 132) not in colors_at("group-viewport-single")
    print("Verified multi-selection, batch/modal edits, group history, capacity checks, and group keyframes.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--keep", type=Path, help="keep screenshots and SRAM fixtures in this directory")
    args = parser.parse_args()
    runner = build_runner()
    if args.keep:
        directory = args.keep.resolve()
        directory.mkdir(parents=True, exist_ok=True)
        workflow(runner, directory)
        project_slots(runner, directory)
        mesh_and_capacity(runner, directory)
        near_clip(runner, directory)
        underside_and_wide_view(runner, directory)
        showcase_and_overlays(runner, directory)
        visibility_and_walker(runner, directory)
        depth_and_toolbar(runner, directory)
        edge_render_and_delete(runner, directory)
        menu_shoulders_and_audio(runner, directory)
        deep_space_nine(runner, directory)
        animation_workflow(runner, directory)
        multi_object_workflow(runner, directory)
        stress(runner, directory)
    else:
        with tempfile.TemporaryDirectory(prefix="nano3d-") as tmp:
            workflow(runner, Path(tmp))
            project_slots(runner, Path(tmp))
            mesh_and_capacity(runner, Path(tmp))
            near_clip(runner, Path(tmp))
            underside_and_wide_view(runner, Path(tmp))
            showcase_and_overlays(runner, Path(tmp))
            visibility_and_walker(runner, Path(tmp))
            depth_and_toolbar(runner, Path(tmp))
            edge_render_and_delete(runner, Path(tmp))
            menu_shoulders_and_audio(runner, Path(tmp))
            deep_space_nine(runner, Path(tmp))
            animation_workflow(runner, Path(tmp))
            multi_object_workflow(runner, Path(tmp))
            stress(runner, Path(tmp))


if __name__ == "__main__":
    main()
