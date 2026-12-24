#!/usr/bin/env python3
"""Replay F6 texture captures offline and export RDP-ready tiles and palettes."""
import argparse
import json
from pathlib import Path
import struct
import zlib


VRAM_WIDTH = 1024
VRAM_HEIGHT = 512
TILE_WIDTH = 64
TILE_HEIGHT = (64, 32, 16)


def rgba5551(word):
    if word == 0:
        return 0
    return ((word & 31) << 11) | ((word & 0x3E0) << 1) | ((word & 0x7C00) >> 9) | 1


class Capture:
    def __init__(self):
        self.words = bytearray(VRAM_WIDTH * VRAM_HEIGHT * 2)

    @staticmethod
    def offset(x, y):
        return ((y % VRAM_HEIGHT) * VRAM_WIDTH + x % VRAM_WIDTH) * 2

    def word(self, x, y):
        return struct.unpack_from(">H", self.words, self.offset(x, y))[0]

    def upload(self, x, y, width, height, data):
        for row in range(height):
            column = 0
            while column < width:
                first = (x + column) % VRAM_WIDTH
                count = min(width - column, VRAM_WIDTH - first)
                offset = self.offset(first, y + row)
                source = (row * width + column) * 2
                self.words[offset:offset + count * 2] = data[source:source + count * 2]
                column += count

    def apply(self, event, directory):
        operation = event["operation"]
        x, y, w, h = (event[name] for name in ("x", "y", "width", "height"))
        if w <= 0 or h <= 0 or operation == "store":
            return
        if operation == "move":
            dx, dy = event["dst_x"], event["dst_y"]
            reverse = (dy, dx) > (y, x)
            rows = range(h - 1, -1, -1) if reverse else range(h)
            columns = range(w - 1, -1, -1) if reverse else range(w)
            for row in rows:
                for column in columns:
                    src = self.offset(x + column, y + row)
                    dst = self.offset(dx + column, dy + row)
                    self.words[dst:dst + 2] = self.words[src:src + 2]
            return
        if operation == "clear":
            data = struct.pack(">H", event["color"]) * (w * h)
        elif operation in {"load", "clut", "tpage"}:
            data = (directory / event["payload"]).read_bytes()
            if len(data) != 2 * w * h or f"{zlib.crc32(data):08x}" != event["crc32"]:
                raise ValueError(f"invalid data for frame {event['frame']}")
        else:
            raise ValueError(f"unknown operation {operation!r}")
        self.upload(x, y, w, h, data)

    def tile(self, page, fmt, u, v):
        height = TILE_HEIGHT[fmt] if fmt in (0, 1, 2) else 0
        if not (height and 0 <= u < 256 and 0 <= v < 256 and u % 64 == v % height == 0):
            raise ValueError("expected an aligned CI4, CI8 or RGBA16 tile")
        x = (page & 15) * 64 + (u >> (2 - fmt))
        y = ((page >> 4) & 1) * 256 + v
        data = bytearray()
        for row in range(height):
            for i in range(TILE_WIDTH >> (2 - fmt)):
                word = self.word(x + i, y + row)
                if fmt == 0:
                    data.extend(((word & 15) * 16 + ((word >> 4) & 15),
                                 ((word >> 8) & 15) * 16 + (word >> 12)))
                elif fmt == 1:
                    data.extend((word & 255, word >> 8))
                else:
                    data.extend(struct.pack(">H", rgba5551(word)))
        return data

    def palette(self, clut, fmt):
        if fmt not in (0, 1):
            raise ValueError("expected a CI4 or CI8 palette")
        x, y = (clut & 63) * 16, (clut >> 6) & 511
        words = [self.word(x + i, y) for i in range(16 if fmt == 0 else 256)]
        rgba = [rgba5551(word) for word in words]
        opaque = [color if not word & 0x8000 else 0 for color, word in zip(rgba, words)]
        translucent = [color if word & 0x8000 else 0 for color, word in zip(rgba, words)]
        return struct.pack(f">{len(words) * 3}H", *rgba, *opaque, *translucent)


