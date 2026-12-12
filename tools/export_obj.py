#!/usr/bin/env python3
"""Export the newest valid Nano3D cartridge scene to Wavefront OBJ and MTL."""

from __future__ import annotations

import argparse
from dataclasses import dataclass, replace
import io
import math
from pathlib import Path
import struct
import sys
import zlib

PROJECT_BANK_SIZE = 8192
PROJECT_SLOTS = 3
HEADER = struct.Struct("<4sHHIII")
FORMAT_VERSION = 3
MAX_KEYS = 8
ANIMATION_FRAMES = 60
SCENE_LIMIT = 16383
MAX_DISTANCE = 64 * 256
HIDDEN_BIT = 128
MAX_PAYLOAD = 16 + 6 * (22 + 96 * 6 + 144 * 4 + 1 + MAX_KEYS * 19)
KINDS = ("Cube", "Plane", "Pyramid", "Cylinder", "Cone", "Sphere", "Hull", "Canopy", "Wing",
         "Engine", "Chassis", "Radar", "Leg", "DockRing", "Habitat", "Operations", "Pylons")
COLORS = (
    ("Slate", (117, 139, 166)), ("Clay", (201, 104, 73)), ("Ember", (227, 76, 78)),
    ("Honey", (235, 166, 69)), ("Leaf", (140, 175, 79)), ("Mint", (94, 192, 112)),
    ("Jade", (65, 176, 141)), ("Teal", (51, 164, 175)), ("Ice", (103, 208, 220)),
    ("Sky", (85, 152, 222)), ("Indigo", (111, 119, 221)), ("Violet", (155, 113, 215)),
    ("Plum", (190, 103, 192)), ("Rose", (227, 126, 163)), ("Sand", (202, 170, 126)),
    ("Chalk", (207, 215, 226)),
)
TRIG = tuple(round(math.sin(i * math.pi / 128) * 4096) for i in range(65))

Point = tuple[int, int, int]


@dataclass(frozen=True)
class Face:
    material: int
    indices: tuple[int, ...]


@dataclass(frozen=True)
class Keyframe:
    frame: int
    position: Point
    angle: Point
    scale: Point


@dataclass(frozen=True)
class Mesh:
    slot: int
    kind: int
    position: Point
    angle: Point
    scale: Point
    vertices: tuple[Point, ...]
    faces: tuple[Face, ...]
    hidden: bool
    keys: tuple[Keyframe, ...] = ()


@dataclass(frozen=True)
class Scene:
    sequence: int
    target: Point
    camera: Point
    active: int
    flags: int
    meshes: tuple[Mesh, ...]
    project: int
    offset: int


def read_record(stream: io.BytesIO, layout: str) -> tuple[int, ...]:
    size = struct.calcsize(layout)
    record = stream.read(size)
    if len(record) != size:
        raise ValueError("truncated scene record")
    return struct.unpack(layout, record)


def valid_point(value: Point, low: int, high: int) -> bool:
    return all(low <= component <= high for component in value)


