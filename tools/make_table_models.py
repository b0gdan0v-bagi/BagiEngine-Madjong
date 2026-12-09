#!/usr/bin/env python3
"""The 3D art of the Mahjong home screen: the table model and the picture behind it, both made by this script, from code.
The picture is a neutral grey vignette: the stage tints it with the theme's `stageBackdrop` token (`MahjongHomeStageComponent`), so a
white texel shows the tint as it is and the rest is the tint made darker.

    python3 tools/make_table_models.py          writes assets/models/mahjong_table.glb and assets/models/home_backdrop.png
    python3 tools/make_table_models.py --check  exits 0 when the committed files are what the generator makes now
    python3 tools/make_table_models.py --info   prints the counts of the model and its size

Nothing in the files comes from elsewhere (the licence of this repository covers them); the faces of the lying tiles are cells of
assets/tiles/tiles.png, which the model embeds as its one image.

The model is in units where the long edge of a tile is 1, Y up, the table's centre at the origin and the top of the felt at y = 0.
The four walls (17 stacks of 2 tiles lying back up) stand in a pinwheel, each turned 90 degrees from the one before, so the corners
are closed as a real wall closes them; a few rows of tiles lie face up in the middle. Materials are a base colour only (the engine's loader
reads no more); each is one primitive of the one mesh. TABLE_RADIUS (the radius of the table's bounding circle in the XZ plane) is mirrored
by kTableRadius of src/Mahjong/Table/HomeStage.h.

The check compares the whole document and the binary chunk of the model (nothing in them is compressed) and the decoded pixels of the
embedded atlas against assets/tiles/tiles.png and of the picture against the generator's, not the bytes of a PNG, because zlib output
differs between versions. Standard library only.
"""

import argparse
import json
import math
import struct
import sys
import zlib
from pathlib import Path
from typing import Optional

import make_tiles

ROOT = Path(__file__).resolve().parent.parent
MODEL_PATH = ROOT / "assets" / "models" / "mahjong_table.glb"
BACKDROP_PATH = ROOT / "assets" / "models" / "home_backdrop.png"
ATLAS_PATH = make_tiles.PNG_PATH

Vec = tuple[float, float, float]

# ----- the table (units: the long edge of a tile is 1) -----

TILE_LENGTH = 1.0
TILE_WIDTH = TILE_LENGTH * make_tiles.CELL_W / make_tiles.CELL_H
TILE_THICKNESS = 0.55
TILE_CHAMFER = 0.04  # the slope along the top edge of a tile, which catches the light
WALL_STACKS = 17
WALL_HEIGHT = 2
WALL_SIDE = WALL_STACKS * TILE_WIDTH + TILE_LENGTH  # the outer side of the square the four walls make
FELT_GAP = 0.45  # the felt between the wall and the rim
FELT_HALF = WALL_SIDE / 2 + FELT_GAP
RIM_WIDTH = 0.7
RIM_TOP = 0.3
RIM_BOTTOM = -0.6
RIM_OUTER = FELT_HALF + RIM_WIDTH
TABLE_RADIUS = RIM_OUTER * math.sqrt(2.0)  # the farthest corner of the rim

# Lying tiles: the ids (cells of the atlas) of three rows, each a little askew
FACE_UP_ROWS = (
    (0, 4, 8, 9, 13, 17, 18),
    (22, 26, 27, 29, 31, 32, 33),
    (34, 36, 38, 40, 5, 14, 23),
)
FACE_UP_PITCH = TILE_WIDTH + 0.12
FACE_UP_ROW_PITCH = TILE_LENGTH + 0.4
FACE_UP_YAW_STEP = 0.025  # radians; the row's tile i is turned by ((i * 3) % 5 - 2) steps
FACE_MARGIN = 1.0 + 0.5  # pixels kept off the edge of a face in its cell: the outline, and half a texel for the filter

# The sRGB colours of the materials
FELT_COLOR = (22, 92, 70)
RIM_COLOR = (84, 48, 30)
IVORY_COLOR = (232, 222, 190)
BACK_COLOR = make_tiles.CLASSIC_BACK.face
MATERIALS = ("felt", "rim", "tile_body", "tile_back", "tile_face")

