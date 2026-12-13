#!/usr/bin/env python3
"""Renders assets/ui/key_topdown.png: a top-down "photo" of the project's own key model.

Source: assets/models/items/3dexter/key.obj + key.png (3Dexter3D, CC0 1.0), the same mesh the game
shows. Standard library only: a tiny software rasteriser with a texture lookup, 4x4 supersampling and a
transparent background. The model lies in the XZ plane with its top face towards +Y, so a top-down view
simply drops Y. The image is rotated 45 degrees so the key reads as an inventory icon.

Usage (from the repository root):  python tools/generate_key_icon.py
"""
import math
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / "assets/models/items/3dexter/key.obj"
TEXTURE = ROOT / "assets/models/items/3dexter/key.png"
OUTPUT = ROOT / "assets/ui/key_topdown.png"
SIZE = 256          # final side in pixels
SUPERSAMPLE = 4     # samples per pixel side
MARGIN = 0.06       # fraction of the image kept empty around the key
ROTATION_DEG = 45.0
GAIN = 1.65         # the source texture is dark brown; lift it so it reads on a dark slot


def read_png(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG: %s" % path)
    pos, idat, header, palette = 8, b"", None, None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            idat += body
    width, height, depth, color, _, _, interlace = header
    if depth != 8 or interlace != 0 or color not in (0, 2, 3, 6):
        raise ValueError("unsupported PNG layout (depth=%d color=%d interlace=%d)" % (depth, color, interlace))
    channels = {0: 1, 2: 3, 3: 1, 6: 4}[color]
    stride = width * channels
    raw = zlib.decompress(idat)
    rows, prev = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + b) & 255
            elif kind == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
                line[i] = (line[i] + pred) & 255
        rows.append(line)
        prev = line
    pixels = []
    for line in rows:
        row = []
        for x in range(width):
            if color == 3:
                index = line[x]
                row.append((palette[index * 3], palette[index * 3 + 1], palette[index * 3 + 2]))
            elif color == 0:
                row.append((line[x],) * 3)
            else:
                row.append((line[x * channels], line[x * channels + 1], line[x * channels + 2]))
        pixels.append(row)
    return width, height, pixels


def write_png(path, width, height, rgba):
    rows = b"".join(b"\x00" + bytes(rgba[y * width * 4:(y + 1) * width * 4]) for y in range(height))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def parse_obj(path):
    vertices, uvs, triangles = [], [], []
    for line in path.read_text().splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "v":
            vertices.append(tuple(float(v) for v in parts[1:4]))
        elif parts[0] == "vt":
            uvs.append((float(parts[1]), float(parts[2])))
        elif parts[0] == "f":
            corners = []
            for token in parts[1:]:
                fields = token.split("/")
                corners.append((int(fields[0]) - 1, int(fields[1]) - 1 if len(fields) > 1 and fields[1] else -1))
            for i in range(1, len(corners) - 1):
                triangles.append((corners[0], corners[i], corners[i + 1]))
    return vertices, uvs, triangles


def main():
    vertices, uvs, triangles = parse_obj(MODEL)
    tex_w, tex_h, texture = read_png(TEXTURE)
    angle = math.radians(ROTATION_DEG)
    cos_a, sin_a = math.cos(angle), math.sin(angle)

    # Top-down: image x = model x, image y = -model z (so +z points up), then rotate.
    projected = []
    for x, y, z in vertices:
        px, py = x, -z
        projected.append((px * cos_a - py * sin_a, px * sin_a + py * cos_a, y))
    xs, ys = [p[0] for p in projected], [p[1] for p in projected]
    extent = max(max(xs) - min(xs), max(ys) - min(ys))
    scale = SIZE * (1.0 - 2.0 * MARGIN) * SUPERSAMPLE / extent
    cx, cy = (max(xs) + min(xs)) * 0.5, (max(ys) + min(ys)) * 0.5
    big = SIZE * SUPERSAMPLE
    to_pixel = [((p[0] - cx) * scale + big * 0.5, (p[1] - cy) * scale + big * 0.5, p[2]) for p in projected]

    depth = [-1e9] * (big * big)
    color = [None] * (big * big)
    for tri in triangles:
        (a, ta), (b, tb), (c, tc) = tri
        pa, pb, pc = to_pixel[a], to_pixel[b], to_pixel[c]
        area = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])
        if abs(area) < 1e-9:
            continue
        # Only the top face (+Y) is visible from above; keep the one whose model-space normal points up.
        v0, v1, v2 = vertices[a], vertices[b], vertices[c]
        e1 = (v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2])
        e2 = (v2[0] - v0[0], v2[1] - v0[1], v2[2] - v0[2])
        normal_y = e1[2] * e2[0] - e1[0] * e2[2]
        if normal_y <= 0.0:
            continue
        min_x = max(0, int(math.floor(min(pa[0], pb[0], pc[0]))))
        max_x = min(big - 1, int(math.ceil(max(pa[0], pb[0], pc[0]))))
        min_y = max(0, int(math.floor(min(pa[1], pb[1], pc[1]))))
        max_y = min(big - 1, int(math.ceil(max(pa[1], pb[1], pc[1]))))
        for py in range(min_y, max_y + 1):
            for px in range(min_x, max_x + 1):
                sx, sy = px + 0.5, py + 0.5
                w0 = ((pb[0] - sx) * (pc[1] - sy) - (pb[1] - sy) * (pc[0] - sx)) / area
                w1 = ((pc[0] - sx) * (pa[1] - sy) - (pc[1] - sy) * (pa[0] - sx)) / area
                w2 = 1.0 - w0 - w1
                if w0 < 0 or w1 < 0 or w2 < 0:
                    continue
                height = w0 * pa[2] + w1 * pb[2] + w2 * pc[2]
                if height <= depth[py * big + px]:
                    continue
                depth[py * big + px] = height
                if ta >= 0 and tb >= 0 and tc >= 0:
                    u = w0 * uvs[ta][0] + w1 * uvs[tb][0] + w2 * uvs[tc][0]
                    v = w0 * uvs[ta][1] + w1 * uvs[tb][1] + w2 * uvs[tc][1]
                    texel = texture[min(tex_h - 1, max(0, int((1.0 - v) * tex_h)))][min(tex_w - 1, max(0, int(u * tex_w)))]
                else:
                    texel = (150, 140, 120)
                color[py * big + px] = texel

    out = bytearray(SIZE * SIZE * 4)
    for oy in range(SIZE):
        for ox in range(SIZE):
            r = g = b = hits = 0
            for sy in range(SUPERSAMPLE):
                for sx in range(SUPERSAMPLE):
                    sample = color[(oy * SUPERSAMPLE + sy) * big + ox * SUPERSAMPLE + sx]
                    if sample is not None:
                        r, g, b, hits = r + sample[0], g + sample[1], b + sample[2], hits + 1
            if hits:
                o = (oy * SIZE + ox) * 4
                out[o] = min(255, int(r / hits * GAIN))
                out[o + 1] = min(255, int(g / hits * GAIN))
                out[o + 2] = min(255, int(b / hits * GAIN))
                out[o + 3] = int(255 * hits / (SUPERSAMPLE * SUPERSAMPLE))
    covered = sum(1 for i in range(3, len(out), 4) if out[i] > 0)
    if covered < SIZE * SIZE * 0.03:
        sys.exit("The render is almost empty (%d px): check the model orientation." % covered)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    write_png(OUTPUT, SIZE, SIZE, out)
    print("Wrote %s (%d covered pixels)" % (OUTPUT.relative_to(ROOT), covered))


if __name__ == "__main__":
    main()