def decode(payload: bytes, sequence: int, project: int, offset: int) -> Scene:
    stream = io.BytesIO(payload)
    target = read_record(stream, "<3h")
    camera = read_record(stream, "<3h")
    yaw, pitch, distance = camera
    active, flags, count, reserved = read_record(stream, "<4B")
    if (active not in (*range(6), 255) or flags > 15 or count > 6 or reserved
            or not valid_point(target, -SCENE_LIMIT, SCENE_LIMIT)
            or not (0 <= yaw <= 255 and -59 <= pitch <= 59 and 320 <= distance <= MAX_DISTANCE)):
        raise ValueError("invalid scene metadata")
    meshes = []
    seen = set()
    for _ in range(count):
        slot_flags, kind, num_vertices, num_faces = read_record(stream, "<4B")
        slot = slot_flags & ~HIDDEN_BIT
        if slot >= 6 or slot in seen or kind >= len(KINDS) or num_vertices > 96 or num_faces > 144:
            raise ValueError("invalid object record")
        seen.add(slot)
        position = read_record(stream, "<3h")
        angle = read_record(stream, "<3h")
        scale = read_record(stream, "<3h")
        if (not valid_point(position, -SCENE_LIMIT, SCENE_LIMIT) or not valid_point(angle, 0, 255)
                or not valid_point(scale, 16, 1024)):
            raise ValueError("invalid object transform")
        vertices = tuple(read_record(stream, "<3h") for _ in range(num_vertices))
        if not all(valid_point(v, -8191, 8191) for v in vertices):
            raise ValueError("vertex outside fixed-point bounds")
        faces = []
        for _ in range(num_faces):
            (packed,) = read_record(stream, "<I")
            material = packed >> 28
            indices = tuple((packed >> shift) & 127 for shift in (0, 7, 14, 21))
            if indices[3] == indices[2]:
                indices = indices[:3]
            if max(indices) >= num_vertices or len(set(indices)) != len(indices):
                raise ValueError("invalid face vertex indices")
            faces.append(Face(material, indices))
        keys = []
        (num_keys,) = read_record(stream, "<B")
        if num_keys > MAX_KEYS:
            raise ValueError("too many animation keyframes")
        previous = -1
        for _ in range(num_keys):
            (frame,) = read_record(stream, "<B")
            pose = Keyframe(frame, read_record(stream, "<3h"), read_record(stream, "<3h"),
                            read_record(stream, "<3h"))
            if (not previous < frame < ANIMATION_FRAMES
                    or not valid_point(pose.position, -SCENE_LIMIT, SCENE_LIMIT)
                    or not valid_point(pose.angle, 0, 255)
                    or not valid_point(pose.scale, 16, 1024)):
                raise ValueError("invalid animation keyframe")
            previous = frame
            keys.append(pose)
        meshes.append(Mesh(slot, kind, position, angle, scale, vertices, tuple(faces),
                           bool(slot_flags & HIDDEN_BIT), tuple(keys)))
    if stream.read(1) or (active != 255 and active not in seen):
        raise ValueError("invalid scene length or active object")
    return Scene(sequence, target, camera, active, flags, tuple(meshes), project, offset)


def read_scene(data: bytes, project: int | None = None) -> Scene:
    newest = None
    problems = []
    valid_record = False
    for bank in range(PROJECT_SLOTS+1):
        offset = bank*PROJECT_BANK_SIZE
        if len(data) < offset+HEADER.size:
            break
        magic, version, layout, sequence, length, checksum = HEADER.unpack_from(data,offset)
        if magic != b"N3DP":
            continue
        if version != FORMAT_VERSION:
            problems.append(f"unsupported save version {version}")
            continue
        header_size, number = layout & 255, layout >> 8
        end = offset+header_size+length
        if header_size != HEADER.size or not 16 <= length <= MAX_PAYLOAD or end > len(data):
            problems.append("invalid save length")
            continue
        if not 1 <= number <= PROJECT_SLOTS:
            problems.append("invalid project number")
            continue
        payload = data[offset+header_size:end]
        seed = zlib.crc32(data[offset+4:offset+16])
        if zlib.crc32(payload,seed) != checksum:
            problems.append("checksum mismatch")
            continue
        valid_record = True
        if project is not None and number != project:
            continue
        try:
            scene = decode(payload,sequence,number,offset)
        except ValueError as error:
            problems.append(str(error))
            continue
        if newest is None or 0 < ((scene.sequence-newest.sequence) & 0xFFFFFFFF) < 0x80000000:
            newest = scene
    if newest is None:
        if project is not None and valid_record and not problems:
            raise ValueError(f"Project {project} is empty")
        message = "; ".join(problems) if problems else "no Nano3D cartridge save signature"
        raise ValueError(message)
    return newest


def sine(angle: int) -> int:
    phase = angle & 255
    offset = phase & 63
    result = TRIG[64 - offset if phase & 64 else offset]
    return -result if phase & 128 else result


