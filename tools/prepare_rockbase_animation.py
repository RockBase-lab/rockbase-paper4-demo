#!/usr/bin/env python3

import argparse
import json
import struct
import zipfile
from pathlib import Path, PurePosixPath


def convert(source: Path, destination: Path) -> None:
    frames = []
    with zipfile.ZipFile(source) as archive:
        manifest = json.loads(archive.read("playback.json"))
        if (manifest["width"], manifest["height"]) != (400, 300):
            raise ValueError("RockBase frames must be 400x300")
        for item in manifest["frames"]:
            pixels = archive.read(str(PurePosixPath(item["file"]).with_suffix(".bin")))
            duration = item["duration_ms"]
            if len(pixels) != 15000 or not isinstance(duration, int) or not 1 <= duration <= 65535:
                raise ValueError("Invalid 1bpp frame or duration")
            if frames and frames[-1][1] == pixels and frames[-1][0] + duration <= 65535:
                frames[-1] = (frames[-1][0] + duration, pixels)
            else:
                frames.append((duration, pixels))
        if not 1 <= len(frames) <= 65535:
            raise ValueError("Invalid frame count")
        preview = archive.read(manifest["frames"][0]["file"])
    output = bytearray(struct.pack("<4sHHHH", b"ZRB1", 400, 300, len(frames), 0))
    for duration, pixels in frames:
        output.extend(struct.pack("<H", duration))
        output.extend(pixels)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(output)
    destination.with_suffix(".png").write_bytes(preview)
    print(f"{destination}: {len(frames)} frames, {sum(frame[0] for frame in frames)} ms, {len(output)} bytes")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent.parent / "main/assets/rockbase_demo.bin")
    arguments = parser.parse_args()
    convert(arguments.source, arguments.output)


if __name__ == "__main__":
    main()