# ----- the picture behind the table -----

BACKDROP_SIZE = 512
BACKDROP_CENTER = 255  # white in the middle: the tint shows as it is ...
BACKDROP_EDGE = 64  # ... to a dark grey (about the old near black once a lacquer-red tint multiplies it)
BACKDROP_FALLOFF = 1.5  # the vignette goes with the distance to this power
RING_SPACING = 32.0
RING_RADIUS = 11.0
RING_WIDTH = 1.3
RING_DARKEN = 30.0  # what a ring takes from the grey at the centre of the picture


def srgb_to_linear(value: int) -> float:
    unit = value / 255.0
    return unit / 12.92 if unit <= 0.04045 else ((unit + 0.055) / 1.055) ** 2.4


# ----- the geometry -----


def sub(a: Vec, b: Vec) -> Vec:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a: Vec, b: Vec) -> Vec:
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a: Vec, b: Vec) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def unit(a: Vec) -> Vec:
    length = math.sqrt(dot(a, a))
    return (a[0] / length, a[1] / length, a[2] / length)


class Placement:
    """A turn about Y by an angle (given as its cosine and sine, so that a right angle is exact) and a move."""

    def __init__(self, cos: float = 1.0, sin: float = 0.0, move: Vec = (0.0, 0.0, 0.0)) -> None:
        self.cos = cos
        self.sin = sin
        self.move = move

    def turn(self, p: Vec) -> Vec:
        return (p[0] * self.cos - p[2] * self.sin, p[1], p[0] * self.sin + p[2] * self.cos)

    def point(self, p: Vec) -> Vec:
        q = self.turn(p)
        return (q[0] + self.move[0], q[1] + self.move[1], q[2] + self.move[2])


QUARTER_TURNS = ((1.0, 0.0), (0.0, 1.0), (-1.0, 0.0), (0.0, -1.0))


class Mesh:
    """The vertices of one material. Every face is flat; its corners are put in the order that makes the front face look outward."""

    def __init__(self) -> None:
        self.positions: list[Vec] = []
        self.normals: list[Vec] = []
        self.uvs: list[tuple[float, float]] = []
        self.indices: list[int] = []

    def quad(self, corners: list[Vec], outward: Vec, uvs: Optional[list[tuple[float, float]]] = None) -> None:
        """`outward` points from the solid to the side the face is seen from; a quad whose corners wind the other way is turned round."""
        normal = unit(cross(sub(corners[1], corners[0]), sub(corners[2], corners[0])))
        order = [0, 1, 2, 3]
        if dot(normal, outward) < 0.0:
            order.reverse()
            normal = (-normal[0], -normal[1], -normal[2])
        base = len(self.positions)
        for corner in order:
            self.positions.append(corners[corner])
            self.normals.append(normal)
            self.uvs.append(uvs[corner] if uvs else (0.0, 0.0))
        self.indices += [base, base + 1, base + 2, base, base + 2, base + 3]


def face_uvs(tile_id: int) -> list[tuple[float, float]]:
    """The corners of a lying tile's top face, as `top_ring` lists them (-x -z, -x +z, +x +z, +x -z), in the atlas: the cell's top is -Z."""
    cell_x, cell_y = make_tiles.cell_origin(tile_id)
    x0, y0, x1, y1, _radius = make_tiles.BODY_FACE
    left = (cell_x + x0 + FACE_MARGIN) / make_tiles.ATLAS_W
    right = (cell_x + x1 - FACE_MARGIN) / make_tiles.ATLAS_W
    top = (cell_y + y0 + FACE_MARGIN) / make_tiles.ATLAS_H
    bottom = (cell_y + y1 - FACE_MARGIN) / make_tiles.ATLAS_H  # glTF's V runs down the image
    return [(left, top), (left, bottom), (right, bottom), (right, top)]