def pack_requests(events, requests, directory):
    if not requests:
        raise ValueError("no texture requests in capture")
    image = Capture()
    pool, index = bytearray(), []
    offsets = {}
    applied = 0
    for request in requests:
        epoch = request["epoch"]
        if not applied <= epoch <= len(events):
            raise ValueError(f"request epoch {epoch} out of order or outside capture")
        for event in events[applied:epoch]:
            image.apply(event, directory)
        applied = epoch
        kind, key = request["kind"], request["key"]
        data = bytes(image.tile(*key) if kind == "tile" else image.palette(*key))
        checksum = f"{zlib.crc32(data):08x}"
        if checksum != request["crc32"]:
            raise ValueError(f"frame {request['frame']} {kind} {key}: "
                             f"runtime CRC {request['crc32']}, offline CRC {checksum}")
        if data not in offsets:
            offsets[data] = len(pool)
            pool.extend(data)
        index.append({**request, "offset": offsets[data], "size": len(data)})
    return pool, index


def sig_be16(raw: bytes) -> tuple[int, int]:
    """Match texture_atlas.c: CRC32 + FNV-1a over big-endian u16 words."""
    crc = zlib.crc32(raw) & 0xFFFFFFFF
    fnv = 2166136261
    for b in raw:
        fnv = ((fnv ^ b) * 16777619) & 0xFFFFFFFF
    return crc, fnv


def lz4_compress_block(src: bytes) -> bytes:
    """LZ4 block encoder matching texture_atlas.c::lz4_decompress_block."""
    n = len(src)
    if n < 13:
        return src
    out = bytearray()
    anchor = 0
    i = 0
    ht: dict[bytes, list[int]] = {}
    while i < n - 12:
        key = src[i:i + 4]
        cands = ht.get(key)
        best_len = 0
        best_ref = -1
        if cands:
            for ref in reversed(cands):
                if i - ref > 65535:
                    break
                ml = 0
                lim = n - 5 - i
                while ml < lim and src[ref + ml] == src[i + ml]:
                    ml += 1
                if ml > best_len:
                    best_len = ml
                    best_ref = ref
        ht.setdefault(key, []).append(i)
        if best_len >= 4:
            lit_len = i - anchor
            m_tok = best_len - 4
            out.append((min(lit_len, 15) << 4) | min(m_tok, 15))
            if lit_len >= 15:
                rem = lit_len - 15
                while rem >= 255:
                    out.append(255)
                    rem -= 255
                out.append(rem)
            out.extend(src[anchor:i])
            dist = i - best_ref
            out.extend((dist & 0xFF, (dist >> 8) & 0xFF))
            if m_tok >= 15:
                rem = m_tok - 15
                while rem >= 255:
                    out.append(255)
                    rem -= 255
                out.append(rem)
            for k in range(i + 1, min(i + best_len, n - 12)):
                ht.setdefault(src[k:k + 4], []).append(k)
            i += best_len
            anchor = i
        else:
            i += 1
    lit_len = n - anchor
    out.append(min(lit_len, 15) << 4)
    if lit_len >= 15:
        rem = lit_len - 15
        while rem >= 255:
            out.append(255)
            rem -= 255
        out.append(rem)
    out.extend(src[anchor:])
    return bytes(out) if len(out) < len(src) else src


def lz4_decompress_block(src: bytes, dst_cap: int) -> bytes:
    """Reference LZ4 block decoder matching texture_atlas.c."""
    out = bytearray()
    ip = 0
    n = len(src)
    while ip < n:
        tok = src[ip]
        ip += 1
        lit_len = tok >> 4
        if lit_len == 15:
            while True:
                b = src[ip]
                ip += 1
                lit_len += b
                if b != 255:
                    break
        if ip + lit_len > n or len(out) + lit_len > dst_cap:
            raise ValueError("LZ4 literal overflow")
        out.extend(src[ip:ip + lit_len])
        ip += lit_len
        if ip >= n:
            break
        dist = src[ip] | (src[ip + 1] << 8)
        ip += 2
        if dist == 0 or dist > len(out):
            raise ValueError("LZ4 invalid offset")
        match_len = (tok & 0x0F) + 4
        if (tok & 0x0F) == 15:
            while True:
                b = src[ip]
                ip += 1
                match_len += b
                if b != 255:
                    break
        if len(out) + match_len > dst_cap:
            raise ValueError("LZ4 match overflow")
        ref = len(out) - dist
        for i in range(match_len):
            out.append(out[ref + i])
    return bytes(out)


