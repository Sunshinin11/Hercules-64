#!/usr/bin/env python3
"""Extract the ordered F6 texture manifest from an ares [TEXTRACE] log."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import zlib


UPLOADS = {"load", "clut", "tpage"}
RECT_EVENTS = {"clear", "move", "store"}
TRACE = re.compile(r"\[TEXTRACE\]\s+(\d+)\s+([a-z]+)\s+([^\r\n]*)")
PAYLOAD = re.compile(r"\[TEXDATA\]\s+([0-9a-f]+)|\[TEXRUN\]\s+(\d+)\s+([0-9a-f]{4})")


READY = re.compile(r"\[TEXREADY\]\s+(\d+)\s+(\d+)\s+(tile|palette)\s+([^\r\n]*)")


def read_requests(text):
    for match in READY.finditer(text):
        frame, epoch, kind, data = match.groups()
        *key, crc = data.split()
        key = list(map(int, key))
        if len(key) != (4 if kind == "tile" else 2):
            raise ValueError(f"invalid {kind} at frame {frame}")
        yield {"frame": int(frame), "epoch": int(epoch), "kind": kind,
               "key": key, "crc32": f"{int(crc, 16):08x}"}


def rectangle(fields):
    return dict(zip(("x", "y", "width", "height"), map(int, fields), strict=True))


def decode_event(frame, name, line):
    fields = line.split()
    event = {"frame": int(frame), "operation": name}
    if name in UPLOADS:
        if len(fields) != 7:
            raise ValueError(f"incomplete {name} event at frame {frame}")
        address, *rect, format_code, crc = fields
        event.update(rectangle(rect), address=int(address, 16),
                     format=int(format_code), crc32=f"{int(crc, 16):08x}")
    elif name == "clear":
        event.update(rectangle(fields[:4]), color=int(fields[4], 16))
    elif name == "move":
        event.update(rectangle(fields[:4]), dst_x=int(fields[4]), dst_y=int(fields[5]))
    elif name == "store":
        event.update(rectangle(fields[1:]), address=int(fields[0], 16))
    else:
        raise ValueError(f"unknown event {name!r} at frame {frame}")
    return event


def decode_payload(records, expected):
    words = bytearray()
    for literal, count, color in records:
        if literal:
            words.extend(bytes.fromhex(literal))
        else:
            repeat = int(count)
            if repeat <= 0 or repeat * 2 > expected - len(words):
                raise ValueError("invalid texture payload run")
            words.extend(bytes.fromhex(color) * repeat)
        if len(words) > expected:
            raise ValueError("texture payload exceeds upload size")
    return words


def extract(text, payload_dir=None):
    events = []
    matches = list(TRACE.finditer(text))
    if not matches:
        raise ValueError("no [TEXTRACE] events found")
    if payload_dir is not None:
        payload_dir.mkdir(parents=True, exist_ok=True)
    for index, match in enumerate(matches):
        event = decode_event(*match.groups())
        if event["operation"] in UPLOADS:
            tail = matches[index + 1].start() if index + 1 < len(matches) else len(text)
            payload = PAYLOAD.findall(text, match.end(), tail)
            if payload:
                expected = 2 * event["width"] * event["height"]
                words = decode_payload(payload, expected)
                if len(words) != expected or f"{zlib.crc32(words):08x}" != event["crc32"]:
                    raise ValueError(f"damaged payload at event {index}, frame {event['frame']}")
                if payload_dir is not None:
                    filename = f"{index:05d}-{event['crc32']}.be16"
                    (payload_dir / filename).write_bytes(words)
                    event["payload"] = filename
            elif payload_dir is not None:
                raise ValueError(f"payload missing at event {index}, frame {event['frame']}")
        events.append(event)
    return events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--payload-dir", type=Path)
    args = parser.parse_args()
    try:
        text = args.log.read_text(errors="replace")
        events = extract(text, args.payload_dir)
        requests = list(read_requests(text))
    except (ValueError, IndexError) as error:
        parser.error(str(error))
    counts = dict(sorted(Counter(event["operation"] for event in events).items()))
    manifest = {"version": 1, "counts": counts, "events": events, "requests": requests}
    args.manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(counts, sort_keys=True))


if __name__ == "__main__":
    main()