def add_tile(meshes: dict[str, Mesh], placement: Placement, base_y: float, top_material: str, uvs: Optional[list[tuple[float, float]]]) -> None:
    """A tile lying on the plane y = base_y with its centre over the placement's point: ivory sides and a sloped top edge, the top by its material."""
    half_w = TILE_WIDTH / 2
    half_l = TILE_LENGTH / 2
    top_y = base_y + TILE_THICKNESS
    slope_y = top_y - TILE_CHAMFER

    def ring(half_x: float, half_z: float, y: float) -> list[Vec]:
        return [placement.point(p) for p in ((-half_x, y, -half_z), (-half_x, y, half_z), (half_x, y, half_z), (half_x, y, -half_z))]

    top = ring(half_w - TILE_CHAMFER, half_l - TILE_CHAMFER, top_y)
    upper = ring(half_w, half_l, slope_y)
    lower = ring(half_w, half_l, base_y)
    centre = placement.point((0.0, base_y + TILE_THICKNESS / 2, 0.0))
    meshes[top_material].quad(top, (0.0, 1.0, 0.0), uvs)
    body = meshes["tile_body"]
    for corner in range(4):
        following = (corner + 1) % 4
        slope = [top[corner], top[following], upper[following], upper[corner]]
        body.quad(slope, outward_of(slope, centre), None)
        side = [upper[corner], upper[following], lower[following], lower[corner]]
        body.quad(side, outward_of(side, centre), None)


def outward_of(corners: list[Vec], centre: Vec) -> Vec:
    middle = (sum(c[0] for c in corners) / 4, sum(c[1] for c in corners) / 4, sum(c[2] for c in corners) / 4)
    return sub(middle, centre)


def add_box(mesh: Mesh, low: Vec, high: Vec, placement: Placement) -> None:
    """A box without its bottom face."""
    xs, ys, zs = ((low[i], high[i]) for i in range(3))
    centre = placement.point(tuple((low[i] + high[i]) / 2 for i in range(3)))

    def corner(x: int, y: int, z: int) -> Vec:
        return placement.point((xs[x], ys[y], zs[z]))

    faces = (
        [corner(0, 1, 0), corner(0, 1, 1), corner(1, 1, 1), corner(1, 1, 0)],  # top
        [corner(0, 0, 0), corner(0, 1, 0), corner(1, 1, 0), corner(1, 0, 0)],  # -z
        [corner(1, 0, 1), corner(1, 1, 1), corner(0, 1, 1), corner(0, 0, 1)],  # +z
        [corner(0, 0, 1), corner(0, 1, 1), corner(0, 1, 0), corner(0, 0, 0)],  # -x
        [corner(1, 0, 0), corner(1, 1, 0), corner(1, 1, 1), corner(1, 0, 1)],  # +x
    )
    for face in faces:
        mesh.quad(face, outward_of(face, centre), None)


def build_meshes() -> dict[str, Mesh]:
    meshes = {name: Mesh() for name in MATERIALS}
    meshes["felt"].quad(
        [(-FELT_HALF, 0.0, -FELT_HALF), (-FELT_HALF, 0.0, FELT_HALF), (FELT_HALF, 0.0, FELT_HALF), (FELT_HALF, 0.0, -FELT_HALF)],
        (0.0, 1.0, 0.0),
    )
    for cos, sin in QUARTER_TURNS:
        turn = Placement(cos, sin)
        # The rim: a slab along the north side, from the north west corner to the one slab short of the north east, so four close the ring
        add_box(meshes["rim"], (-RIM_OUTER, RIM_BOTTOM, -RIM_OUTER), (RIM_OUTER - RIM_WIDTH, RIM_TOP, -FELT_HALF), turn)
        # The wall: its stacks along the same side, each of two tiles lying back up
        for stack in range(WALL_STACKS):
            x = -WALL_SIDE / 2 + TILE_WIDTH * (stack + 0.5)
            z = -WALL_SIDE / 2 + TILE_LENGTH / 2
            for layer in range(WALL_HEIGHT):
                placement = Placement(cos, sin)
                placement.move = placement.point((x, 0.0, z))
                add_tile(meshes, placement, layer * TILE_THICKNESS, "tile_back", None)
    for row, ids in enumerate(FACE_UP_ROWS):
        z = (row - (len(FACE_UP_ROWS) - 1) / 2) * FACE_UP_ROW_PITCH
        for position, tile_id in enumerate(ids):
            x = (position - (len(ids) - 1) / 2) * FACE_UP_PITCH
            angle = ((position * 3) % 5 - 2) * FACE_UP_YAW_STEP
            add_tile(meshes, Placement(math.cos(angle), math.sin(angle), (x, 0.0, z)), 0.0, "tile_face", face_uvs(tile_id))
    return meshes