def world(mesh: Mesh, point: Point) -> Point:
    x, y, z = (axis * scale >> 8 for axis, scale in zip(point, mesh.scale))
    ax, ay, az = mesh.angle
    if ax:
        s, c = sine(ax), sine(ax + 64)
        y, z = (y * c - z * s) >> 12, (y * s + z * c) >> 12
    if ay:
        s, c = sine(ay), sine(ay + 64)
        x, z = (x * c + z * s) >> 12, (z * c - x * s) >> 12
    if az:
        s, c = sine(az), sine(az + 64)
        x, y = (x * c - y * s) >> 12, (x * s + y * c) >> 12
    px, py, pz = mesh.position
    return x + px, y + py, z + pz


def at_frame(mesh: Mesh, frame: int) -> Mesh:
    if not mesh.keys:
        return mesh
    following = next((i for i, key in enumerate(mesh.keys) if key.frame >= frame), len(mesh.keys))
    b = mesh.keys[following % len(mesh.keys)]
    if len(mesh.keys) == 1 or frame == b.frame:
        return replace(mesh, position=b.position, angle=b.angle, scale=b.scale)
    a = mesh.keys[following - 1]
    elapsed = (frame - a.frame) % ANIMATION_FRAMES
    duration = (b.frame - a.frame) % ANIMATION_FRAMES

    def interpolate(start: Point, end: Point, angles: bool = False) -> Point:
        result = []
        for left, right in zip(start, end):
            delta = (right - left + 128) % 256 - 128 if angles else right - left
            step = abs(delta) * elapsed // duration
            value = left - step if delta < 0 else left + step
            result.append(value % 256 if angles else value)
        return tuple(result)

    return replace(mesh, position=interpolate(a.position, b.position),
                   angle=interpolate(a.angle, b.angle, True), scale=interpolate(a.scale, b.scale))


def export(scene: Scene, destination: Path, frame: int | None = None) -> Path:
    mtl = destination.with_suffix(".mtl")
    materials = sorted({face.material for mesh in scene.meshes for face in mesh.faces})
    with mtl.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write("# Nano3D face materials\n")
        for index in materials:
            name, rgb = COLORS[index]
            color = " ".join(f"{component / 255:.6f}" for component in rgb)
            stream.write(f"\nnewmtl {name}\nKd {color}\nKa 0 0 0\nKs 0 0 0\nillum 1\n")
    with destination.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write(f"# Nano3D scene {scene.sequence}; Z up\nmtllib {mtl.name}\n")
        base = 1
        for mesh in scene.meshes:
            if frame is not None:
                mesh = at_frame(mesh, frame)
            stream.write(f"\no {KINDS[mesh.kind]}_{mesh.slot + 1:02d}\ns off\n")
            for point in mesh.vertices:
                coordinates = " ".join(f"{axis / 256:.8f}" for axis in world(mesh, point))
                stream.write(f"v {coordinates}\n")
            material = -1
            for face in mesh.faces:
                if face.material != material:
                    material = face.material
                    stream.write(f"usemtl {COLORS[material][0]}\n")
                stream.write("f " + " ".join(str(base + index) for index in face.indices) + "\n")
            base += len(mesh.vertices)
    return mtl


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("save", type=Path, help="raw emulator or cartridge SRAM (.sav or .srm)")
    parser.add_argument("obj", type=Path, help="destination OBJ path; MTL is written alongside it")
    parser.add_argument("--frame", type=int, help="export one animation pose (1–60); defaults to the base scene")
    parser.add_argument("--project", type=int, choices=range(1, PROJECT_SLOTS+1),
                        help="cartridge project slot; defaults to the most recently saved project")
    args = parser.parse_args()
    if args.obj.suffix.lower() != ".obj":
        parser.error("destination must have an .obj extension")
    if args.frame is not None and not 1 <= args.frame <= ANIMATION_FRAMES:
        parser.error("animation frame must be between 1 and 60")
    try:
        scene = read_scene(args.save.read_bytes(), args.project)
        mtl = export(scene, args.obj, None if args.frame is None else args.frame - 1)
    except (OSError, ValueError) as error:
        print(f"Nano3D export: {error}", file=sys.stderr)
        return 1
    print(f"Exported scene {scene.sequence} ({len(scene.meshes)} objects) to {args.obj} and {mtl}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
