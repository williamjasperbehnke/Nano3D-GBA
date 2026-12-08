#!/usr/bin/env python3
"""Record an unframed Nano3D modelling session from mGBA as an MP4."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
from pathlib import Path
import subprocess
import sys
import tempfile

from smoke import A, B, DOWN, Game, L, LEFT, R, RIGHT, ROOT, SELECT, START, UP, build_runner

FRAME_BYTES = 240 * 160 * 3


class Recording(Game):
    def __init__(self, directory: Path, capture: bool):
        super().__init__(directory)
        self.capture = capture
        self.recorded_frames = 0
        self.chapters: dict[str, int] = {}
        self.cuts: list[tuple[int, int]] = []
        if capture:
            self.commands.append(f"record {directory / 'gameplay.rgb'}")

    def run(self, count: int, keys: int = 0):
        super().run(count, keys)
        if self.capture:
            self.recorded_frames += count

    @contextmanager
    def cut(self):
        start = self.recorded_frames // 2
        yield
        end = self.recorded_frames // 2
        if start < end:
            self.cuts.append((start, end))

    def chapter(self, name: str) -> None:
        self.chapters[name] = self.recorded_frames // 2

    def output_frame(self, original: int) -> int:
        return original - sum(max(0, min(end, original)-start) for start, end in self.cuts)

    def transform(self, row: int, axis: int, direction: int, steps: int):
        self.menu(row=row)
        self.tap(axis)
        self.tap(A)
        self.tap(L | direction, steps)
        self.tap(A)


def pick_material(game: Recording, direction: int, steps: int):
    game.menu(row=6)
    game.tap(direction, steps)
    game.tap(A)


def visibility_menu(game: Recording) -> None:
    game.tap(START)
    game.tap(RIGHT)
    game.tap(UP)  # Toggle visibility is last in the populated Scene tab.
    game.run(28)
    game.tap(A)


def build_roadster(game: Recording):
    with game.cut():
        game.run(65)
    game.run(35)
    # Start with the chassis.
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.transform(2, RIGHT, UP, 4)
    with game.cut():
        game.transform(2, UP, DOWN, 2)
        game.transform(2, LEFT, UP, 1)
    game.run(50)

    # Extrude the front face, taper the bumper, and subdivide its trim.
    game.tap(SELECT)
    game.nudge(RIGHT, 10)
    game.nudge(DOWN, 4)
    game.tap(A)
    game.shot("nose-pick")
    game.menu(row=4)
    game.run(30)
    with game.cut():
        game.transform(2, LEFT, DOWN, 1)
        game.transform(2, UP, DOWN, 1)
    game.run(30)
    pick_material(game, UP, 4)  # Teal to Honey.
    game.menu(row=5)
    pick_material(game, UP, 4)  # Honey to Chalk, wrapping the palette.
    game.run(55)
    game.menu(row=8)  # Undo the painted triangle.
    game.run(54)
    game.menu(row=9)
    game.run(50)

    # Keep the cabin creation and its vertical move. Trim repetitive axes.
    game.tap(SELECT)
    game.menu(row=3)
    game.tap(A)
    with game.cut():
        game.transform(0, LEFT, DOWN, 4)
        game.transform(0, RIGHT, UP, 4)
    game.transform(0, UP, UP, 2)
    with game.cut():
        game.transform(2, LEFT, DOWN, 1)
        game.transform(2, RIGHT, DOWN, 1)
        game.transform(2, UP, DOWN, 2)
    game.run(50)

    # Taper the roof and paint the glass.
    game.tap(START)
    game.tap(UP)  # Object Tools wraps to Center selection.
    game.tap(A)
    game.tap(SELECT)
    game.nudge(UP, 6)
    game.tap(A)
    with game.cut():
        game.transform(2, LEFT, DOWN, 1)
        game.transform(2, RIGHT, DOWN, 2)
    pick_material(game, DOWN, 1)  # Teal to Ice.
    game.tap(B)
    game.nudge(RIGHT, 4)
    game.nudge(DOWN, 8)
    game.tap(A)
    pick_material(game, DOWN, 3)  # Teal to Indigo.
    with game.cut():
        game.tap(B)
        game.nudge(LEFT, 8)
        game.tap(A)
        pick_material(game, DOWN, 3)
    game.run(45)

    # Rotate an eight-sided cylinder into a wheel.
    game.tap(SELECT)
    game.menu(row=3)
    game.tap(DOWN, 3)
    game.tap(A)
    with game.cut():
        game.transform(2, LEFT, DOWN, 2)
        game.transform(2, RIGHT, DOWN, 2)
        game.transform(2, UP, DOWN, 3)
    game.transform(1, RIGHT, UP, 4)
    with game.cut():
        game.transform(0, LEFT, DOWN, 1)
        game.transform(0, RIGHT, UP, 1)
        game.transform(0, UP, DOWN, 1)
    game.run(43)

    # Show one duplication and its placement; skip the two repeats.
    game.menu(row=4)
    with game.cut():
        game.transform(0, LEFT, DOWN, 1)
    game.transform(0, RIGHT, UP, 6)
    game.run(34)
    with game.cut():
        game.menu(row=4)
        game.transform(0, LEFT, DOWN, 7)
        game.menu(row=4)
        game.transform(0, LEFT, DOWN, 1)
        game.transform(0, RIGHT, DOWN, 6)
    game.run(45)

    # At the front-quarter angle, the nearest front wheel is exposed.
    game.chapter("Front wheel")
    game.menu(tab=2, row=6)  # Clear the axes so the outline is unobstructed.
    game.tap(L | R | UP, 2)
    game.menu(tab=1, row=5)
    game.run(78)
    game.shot("wheel-selected")
    visibility_menu(game)
    game.run(64)
    game.shot("wheel-hidden")
    visibility_menu(game)
    game.run(45)
    game.shot("wheel-restored")

    game.tap(B)
    game.tap(L | R | DOWN, 2)
    game.run(31, L | RIGHT)
    game.run(26)
    game.menu(tab=2)  # Wireframe.
    game.run(63)
    game.menu(tab=2, row=1)  # Orthographic wireframe.
    game.run(63)
    game.menu(tab=2)  # Orthographic solid.
    game.run(56)
    with game.cut():
        game.menu(tab=2, row=1)  # Restore perspective for the final view.

    game.save("roadster")
    game.file(2)
    game.run(32)
    game.file(1)
    game.run(62)
    game.menu(tab=2, row=5)
    game.run(48, L | LEFT)
    game.run(112)
    game.shot("finished")


def inspect_mesh(game: Recording) -> None:
    game.chapter("Vertex and edge tools")
    game.menu(tab=2, row=5)
    game.file(2)
    game.menu(row=3)
    game.tap(A)
    game.menu(tab=2, row=6)  # Clear the gizmo from the geometry demonstration.
    game.tap(SELECT)
    game.menu(row=3)  # Selection type.
    game.tap(DOWN)  # Face -> Vertex.
    game.tap(A)
    game.tap(A)
    game.nudge(LEFT, 10)
    game.nudge(UP, 6)
    game.tap(A)
    game.run(48)
    game.shot("two-vertices")
    game.menu(row=4)  # Merge.
    game.run(75)
    game.shot("vertices-merged")
    game.menu(row=6)  # Undo.
    game.run(42)

    game.menu(row=3)
    game.tap(DOWN)  # Vertex -> Edge.
    game.tap(A)
    game.nudge(RIGHT, 5)
    game.nudge(DOWN, 3)
    game.tap(A)
    game.run(54)
    game.shot("edge-selected")
    game.menu(row=4)  # Delete the edge and the two faces that use it.
    game.run(76)
    game.shot("edge-deleted")
    game.run(19, L | RIGHT)
    game.run(48)
    game.menu(row=5)  # Undo both openings from the new angle.
    game.run(67)
    game.shot("edge-restored")
    with game.cut():
        game.menu(tab=2, row=5)  # Open Aster in fullscreen.


def toggle_component(game: Recording, slot: int, name: str) -> None:
    game.menu(tab=1, row=slot)
    game.run(46)
    game.shot(f"aster-{name}-selected")
    visibility_menu(game)
    game.run(58)
    game.shot(f"aster-{name}-toggled")


def inspect_aster(game: Recording) -> None:
    game.chapter("Aster Interceptor")
    game.file(4)
    game.run(105)
    game.shot("aster-loaded")

    # Keep the heading fixed through both vertical pans so the displacement
    # is clear. Pause at each position before moving back across the model.
    game.run(9, R | UP)
    game.run(90)
    game.shot("aster-pan-up")
    game.run(17, R | DOWN)
    game.run(90)
    game.shot("aster-pan-down")
    game.run(8, R | UP)
    game.run(35)
    game.run(12, R | RIGHT)
    game.run(35)
    game.run(12, R | LEFT)
    game.run(35)
    game.shot("aster-panned")
    game.run(30, L | RIGHT)
    game.run(65)

    # Return to docked view so the hierarchy and hidden markers are visible.
    game.menu(tab=2, row=5)
    game.menu(tab=2, row=7)  # Live FPS, triangle counts, and RAM usage.
    game.run(72)
    with game.cut():
        game.menu(tab=2, row=7)
    game.run(23)
    toggle_component(game, 1, "canopy")
    toggle_component(game, 1, "canopy-restored")
    game.menu(tab=1, row=4)
    game.run(60)
    game.shot("aster-engine-selected")

    # Preview a wing rotation around Z, then cancel to keep the assembly intact.
    game.menu(tab=1, row=3)
    game.menu(row=1)
    game.tap(UP)
    game.tap(A)
    game.tap(L | UP, 2)
    game.run(72)
    game.shot("aster-wing-rotating")
    game.tap(B)
    game.run(45)

    # Center on the hull before the fullscreen camera pass.
    game.menu(tab=1, row=0)
    game.tap(START)
    game.tap(UP)  # Center selection.
    game.tap(A)
    game.tap(B)
    game.menu(tab=2, row=5)
    game.run(27, L | LEFT)
    game.run(65)

    # Zoom with both shoulder buttons, then settle back before the orbit.
    game.shot("aster-zoom-start")
    game.run(15, L | R | UP)
    game.run(82)
    game.shot("aster-zoom-in")
    game.run(19, L | R | DOWN)
    game.run(82)
    game.shot("aster-zoom-out")

    game.chapter("Full orbit")
    # Keep L+Right held for the whole circuit. The snapshots let us check
    # the different headings without interrupting the input in the movie.
    for index in range(8):
        game.run(34, L | RIGHT)
        game.shot(f"aster-orbit-{index}")
    game.run(70)
    game.run(11, L | UP)
    game.run(78)
    game.shot("aster-above")
    game.run(37, L | DOWN)
    game.run(78)
    game.shot("aster-below")
    game.run(15, L | UP)
    game.run(110)
    game.shot("aster-orbit")
    with game.cut():
        game.save("aster-verification")


def edit_aster_group(game: Recording) -> None:
    with game.cut():
        game.file(4)
        game.menu(tab=2, row=5)  # Return to the docked view.
        game.run(8, L | LEFT)
        game.run(8, L | UP)
        game.tap(L | R | UP)
    game.chapter("Edit multiple objects")
    game.run(40)
    game.tap(START)
    game.tap(RIGHT)  # Scene.
    game.tap(DOWN, 2)
    game.run(35)
    game.tap(R | A)  # Add the first wing.
    game.run(32)
    game.tap(DOWN)
    game.tap(R | A)  # Add the second wing while the Scene menu stays open.
    game.run(58)
    game.tap(B)
    game.run(70)
    game.shot("wings-selected")

    game.tap(START)
    game.run(26)
    game.tap(A)  # Move.
    game.tap(UP)  # Z axis.
    game.run(24)
    game.tap(A)
    for _ in range(3):
        game.tap(L | UP)
        game.run(10)
    game.run(38)
    game.tap(A)
    game.run(63)
    game.shot("wings-moved")
    with game.cut():
        game.save("wings-moved")

    game.tap(START)
    game.tap(DOWN, 6)
    game.run(28)
    game.tap(A)  # One Undo restores both wings.
    game.run(80)
    game.shot("wings-restored")


def animate_aster(game: Recording) -> None:
    game.chapter("Keyframe multiple objects")
    # Carry both selected wings into the timeline after Undo.
    game.tap(START)
    game.tap(UP, 2)  # Wrap past Center selection to Animation timeline.
    game.run(30)
    game.tap(A)
    game.run(42)

    game.tap(SELECT)  # Key both starting poses at frame 1.
    game.run(64)
    game.shot("wings-rest-key")
    game.tap(RIGHT, 15)
    game.run(35)
    game.tap(START)
    game.tap(DOWN, 2)  # Scale pose.
    game.run(40)
    game.tap(A)
    game.tap(LEFT)  # Stretch both wings along X.
    game.run(22)
    game.tap(A)
    for _ in range(2):
        game.tap(L | UP)
        game.run(10)
    game.run(27)
    game.tap(A)
    game.run(64)
    game.shot("wings-extended-key")

    game.tap(A)
    game.run(120)
    game.shot("wings-playing")
    game.run(150)  # Preview a full loop from the second key.
    with game.cut():
        game.menu(row=7)  # Save to cartridge from the timeline.
        game.run(26)
        game.commands.append(f"save {game.directory / 'wing-animation.sav'}")
        game.tap(B)

    game.chapter("Animated Aster flight")
    game.tap(START)
    game.tap(LEFT)  # Wrap straight to File.
    game.tap(UP, 2)  # Wrap past Deep Space Nine to Open animated Aster.
    game.run(40)
    game.tap(A)
    game.tap(DOWN)
    game.tap(A)
    game.run(142)
    game.shot("flight-first")
    game.run(123)
    game.shot("flight-second")
    game.run(245)
    if game.capture:
        game.commands.append("stop-recording")
        game.capture = False


def validate_scene(game: Recording):
    body, cabin, *wheels = game.scene("roadster").meshes
    assert body.kind == 0 and body.scale == (320, 512, 128), body
    assert len(body.vertices) == 13 and len(body.faces) == 13, body
    assert min(vertex[1] for vertex in body.vertices) == -384, body
    assert {3, 15}.issubset(face.material for face in body.faces), body
    assert cabin.kind == 0 and cabin.position == (0, 0, 512), cabin
    assert cabin.scale == (192, 192, 128) and cabin.faces[5].material == 8, cabin
    assert cabin.faces[1].material == cabin.faces[4].material == 10, cabin
    assert {(wheel.position[0], wheel.position[1]) for wheel in wheels} == {
        (-384, -384), (-384, 384), (384, -384), (384, 384),
    }, wheels
    assert all(wheel.kind == 3 and wheel.position[2] == 128 and wheel.angle == (0, 64, 0)
               and wheel.scale == (128, 128, 64) and not wheel.hidden for wheel in wheels), wheels
    aster = game.scene("aster-verification")
    assert [mesh.kind for mesh in aster.meshes] == [6, 7, 8, 8, 9, 9], aster
    assert all(not mesh.hidden and mesh.angle == (0, 0, 0) for mesh in aster.meshes)
    moved = game.scene("wings-moved").meshes
    assert moved[:2] == aster.meshes[:2] and moved[4:] == aster.meshes[4:]
    for original, raised in zip(aster.meshes[2:4], moved[2:4]):
        x, y, z = original.position
        assert raised.position == (x, y, z+384)
    keyed = game.scene("wing-animation").meshes
    assert [len(mesh.keys) for mesh in keyed] == [0, 0, 2, 2, 0, 0]
    assert keyed[:2] == aster.meshes[:2] and keyed[4:] == aster.meshes[4:]
    for wing, original in zip(keyed[2:4], aster.meshes[2:4]):
        first, second = wing.keys
        assert (first.frame, second.frame) == (0, 15)
        assert first.position == second.position == wing.position == original.position
        assert first.scale == wing.scale == original.scale == (256, 256, 256)
        assert second.scale == (384, 256, 256)

    def viewport(name: str, bottom: int = 139) -> bytes:
        data = (game.directory / f"{name}.ppm").read_bytes().split(b"\n", 3)[3]
        return b"".join(data[(y*240+35)*3:(y*240+181)*3] for y in range(33, bottom))

    def rgb(pixels: bytes):
        return zip(pixels[::3], pixels[1::3], pixels[2::3])

    def is_outline(pixel) -> bool:
        r, g, b = pixel
        return r > 245 and 140 < g < 185 and b < 100

    def amber(pixels: bytes) -> int:
        return sum(is_outline(pixel) for pixel in rgb(pixels))

    def aircraft_rows(name: str) -> list[int]:
        image = (game.directory / f"aster-{name}.ppm").read_bytes().split(b"\n", 3)[3]
        rows = []
        for y in range(145):  # Exclude the footer.
            row = image[y*720:(y+1)*720]
            rows.extend(y for pixel in rgb(row) if max(pixel) > 90 and max(pixel)-min(pixel) > 25)
        return rows

    def aircraft_height(name: str) -> float:
        rows = aircraft_rows(name)
        return sum(rows) / len(rows)

    centered = aircraft_height("loaded")
    up = aircraft_height("pan-up")
    down = aircraft_height("pan-down")
    assert up > centered + 8 and down < centered - 8, (centered, up, down)
    base_size, near_size, far_size = (len(aircraft_rows(name))
                                      for name in ("zoom-start", "zoom-in", "zoom-out"))
    assert near_size > base_size*1.18 and far_size < near_size*0.83, (base_size, near_size, far_size)

    for part, selected, hidden, shown, minimum in (
        ("front wheel", "wheel-selected", "wheel-hidden", "wheel-restored", 95),
        ("canopy", "aster-canopy-selected", "aster-canopy-toggled", "aster-canopy-restored-toggled", 75),
    ):
        before, after, restored = (viewport(name) for name in (selected, hidden, shown))
        assert amber(before) > 5 and amber(after) == 0, (part, amber(before), amber(after))
        changed = sum(not is_outline(a) and max(abs(x-y) for x, y in zip(a, b)) > 27
                      for a, b in zip(rgb(before), rgb(after)))
        assert changed > minimum, (part, "too little visible geometry disappeared", changed)
        assert before == restored, (part, "restored view differs from selected view")

    for before, after in (("two-vertices", "vertices-merged"), ("edge-selected", "edge-deleted"),
                          ("edge-deleted", "edge-restored")):
        assert viewport(before) != viewport(after), (before, after)
    poses = ("wings-rest-key", "wings-extended-key", "wings-playing")
    assert len({viewport(name, 118) for name in poses}) == len(poses)
    assert viewport("flight-first", 118) != viewport("flight-second", 118)
    wings = viewport("wings-selected")
    assert amber(wings) > 15 and sum(color == (255, 206, 132) for color in rgb(wings)) > 15
    assert wings != viewport("wings-moved")
    assert wings == viewport("wings-restored")


def encode(game: Recording, output: Path):
    footage = game.directory / "gameplay.rgb"
    expected_frames = game.recorded_frames // 2
    if footage.stat().st_size != expected_frames * FRAME_BYTES:
        raise ValueError("mGBA capture length does not match the scripted inputs")
    command = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo",
               "-pix_fmt", "rgb24", "-video_size", "240x160", "-framerate", "30", "-i", "pipe:0",
               "-vf", "scale=960:640:flags=neighbor", "-an", "-pix_fmt", "yuv420p",
               "-c:v", "libx264", "-crf", "18", "-movflags", "+faststart", str(output)]
    with footage.open("rb") as source, subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        first = 0
        for cut_start, cut_end in [*game.cuts, (expected_frames, expected_frames)]:
            source.seek(first*FRAME_BYTES)
            left = (cut_start-first)*FRAME_BYTES
            while left:
                block = source.read(min(left, 1024*1024))
                if not block:
                    raise ValueError("mGBA capture ended within a kept section")
                encoder.stdin.write(block)
                left -= len(block)
            first = cut_end
        encoder.stdin.close()
        if encoder.wait() != 0:
            raise subprocess.CalledProcessError(encoder.returncode, command)


def record(directory: Path, output: Path, capture: bool):
    game = Recording(directory, capture)
    build_roadster(game)
    inspect_mesh(game)
    inspect_aster(game)
    edit_aster_group(game)
    animate_aster(game)
    game.execute(build_runner())
    validate_scene(game)
    subprocess.run([sys.executable, str(ROOT / "tools/export_obj.py"),
                    str(directory / "roadster.sav"), str(directory / "roadster.obj")], check=True)
    if capture:
        encode(game, output)
        print(f"Recorded {game.output_frame(game.recorded_frames // 2) / 30:.1f} seconds to {output}")
        for name, frame in game.chapters.items():
            print(f"{name}: {game.output_frame(frame) / 30:.1f} seconds")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--keep", type=Path, help="keep intermediate gameplay and the model in this directory")
    parser.add_argument("--verify-only", action="store_true", help="run and check gameplay without encoding")
    args = parser.parse_args()
    if args.keep:
        directory = args.keep.resolve()
        directory.mkdir(parents=True, exist_ok=True)
        record(directory, args.output.resolve(), not args.verify_only)
    else:
        with tempfile.TemporaryDirectory(prefix="nano3d-video-") as temporary:
            record(Path(temporary), args.output.resolve(), not args.verify_only)


if __name__ == "__main__":
    main()