# ----- glTF -----

FLOAT = 5126
UNSIGNED_SHORT = 5123
UNSIGNED_INT = 5125
ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963
LINEAR = 9729
LINEAR_MIPMAP_LINEAR = 9987
CLAMP_TO_EDGE = 33071


class Glb:
    """The document and the binary chunk of one file."""

    def __init__(self) -> None:
        self.binary = bytearray()
        self.document: dict = {"asset": {"version": "2.0", "generator": "BagiMahjong make_table_models.py"}}

    def add(self, key: str, item: dict) -> int:
        items = self.document.setdefault(key, [])
        items.append(item)
        return len(items) - 1

    def view(self, data: bytes, target: Optional[int] = None) -> int:
        self.binary += bytes(-len(self.binary) % 4)
        view = {"buffer": 0, "byteOffset": len(self.binary), "byteLength": len(data)}
        if target is not None:
            view["target"] = target
        self.binary += data
        return self.add("bufferViews", view)

    def accessor(self, kind: str, component: int, rows: list, target: int, bounds: bool = False) -> int:
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[kind]
        letter = {FLOAT: "f", UNSIGNED_SHORT: "H", UNSIGNED_INT: "I"}[component]
        elements = [row if isinstance(row, tuple) else (row,) for row in rows]
        data = b"".join(struct.pack("<" + letter * width, *element) for element in elements)
        accessor = {"bufferView": self.view(data, target), "componentType": component, "count": len(elements), "type": kind}
        if bounds:
            accessor["min"] = [min(column) for column in zip(*elements)]
            accessor["max"] = [max(column) for column in zip(*elements)]
        return self.add("accessors", accessor)

    def to_bytes(self) -> bytes:
        document = dict(self.document)
        document["buffers"] = [{"byteLength": len(self.binary)}]
        text = json.dumps(document, separators=(",", ":")).encode("ascii")
        chunks = [(0x4E4F534A, text + b" " * (-len(text) % 4)), (0x004E4942, bytes(self.binary) + bytes(-len(self.binary) % 4))]
        body = b"".join(struct.pack("<II", len(data), kind) + data for kind, data in chunks)
        return struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body


def split_glb(data: bytes) -> tuple[dict, bytes]:
    """The document and the binary chunk of a file this script wrote."""
    magic, version, length = struct.unpack("<III", data[:12])
    if magic != 0x46546C67 or version != 2 or length != len(data):
        raise ValueError("not a binary glTF 2 file")
    position = 12
    document: dict = {}
    binary = b""
    while position < len(data):
        size, kind = struct.unpack("<II", data[position : position + 8])
        chunk_data = data[position + 8 : position + 8 + size]
        if kind == 0x4E4F534A:
            document = json.loads(chunk_data.decode("ascii"))
        elif kind == 0x004E4942:
            binary = chunk_data
        position += 8 + size
    return document, binary


def embedded_atlas(data: bytes) -> bytes:
    """The bytes of the image a committed model carries."""
    document, binary = split_glb(data)
    view = document["bufferViews"][document["images"][0]["bufferView"]]
    return binary[view["byteOffset"] : view["byteOffset"] + view["byteLength"]]


