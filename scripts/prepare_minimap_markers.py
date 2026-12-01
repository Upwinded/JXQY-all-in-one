"""Prepare shared little-map ASF sprites with the runtime's existing role colors."""

import argparse
import hashlib
import json
from pathlib import Path
import struct


def prepare(source: Path, destination: Path, color: tuple[int, int, int]) -> dict:
    original = source.read_bytes()
    width, height, frames, directions, palette_count, interval = struct.unpack_from("<6i", original, 16)
    header = next(size for size in (64, 60) if struct.unpack_from("<i", original, size + palette_count * 4)[0] == size + palette_count * 4 + frames * 8)
    used_colors = set()
    for frame in range(frames):
        position, length = struct.unpack_from("<2i", original, header + palette_count * 4 + frame * 8)
        end = position + length
        while position + 1 < end:
            count, alpha = original[position:position + 2]
            position += 2
            if alpha:
                used_colors.update(original[position:position + count])
                position += count
        assert position == end
    peak = max(max(original[header + index * 4:header + index * 4 + 3]) for index in used_colors)
    result = bytearray(original)
    for index in range(palette_count):
        position = header + index * 4
        intensity = max(original[position:position + 3]) / peak
        red, green, blue = (min(255, round(channel * intensity)) for channel in color)
        result[position:position + 3] = bytes((blue, green, red))
    # Preserve every frame, alpha run, timing field and offset byte exactly.
    assert result[:header] == original[:header]
    assert result[header + palette_count * 4:] == original[header + palette_count * 4:]
    assert result[header + 3:header + palette_count * 4:4] == original[header + 3:header + palette_count * 4:4]
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(result)
    assert destination.read_bytes() == result
    return dict(source=str(source), destination=str(destination), width=width, height=height,
                frames=frames, interval_ms=interval, color=color,
                original_sha256=hashlib.sha256(original).hexdigest(),
                output_sha256=hashlib.sha256(result).hexdigest())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--common-root", type=Path, required=True)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    roles = [
        ("player", "主角坐标", (0, 255, 0)),
        ("friendly", "同伴坐标", (0, 204, 255)),
        ("hostile", "敌人坐标", (255, 0, 0)),
        ("neutral", "路人坐标", (255, 255, 0)),
        ("other", "路人坐标", (179, 179, 179)),
    ]
    report = [prepare(args.source_root / "asf/ui/littlemap" / (original + ".asf"),
                      args.common_root / "asf/ui/littlemap" / ("marker-" + role + ".asf"), color)
              for role, original, color in roles]
    encoded = json.dumps(report, ensure_ascii=True, indent=2)
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(encoded + "\n", encoding="utf-8")
    print(encoded)


if __name__ == "__main__":
    main()
