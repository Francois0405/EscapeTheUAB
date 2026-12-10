"""KTX2 helpers for the Quest ASTC sidecars: a strict validator (mirror of src/platform/android/Ktx2Parser.h)
and a writer used to build tiny fixtures for tests. No third-party dependencies."""

from __future__ import annotations

import struct

IDENTIFIER = b"\xabKTX 20\xbb\r\n\x1a\n"
# (block_w, block_h) -> vkFormat for the UNORM variant; sRGB is +1.
VK_ASTC_UNORM = {(4, 4): 157, (5, 4): 159, (5, 5): 161, (6, 5): 163, (6, 6): 165, (8, 5): 167, (8, 6): 169, (8, 8): 171}
_VK_TO_BLOCK = {v: (k, False) for k, v in VK_ASTC_UNORM.items()} | {v + 1: (k, True) for k, v in VK_ASTC_UNORM.items()}
MAX_DIMENSION = 16384


class Ktx2Error(ValueError):
    pass


def parse_ktx2(data: bytes) -> dict:
    """Validate a KTX2 ASTC LDR container (supercompression none). Returns format info or raises Ktx2Error."""
    if len(data) < 80:
        raise Ktx2Error("file too small")
    if data[:12] != IDENTIFIER:
        raise Ktx2Error("bad KTX2 identifier")
    (vk, _type_size, width, height, depth, layers, faces, level_count, supercompression,
     dfd_off, dfd_len, kvd_off, kvd_len) = struct.unpack_from("<13I", data, 12)
    sgd_off, sgd_len = struct.unpack_from("<2Q", data, 64)
    if vk not in _VK_TO_BLOCK:
        raise Ktx2Error(f"unsupported vkFormat {vk}")
    (block_w, block_h), srgb = _VK_TO_BLOCK[vk]
    if supercompression != 0:
        raise Ktx2Error("supercompression not supported")
    if depth > 1 or layers > 1 or faces != 1:
        raise Ktx2Error("unsupported layout (3D/array/cube)")
    if not (0 < width <= MAX_DIMENSION and 0 < height <= MAX_DIMENSION):
        raise Ktx2Error("bad dimensions")
    max_levels = max(width, height).bit_length()
    if not 1 <= level_count <= max_levels:
        raise Ktx2Error("bad level count")
    for offset, length in ((dfd_off, dfd_len), (kvd_off, kvd_len), (sgd_off, sgd_len)):
        if offset > len(data) or length > len(data) - offset:
            raise Ktx2Error("descriptor range outside the file")
    if 80 + level_count * 24 > len(data):
        raise Ktx2Error("truncated level index")
    levels = []
    for level in range(level_count):
        offset, length, uncompressed = struct.unpack_from("<3Q", data, 80 + level * 24)
        lw, lh = max(1, width >> level), max(1, height >> level)
        expected = -(-lw // block_w) * -(-lh // block_h) * 16
        if length != expected or uncompressed != expected:
            raise Ktx2Error(f"level {level} size does not match the ASTC block count")
        if offset > len(data) or length > len(data) - offset:
            raise Ktx2Error(f"level {level} outside the file")
        levels.append({"offset": offset, "length": length, "width": lw, "height": lh})
    return {"vkFormat": vk, "block": (block_w, block_h), "srgb": srgb, "width": width, "height": height, "levels": levels}


def build_astc_ktx2(width: int, height: int, block: tuple[int, int] = (6, 6), srgb: bool = True,
                    levels: int | None = None, color: tuple[int, int, int, int] = (0x8000, 0x8000, 0x8000, 0xFFFF)) -> bytes:
    """Hand-built KTX2 whose payload is ASTC void-extent (constant colour) blocks: valid ASTC, no encoder needed.
    The colour is RGBA16 UNORM. Rights: generated here from constants, no third-party content."""
    if block not in VK_ASTC_UNORM:
        raise ValueError(f"unsupported ASTC block {block}")
    if levels is None:
        levels = max(width, height).bit_length()
    vk = VK_ASTC_UNORM[block] + (1 if srgb else 0)
    void_block = bytes([0xFC, 0xFD]) + b"\xff" * 6 + struct.pack("<4H", *color)
    header = bytearray(IDENTIFIER)
    header += struct.pack("<9I", vk, 1, width, height, 0, 0, 1, levels, 0)
    header += struct.pack("<4I", 0, 0, 0, 0) + struct.pack("<2Q", 0, 0)
    entries, payload, cursor = [], bytearray(), 80 + levels * 24
    for level in range(levels):
        lw, lh = max(1, width >> level), max(1, height >> level)
        length = -(-lw // block[0]) * -(-lh // block[1]) * 16
        entries.append(struct.pack("<3Q", cursor + len(payload), length, length))
        payload += void_block * (length // 16)
    return bytes(header) + b"".join(entries) + bytes(payload)
