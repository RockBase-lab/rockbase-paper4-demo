"""Validate one RockBase A/B/C run and summarize measured driver timings."""
import argparse
import json
import math
from pathlib import Path
import re
import statistics

PROFILES = ("baseline", "stream", "window")
NUMBERS = "total_us setup_us old_us merge_us new_us waveform_us bytes x y w h flips b2w w2b target_ms".split()

def analyze(text, require_window=False):
    rows = {profile: [] for profile in PROFILES}
    for line in text.splitlines():
        if "RockBase profile=" not in line:
            continue
        row = dict(re.findall(r"(\w+)=([^\s\x1b]+)", line))
        if row.get("profile") not in rows:
            raise ValueError("Unknown profile")
        try:
            row.update({key: int(row[key]) for key in NUMBERS})
            index, count = map(int, row["frame"].split("/"))
            row.update(index=index, count=count)
        except (KeyError, ValueError) as exc:
            raise ValueError("Malformed frame record: " + line) from exc
        rows[row["profile"]].append(row)
    if not rows["window"] and not require_window:
        del rows["window"]
    report = {}
    for profile, frames in rows.items():
        if len(frames) != 17 or [f["index"] for f in frames] != list(range(1, 18)):
            raise ValueError(profile + ": expected exactly one ordered 17-frame run")
        for f in frames:
            expected = ("FULL",) if f["index"] == 1 else (("PARTIAL",) if profile == "baseline" else ("PARTIAL", "SKIP"))
            if f["count"] != 17 or f.get("error") != "ESP_OK" or f.get("type") not in expected:
                raise ValueError(profile + ": failed or unexpected frame " + str(f["index"]))
            if any(f[key] < 0 for key in NUMBERS) or f["flips"] != f["b2w"] + f["w2b"]:
                raise ValueError(profile + ": invalid measurement")
            if f["type"] != "SKIP" and (f["w"] <= 0 or f["h"] <= 0 or f["x"] + f["w"] > 400 or f["y"] + f["h"] > 300 or f["x"] % 8 or f["w"] % 8):
                raise ValueError(profile + ": invalid window")
        if frames[-1]["type"] != "PARTIAL":
            raise ValueError(profile + ": final brand frame must use partial refresh")
        active = [f for f in frames[1:] if f["type"] == "PARTIAL"]
        totals = sorted(f["total_us"] / 1000 for f in active)
        report[profile] = {
            "partial_frames": len(active), "skipped_frames": 16 - len(active),
            "full_ms": frames[0]["total_us"] / 1000,
            "partial_mean_ms": statistics.mean(totals),
            "partial_median_ms": statistics.median(totals),
            "partial_p95_ms": totals[math.ceil(len(totals) * .95) - 1],
            "setup_mean_ms": statistics.mean(f["setup_us"] / 1000 for f in active),
            "ram_mean_ms": statistics.mean((f["old_us"] + f["new_us"]) / 1000 for f in active),
            "waveform_mean_ms": statistics.mean(f["waveform_us"] / 1000 for f in active),
            "partial_ram_bytes": sum(f["bytes"] for f in active),
            "flips": sum(f["flips"] for f in active),
        }
    base = report["baseline"]["partial_mean_ms"]
    for data in report.values():
        data["gain_percent"] = 100 * (1 - data["partial_mean_ms"] / base) if base else 0
    return report

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--require-window", action="store_true", help="Require all three profiles")
    args = parser.parse_args()
    try:
        report = analyze(args.log.read_text(encoding="utf-8", errors="replace"), args.require_window)
    except ValueError as exc:
        parser.exit(1, str(exc) + "\n")
    result = json.dumps(report, indent=2)
    print(result)
    if args.json:
        args.json.write_text(result + "\n", encoding="utf-8")