def encode_hta3(entries, compress: bool = True):
    """Encode (x, y, w, h, fmt, raw) -> cooked bytes into compact HTA3 format.

    Raw pixels are NOT stored; each asset stores (crc32, fnv1a) + (x, y, w, h, fmt).
    2 KiB TMEM tiles and cooked palettes are deduplicated into pools and optionally
    LZ4-block compressed individually for fast random access on N64.
    """
    if not 0 < len(entries) <= 4096:
        raise ValueError(f"expected 1 to 4096 distinct uploads, got {len(entries)}")

    tile_ids_map: dict[bytes, int] = {}
    unique_tiles: list[bytes] = []
    pal_ids_map: dict[bytes, int] = {}
    unique_pals: list[bytes] = []

    asset_meta = []
    tile_id_tables = bytearray()

    for (x, y, w, h, fmt, raw), cooked in entries.items():
        crc, fnv = sig_be16(raw)
        if fmt >= 3:
            cbytes = bytes(cooked)
            pid = pal_ids_map.get(cbytes)
            if pid is None:
                pid = len(unique_pals)
                pal_ids_map[cbytes] = pid
                unique_pals.append(cbytes)
            asset_meta.append((x, y, w, h, crc, fnv, pid, fmt, None))
        else:
            if len(cooked) % 2048 != 0:
                raise ValueError(f"tile blob size {len(cooked)} not multiple of 2048")
            ids = []
            for off in range(0, len(cooked), 2048):
                tb = bytes(cooked[off:off + 2048])
                tid = tile_ids_map.get(tb)
                if tid is None:
                    tid = len(unique_tiles)
                    tile_ids_map[tb] = tid
                    unique_tiles.append(tb)
                ids.append(tid)
            asset_meta.append((x, y, w, h, crc, fnv, len(tile_id_tables), fmt, ids))
            tile_id_tables.extend(struct.pack(f">{len(ids)}H", *ids))

    if len(unique_tiles) > 16384 or len(unique_pals) > 4096:
        raise ValueError("pool count exceeds HTA3 limits")

    flags = 1 if compress else 0
    header_size = 20
    assets_size = len(asset_meta) * 24
    tiles_table_size = len(unique_tiles) * 8
    pals_table_size = len(unique_pals) * 8
    data_start = header_size + assets_size + tiles_table_size + pals_table_size

    out_assets = bytearray()
    for x, y, w, h, crc, fnv, ref, fmt, ids in asset_meta:
        index_offset = ref if fmt >= 3 else (data_start + ref)
        out_assets.extend(struct.pack(">4H4I", x, y, w, h, crc, fnv, index_offset, fmt))

    blobs = bytearray()
    blobs.extend(tile_id_tables)
    # Pad to 4 bytes for neat alignment
    while (data_start + len(blobs)) & 3:
        blobs.append(0)

    out_tile_pool = bytearray()
    for tb in unique_tiles:
        enc = lz4_compress_block(tb) if compress else tb
        out_tile_pool.extend(struct.pack(">IHH", data_start + len(blobs), len(enc), 0))
        blobs.extend(enc)

    out_pal_pool = bytearray()
    for pb in unique_pals:
        enc = lz4_compress_block(pb) if compress else pb
        out_pal_pool.extend(struct.pack(">IHH", data_start + len(blobs), len(enc), len(pb)))
        blobs.extend(enc)

    header = struct.pack(">4s4I", b"HTA3", len(asset_meta), len(unique_tiles), len(unique_pals), flags)
    result = bytes(header + out_assets + out_tile_pool + out_pal_pool + blobs)
    stats = {
        "assets": len(asset_meta),
        "total_tiles": len(tile_id_tables) // 2,
        "unique_tiles": len(unique_tiles),
        "unique_pals": len(unique_pals),
        "raw_unique_bytes": len(unique_tiles) * 2048 + sum(len(p) for p in unique_pals),
        "compressed_bytes": len(result),
    }
    return result, stats