def build_model(atlas_png: bytes) -> bytes:
    meshes = build_meshes()
    glb = Glb()
    primitives = []
    material_colors = {"felt": FELT_COLOR, "rim": RIM_COLOR, "tile_body": IVORY_COLOR, "tile_back": BACK_COLOR, "tile_face": (255, 255, 255)}
    for material_index, name in enumerate(MATERIALS):
        mesh = meshes[name]
        wide = len(mesh.positions) > 0xFFFF
        attributes = {
            "POSITION": glb.accessor("VEC3", FLOAT, [tuple(p) for p in mesh.positions], ARRAY_BUFFER, bounds=True),
            "NORMAL": glb.accessor("VEC3", FLOAT, [tuple(n) for n in mesh.normals], ARRAY_BUFFER),
            "TEXCOORD_0": glb.accessor("VEC2", FLOAT, [tuple(uv) for uv in mesh.uvs], ARRAY_BUFFER),
        }
        indices = glb.accessor("SCALAR", UNSIGNED_INT if wide else UNSIGNED_SHORT, mesh.indices, ELEMENT_ARRAY_BUFFER)
        primitives.append({"attributes": attributes, "indices": indices, "material": material_index, "mode": 4})
    glb.add("images", {"bufferView": glb.view(atlas_png), "mimeType": "image/png"})
    glb.add("samplers", {"magFilter": LINEAR, "minFilter": LINEAR_MIPMAP_LINEAR, "wrapS": CLAMP_TO_EDGE, "wrapT": CLAMP_TO_EDGE})
    glb.add("textures", {"sampler": 0, "source": 0})
    for name in MATERIALS:
        color = material_colors[name]
        pbr = {"baseColorFactor": [round(srgb_to_linear(c), 6) for c in color] + [1.0], "metallicFactor": 0.0, "roughnessFactor": 0.85}
        if name == "tile_face":
            pbr["baseColorTexture"] = {"index": 0}
        glb.add("materials", {"name": name, "pbrMetallicRoughness": pbr})
    glb.add("meshes", {"name": "mahjong_table", "primitives": primitives})
    glb.add("nodes", {"name": "mahjong_table", "mesh": 0})
    glb.document["scene"] = 0
    glb.document["scenes"] = [{"nodes": [0]}]
    return glb.to_bytes()


# ----- PNG -----

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def encode_rgb_png(rows: list[bytes]) -> bytes:
    raw = b"".join(b"\x00" + row for row in rows)
    header = struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)
    return PNG_SIGNATURE + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def decode_rgb_png(data: bytes) -> list[bytes]:
    """Reads a PNG written by `encode_rgb_png`: the size of the backdrop, 8 bit RGB, no interlace, filter 0."""
    if data[:8] != PNG_SIGNATURE:
        raise ValueError("not a PNG file")
    position = 8
    header = b""
    compressed = b""
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position : position + 8])
        body = data[position + 8 : position + 8 + length]
        if kind == b"IHDR":
            header = body
        elif kind == b"IDAT":
            compressed += body
        position += 12 + length
    width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", header)
    if (width, height, depth, color_type, interlace) != (BACKDROP_SIZE, BACKDROP_SIZE, 8, 2, 0):
        raise ValueError(f"unexpected PNG header {width}x{height}, depth {depth}, colour type {color_type}, interlace {interlace}")
    raw = zlib.decompress(compressed)
    stride = BACKDROP_SIZE * 3 + 1
    rows = []
    for y in range(height):
        line = raw[y * stride : (y + 1) * stride]
        if line[0] != 0:
            raise ValueError(f"row {y} uses filter {line[0]}; the generator writes filter 0 only")
        rows.append(line[1:])
    return rows


def backdrop_rows() -> list[bytes]:
    """A radial grey vignette with a staggered field of faint rings (a pattern of our own) that fades toward the edge; every pixel has equal channels."""
    middle = (BACKDROP_SIZE - 1) / 2
    reach = middle * math.sqrt(2.0)
    rows = []
    for y in range(BACKDROP_SIZE):
        row = bytearray()
        for x in range(BACKDROP_SIZE):
            t = min(1.0, math.hypot(x - middle, y - middle) / reach) ** BACKDROP_FALLOFF
            nearest = ring_distance(x + 0.5, y + 0.5)
            ring = max(0.0, 1.0 - abs(nearest - RING_RADIUS) / RING_WIDTH) * (1.0 - t)
            value = BACKDROP_CENTER + (BACKDROP_EDGE - BACKDROP_CENTER) * t - RING_DARKEN * ring
            grey = max(0, min(255, int(value + 0.5)))
            row.extend((grey, grey, grey))
        rows.append(bytes(row))
    return rows


