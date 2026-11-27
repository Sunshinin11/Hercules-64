#!/usr/bin/env python3
"""Merge F6 texture manifests from several captures into one replay.

Each capture starts from its own VRAM state, so its events are appended after the
previous ones; the runtime atlas binds uploads by their source words, so the order
between captures does not matter. Payload files are copied with a prefix per
capture to keep their names unique.

Usage: merge_texture_manifests.py OUT_MANIFEST OUT_PAYLOADS MANIFEST:PAYLOADS ...
"""
import json
import shutil
import sys
from collections import Counter
from pathlib import Path


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    out_manifest, out_payloads = Path(sys.argv[1]), Path(sys.argv[2])
    out_payloads.mkdir(parents=True, exist_ok=True)
    events, requests = [], []
    for number, spec in enumerate(sys.argv[3:]):
        manifest_path, payload_dir = (Path(part) for part in spec.split(":", 1)) \
            if spec.count(":") == 1 else (Path(spec.rsplit(":", 1)[0]), Path(spec.rsplit(":", 1)[1]))
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        for event in manifest["events"]:
            event = dict(event)
            if "payload" in event:
                name = f"c{number}-{event['payload']}"
                shutil.copyfile(payload_dir / event["payload"], out_payloads / name)
                event["payload"] = name
            events.append(event)
        requests.extend(manifest.get("requests", []))
    counts = dict(sorted(Counter(event["operation"] for event in events).items()))
    out_manifest.write_text(json.dumps({"version": 1, "counts": counts, "events": events,
                                        "requests": requests}, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(counts, sort_keys=True))


if __name__ == "__main__":
    main()