def convert_hta2_to_hta3(hta2_bytes: bytes, compress: bool = True):
    """Losslessly upgrade an existing HTA2 atlas binary to HTA3."""
    magic, count = struct.unpack_from(">4sI", hta2_bytes, 0)
    if magic != b"HTA2":
        raise ValueError(f"expected HTA2 magic, got {magic!r}")
    entries = {}
    off = 8
    for _ in range(count):
        x, y, w, h, ro, to, fmt = struct.unpack_from(">4H3I", hta2_bytes, off)
        off += 20
        raw_len = w * h * 2
        if fmt >= 3:
            cooked_len = raw_len * 3
        else:
            bw, bh = 16 << fmt, 64 >> fmt
            lx = ((x + bw - 1) // bw) * bw
            ly = ((y + bh - 1) // bh) * bh
            cols = (x + w - lx) // bw
            rows = (y + h - ly) // bh
            cooked_len = cols * rows * 2048
        raw = hta2_bytes[ro:ro + raw_len]
        cooked = hta2_bytes[to:to + cooked_len]
        entries[(x, y, w, h, fmt, raw)] = cooked
    return encode_hta3(entries, compress=compress)


def verify_hta3(data: bytes) -> dict:
    """Parse an HTA3 atlas and verify every tile and palette decompresses cleanly."""
    if len(data) < 20:
        raise ValueError("HTA3 too small")
    magic, count, nt, np, flags = struct.unpack_from(">4s4I", data, 0)
    if magic != b"HTA3":
        raise ValueError(f"bad magic {magic!r}")
    assets_off = 20
    tiles_off = assets_off + count * 24
    pals_off = tiles_off + nt * 8
    start = pals_off + np * 8
    if start > len(data):
        raise ValueError("truncated tables")

    tile_entries = [struct.unpack_from(">IHH", data, tiles_off + i * 8) for i in range(nt)]
    pal_entries = [struct.unpack_from(">IHH", data, pals_off + i * 8) for i in range(np)]

    for i, (off, csz, _) in enumerate(tile_entries):
        if off < start or off + csz > len(data) or csz == 0 or csz > 2048:
            raise ValueError(f"bad tile pool entry {i}")
        blob = data[off:off + csz]
        dec = blob if csz == 2048 else lz4_decompress_block(blob, 2048)
        if len(dec) != 2048:
            raise ValueError(f"tile {i} decoded to {len(dec)} bytes")

    for i, (off, csz, usz) in enumerate(pal_entries):
        if off < start or off + csz > len(data) or usz not in (96, 1536) or csz == 0 or csz > usz:
            raise ValueError(f"bad palette pool entry {i}")
        blob = data[off:off + csz]
        dec = blob if csz == usz else lz4_decompress_block(blob, usz)
        if len(dec) != usz:
            raise ValueError(f"palette {i} decoded to {len(dec)} bytes")

    total_tile_refs = 0
    for i in range(count):
        x, y, w, h, crc, fnv, ref, fmt = struct.unpack_from(">4H4I", data, assets_off + i * 24)
        if fmt >= 3:
            if ref >= np:
                raise ValueError(f"asset {i} palette id {ref} out of range")
        else:
            bw, bh = 16 << fmt, 64 >> fmt
            lx = ((x + bw - 1) // bw) * bw
            ly = ((y + bh - 1) // bh) * bh
            cols = (x + w - lx) // bw
            rows = (y + h - ly) // bh
            ntiles = cols * rows
            if ref < start or ref + ntiles * 2 > len(data):
                raise ValueError(f"asset {i} tile index out of range")
            ids = struct.unpack_from(f">{ntiles}H", data, ref)
            for tid in ids:
                if tid >= nt:
                    raise ValueError(f"asset {i} references bad tile id {tid}")
            total_tile_refs += ntiles

    return {
        "assets": count,
        "total_tile_refs": total_tile_refs,
        "unique_tiles": nt,
        "unique_pals": np,
        "flags": flags,
        "bytes": len(data),
    }


def collect_direct_uploads(events, requests, directory, weights=None):
    used_tiles = set()
    tile_hits_map: dict[tuple[int, int, int], int] = {}
    for request in requests:
        if request["kind"] == "tile":
            page, fmt, u, v = request["key"]
            x = (page & 15) * 64 + (u >> (2 - fmt))
            y = (page >> 4) * 256 + v
            used_tiles.add((fmt, x, y))
            tile_hits_map[(fmt, x, y)] = tile_hits_map.get((fmt, x, y), 0) + 1

    entries = {}
    entry_weights = weights if weights is not None else {}
    for event in events:
        operation = event["operation"]
        if operation not in {"load", "tpage"}:
            continue
        x, y, width, height = (event[k] for k in ("x", "y", "width", "height"))
        if not (0 <= x < VRAM_WIDTH and 0 <= y < VRAM_HEIGHT and
                0 < width <= VRAM_WIDTH - x and 0 < height <= VRAM_HEIGHT - y):
            continue
        formats = (event["format"],) if operation == "tpage" else (0, 1, 2)
        best = None
        for fmt in formats:
            if fmt not in (0, 1, 2):
                continue
            bw, bh = 16 << fmt, TILE_HEIGHT[fmt]
            columns = range((x + bw - 1) // bw * bw, x + width - bw + 1, bw)
            rows = range((y + bh - 1) // bh * bh, y + height - bh + 1, bh)
            if not columns or not rows:
                continue
            hits = sum(tile_hits_map.get((fmt, column, row), 0) for row in rows for column in columns)
            if operation == "load" and not hits:
                continue
            if best is None or hits > best[0]:
                best = hits, fmt, rows, columns
        if best is None:
            continue
        hits, fmt, rows, columns = best
        raw = (directory / event["payload"]).read_bytes()
        key = (x, y, width, height, fmt, raw)
        entry_weights[key] = entry_weights.get(key, 0) + max(1, hits)
        if key in entries:
            continue
        source = Capture()
        source.apply(event, directory)
        tiles = bytearray()
        for row in rows:
            for column in columns:
                page = column // 64 | ((row // 256) << 4)
                u = (column % 64) << (2 - fmt)
                tiles.extend(source.tile(page, fmt, u, row % 256))
        entries[key] = tiles
    # Palette colors are keyed by their exact source words, including STP.
    image = Capture()
    applied = 0
    for request in requests:
        if request["kind"] != "palette":
            continue
        epoch = request["epoch"]
        if not applied <= epoch <= len(events):
            raise ValueError("palette request references an invalid epoch")
        for event in events[applied:epoch]:
            image.apply(event, directory)
        applied = epoch
        clut, fmt = request["key"]
        x, y = (clut & 63) * 16, (clut >> 6) & 511
        width = 16 if fmt == 0 else 256
        words = [image.word(x + column, y) for column in range(width)]
        raw = struct.pack(f">{width}H", *words)
        cooked = image.palette(clut, fmt)
        if f"{zlib.crc32(cooked):08x}" != request["crc32"]:
            raise ValueError(f"palette CRC differs at frame {request['frame']}")
        key = (x, y, width, 1, fmt + 3, raw)
        entries[key] = cooked
        entry_weights[key] = entry_weights.get(key, 0) + 1

    return entries


def merge_captures(pairs, compress: bool = True, budget_bytes: int | None = None):
    """Merge multiple (manifest_path, payload_dir) captures into one HTA3 atlas.

    Deduplicates uploads, 2 KiB tiles, and palettes globally. When budget_bytes is
    given, packs assets in descending request-hit priority (palettes first for ties)
    until the encoded HTA3 size would exceed budget_bytes.
    """
    all_entries = {}
    all_weights: dict = {}
    for man_path, pay_dir in pairs:
        manifest = json.loads(Path(man_path).read_text(encoding="utf-8"))
        if manifest["version"] != 1:
            raise ValueError(f"unsupported manifest version in {man_path}")
        sub = collect_direct_uploads(
            manifest["events"], manifest.get("requests", []), Path(pay_dir), all_weights
        )
        all_entries.update(sub)

    if not all_entries:
        raise ValueError("no aligned uploads found across captures")

    # Sort descending by (weight, is_palette, -cooked_size) so hot assets & tiny palettes fit first.
    ranked = sorted(
        all_entries.items(),
        key=lambda kv: (all_weights.get(kv[0], 0), 1 if kv[0][4] >= 3 else 0, -len(kv[1])),
        reverse=True,
    )
    total_weight = sum(all_weights.get(k, 1) for k, _ in ranked)

    if budget_bytes is None:
        data, stats = encode_hta3(dict(ranked), compress=compress)
        stats["dropped_assets"] = 0
        stats["coverage_pct"] = 100.0
        return data, stats

    # Pre-compress unique tiles & palettes once for fast greedy budget packing.
    tile_pool_enc: dict[bytes, int] = {}
    pal_pool_enc: dict[bytes, int] = {}

    def item_delta_bytes(key, cooked):
        fmt = key[4]
        if fmt >= 3:
            cbytes = bytes(cooked)
            cost = 24  # asset record
            if cbytes not in pal_pool_enc:
                enc = lz4_compress_block(cbytes) if compress else cbytes
                cost += 8 + len(enc)
            return cost, [], [cbytes]
        ntiles = len(cooked) // 2048
        cost = 24 + ntiles * 2
        new_tiles = []
        seen_local = set()
        for off in range(0, len(cooked), 2048):
            tb = bytes(cooked[off:off + 2048])
            if tb not in tile_pool_enc and tb not in seen_local:
                seen_local.add(tb)
                enc = lz4_compress_block(tb) if compress else tb
                cost += 8 + len(enc)
                new_tiles.append((tb, len(enc)))
        return cost, new_tiles, []

    chosen = {}
    est_bytes = 20 + 4  # header + worst-case alignment pad
    chosen_weight = 0
    dropped = 0
    for key, cooked in ranked:
        delta, new_tiles, new_pals = item_delta_bytes(key, cooked)
        if est_bytes + delta <= budget_bytes:
            chosen[key] = cooked
            est_bytes += delta
            chosen_weight += all_weights.get(key, 1)
            for tb, elen in new_tiles:
                tile_pool_enc[tb] = elen
            for pb in new_pals:
                enc = lz4_compress_block(pb) if compress else pb
                pal_pool_enc[pb] = len(enc)
        else:
            dropped += 1

    if not chosen:
        raise ValueError(f"budget_bytes={budget_bytes} too small even for a single asset")

    data, stats = encode_hta3(chosen, compress=compress)
    # Trim if alignment pushed a few bytes over budget (should not happen due to +4 pad)
    while len(data) > budget_bytes and len(chosen) > 1:
        last_key = list(chosen.keys())[-1]
        chosen_weight -= all_weights.get(last_key, 1)
        del chosen[last_key]
        dropped += 1
        data, stats = encode_hta3(chosen, compress=compress)

    stats["dropped_assets"] = dropped
    stats["budget_bytes"] = budget_bytes
    stats["coverage_pct"] = round(100.0 * chosen_weight / total_weight, 2) if total_weight else 100.0
    return data, stats


def pack_direct_uploads(events, requests, directory, hta3: bool = True, compress: bool = True):
    entries = collect_direct_uploads(events, requests, directory)
    if hta3:
        return encode_hta3(entries, compress=compress)
    if not 0 < len(entries) <= 64:
        raise ValueError("expected 1 to 64 distinct aligned uploads")
    header = bytearray(struct.pack(">4sI", b"HTA2", len(entries)))
    blobs = bytearray()
    data_start = len(header) + len(entries) * 20
    for (x, y, w, h, fmt, raw), tiles in entries.items():
        offset = data_start + len(blobs)
        header.extend(struct.pack(">4H3I", x, y, w, h, offset, offset + len(raw), fmt))
        blobs.extend(raw)
        blobs.extend(tiles)
    return header + blobs, {"assets": len(entries), "compressed_bytes": len(header) + len(blobs)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, nargs="?")
    parser.add_argument("payload_dir", type=Path, nargs="?")
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--after", type=int, help="zero-based event index")
    parser.add_argument("--no-compress", action="store_true", help="store HTA3 pools uncompressed")
    parser.add_argument("--budget-bytes", type=int, default=None,
                        help="pack highest-priority assets fitting within this HTA3 byte budget")
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--direct", action="store_true", help="build the compact HTA3 runtime atlas")
    choice.add_argument("--merge", nargs="+", metavar="MANIFEST:PAYDIR",
                        help="merge multiple captures into one budget-aware HTA3 atlas (requires --out)")
    choice.add_argument("--direct-hta2", action="store_true", help="build legacy HTA2 runtime atlas")
    parser.add_argument("--out", type=Path, help="output path for --merge")
    choice.add_argument("--convert-hta2", nargs=2, metavar=("OLD_HTA2", "NEW_HTA3"), type=Path,
                        help="losslessly upgrade an HTA2 atlas binary to HTA3")
    choice.add_argument("--verify-hta3", type=Path, metavar="ATLAS",
                        help="verify every tile and palette in an HTA3 atlas")
    choice.add_argument("--pack", action="store_true", help="verify requests and write a deduplicated atlas")
    choice.add_argument("--tile", nargs=4, metavar=("PAGE", "FORMAT", "U", "V"),
                        type=lambda value: int(value, 0))
    choice.add_argument("--palette", nargs=2, metavar=("CLUT", "FORMAT"),
                        type=lambda value: int(value, 0))
    args = parser.parse_args()
    try:
        if args.verify_hta3 is not None:
            info = verify_hta3(args.verify_hta3.read_bytes())
            print(json.dumps(info, sort_keys=True))
            return
        if args.merge is not None:
            if args.out is None:
                raise ValueError("--merge requires --out OUTPUT")
            pairs = []
            for spec in args.merge:
                sep = spec.find(":", 2) if len(spec) > 2 and spec[1] == ":" else spec.find(":")
                if sep < 0:
                    raise ValueError(f"expected MANIFEST:PAYDIR, got {spec!r}")
                pairs.append((spec[:sep], spec[sep + 1:]))
            data, stats = merge_captures(pairs, compress=not args.no_compress, budget_bytes=args.budget_bytes)
            verify_hta3(data)
            args.out.write_bytes(data)
            print(json.dumps(stats, sort_keys=True))
            return
        if args.convert_hta2 is not None:
            old_path, new_path = args.convert_hta2
            data, stats = convert_hta2_to_hta3(old_path.read_bytes(), compress=not args.no_compress)
            verify_hta3(data)
            new_path.write_bytes(data)
            print(json.dumps(stats, sort_keys=True))
            return
        if args.manifest is None or args.payload_dir is None or args.output is None:
            raise ValueError("manifest, payload_dir, and output are required")
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        events = manifest["events"]
        if manifest["version"] != 1:
            raise ValueError("unsupported manifest version")
        if args.direct or args.direct_hta2:
            data, stats = pack_direct_uploads(
                events, manifest.get("requests", []), args.payload_dir,
                hta3=args.direct, compress=not args.no_compress)
            if args.direct:
                verify_hta3(data)
            args.output.write_bytes(data)
            print(json.dumps(stats, sort_keys=True))
            return
        if args.pack:
            data, requests = pack_requests(events, manifest.get("requests", []), args.payload_dir)
            args.output.mkdir(parents=True, exist_ok=True)
            (args.output / "tiles.bin").write_bytes(data)
            (args.output / "index.json").write_text(
                json.dumps({"version": 1, "requests": requests}, indent=2) + "\n", encoding="utf-8")
            print(f"{len(requests)} verified requests, {len(data)} bytes")
            return
        if args.after is None or not 0 <= args.after < len(events):
            raise ValueError("specify a valid --after event for a single tile or palette")
        image = Capture()
        for event in events[:args.after + 1]:
            image.apply(event, args.payload_dir)
        data = image.tile(*args.tile) if args.tile is not None else image.palette(*args.palette)
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    args.output.write_bytes(data)
    print(f"{len(data)} bytes, CRC32 {zlib.crc32(data):08x}")


if __name__ == "__main__":
    main()