def ring_distance(x: float, y: float) -> float:
    """The distance to the nearest centre of the field: rows of centres RING_SPACING apart, every other row moved half a step."""
    best = RING_SPACING
    row = math.floor(y / RING_SPACING)
    for j in (row - 1, row, row + 1):
        shift = (j % 2) * RING_SPACING / 2
        column = math.floor((x - shift) / RING_SPACING)
        for i in (column, column + 1):
            best = min(best, math.hypot(x - (i * RING_SPACING + shift + RING_SPACING / 2), y - (j * RING_SPACING + RING_SPACING / 2)))
    return best


# ----- the check, the info, the writing -----


def check() -> int:
    failures = []
    try:
        committed = MODEL_PATH.read_bytes()
        embedded = embedded_atlas(committed)
        if build_model(embedded) != committed:
            failures.append(f"{MODEL_PATH.relative_to(ROOT)} differs from what the generator makes now")
        if make_tiles.decode_png(embedded) != make_tiles.decode_png(ATLAS_PATH.read_bytes()):
            failures.append(f"{MODEL_PATH.relative_to(ROOT)} carries an atlas that is not {ATLAS_PATH.relative_to(ROOT)}")
    except (OSError, ValueError, KeyError, zlib.error, struct.error) as error:
        failures.append(f"{MODEL_PATH.relative_to(ROOT)}: {error}")
    try:
        if decode_rgb_png(BACKDROP_PATH.read_bytes()) != backdrop_rows():
            failures.append(f"{BACKDROP_PATH.relative_to(ROOT)} differs from what the generator makes now")
    except (OSError, ValueError, zlib.error, struct.error) as error:
        failures.append(f"{BACKDROP_PATH.relative_to(ROOT)}: {error}")
    for failure in failures:
        print("make_table_models: " + failure, file=sys.stderr)
    if not failures:
        print(f"make_table_models: {MODEL_PATH.relative_to(ROOT)} and {BACKDROP_PATH.relative_to(ROOT)} are up to date")
    return 1 if failures else 0


def info() -> int:
    meshes = build_meshes()
    total = 0
    for name in MATERIALS:
        mesh = meshes[name]
        total += len(mesh.positions)
        print(f"  {name:10s} {len(mesh.positions):6d} vertices {len(mesh.indices) // 3:6d} triangles")
    wall = 4 * WALL_STACKS * WALL_HEIGHT
    print(f"{total} vertices, {wall + sum(len(ids) for ids in FACE_UP_ROWS)} tiles ({wall} in the wall)")
    print(f"tile {TILE_WIDTH:.4f} x {TILE_LENGTH} x {TILE_THICKNESS}, felt half {FELT_HALF:.4f}, rim outer {RIM_OUTER:.4f}, wall side {WALL_SIDE:.4f}")
    print(f"TABLE_RADIUS = {TABLE_RADIUS:.6f}")
    if MODEL_PATH.exists():
        print(f"{MODEL_PATH.relative_to(ROOT)}: {MODEL_PATH.stat().st_size} bytes")
    return 0


def write() -> int:
    MODEL_PATH.parent.mkdir(parents=True, exist_ok=True)
    MODEL_PATH.write_bytes(build_model(ATLAS_PATH.read_bytes()))
    BACKDROP_PATH.write_bytes(encode_rgb_png(backdrop_rows()))
    print(f"wrote {MODEL_PATH.relative_to(ROOT)} ({MODEL_PATH.stat().st_size} bytes) and {BACKDROP_PATH.relative_to(ROOT)} ({BACKDROP_PATH.stat().st_size} bytes)")
    return 0


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Makes the 3D table of the Mahjong home screen and the picture behind it.")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--check", action="store_true", help="exit 0 when the committed files are what the generator makes now")
    modes.add_argument("--info", action="store_true", help="print the counts of the model")
    arguments = parser.parse_args(argv)
    if arguments.info:
        return info()
    return check() if arguments.check else write()


if __name__ == "__main__":
    sys.exit(main())
