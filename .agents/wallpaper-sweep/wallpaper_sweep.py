#!/usr/bin/env python3
"""Capture built-in wallpapers and record frame metrics and log warnings.

Runs the engine once per capture time per wallpaper, measures the
produced frames against their previews, and writes report.json,
report.md, and contact-sheet.png.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

try:
    import numpy as np
    from PIL import Image, ImageDraw
except ImportError:
    # Metrics and the contact sheet are unavailable without PIL/numpy.
    np = None
    Image = None
    ImageDraw = None

# ============================
# Config
# ============================

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BINARY = REPO_ROOT / "bin" / "debug" / "linux-wallpaperengine"
RUN_TIMEOUT_S = 60
BLANK_NEAR_BLACK_FRAC = 0.9
GRAYSCALE_FRAME_MAX_SATURATION = 0.05
GRAYSCALE_PREVIEW_MIN_SATURATION = 0.15
BLOWN_WHITE_NEAR_WHITE_FRAC = 0.5
MAX_WARNING_LINES = 3
CONTACT_COLUMNS = 3
CONTACT_THUMB_WIDTH = 320
CONTACT_LABEL_HEIGHT = 18
CONTACT_PADDING = 8
DEFAULT_MAX_JOBS = 6
WARNING_RE = re.compile(r"warn|error|failed|missing", re.IGNORECASE)
ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")


# ============================
# Helpers
# ============================


def parse_times(text):
    times = [token.strip() for token in text.split(",") if token.strip()]
    if not times:
        raise ValueError("no capture times")
    for token in times:
        try:
            float(token)
        except ValueError:
            raise ValueError("bad capture time: %s" % token)
    return times


def read_project(wp_dir):
    try:
        data = json.loads((wp_dir / "project.json").read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        return None, None, None
    if not isinstance(data, dict):
        return None, None, None
    return data.get("title"), data.get("type"), data.get("preview")


def default_jobs():
    return min(DEFAULT_MAX_JOBS, os.cpu_count() or 1)


def is_web_type(wp_type):
    return isinstance(wp_type, str) and wp_type.lower() == "web"


def entry_duration_s(entry):
    total = 0.0
    for run in entry["runs"]:
        if "duration_s" in run:
            total += run["duration_s"]
        elif "duration_ms" in run:
            total += run["duration_ms"] / 1000.0
    return total


def find_frame(capture_dir):
    if not capture_dir.is_dir():
        return None
    frames = sorted(
        (p for p in capture_dir.iterdir() if p.is_file() and p.suffix.lower() == ".png"),
        key=lambda p: p.name,
    )
    return frames[0] if frames else None


def scan_warnings(log_path):
    count = 0
    lines = []
    try:
        text = log_path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return count, lines
    for line in text.splitlines():
        if WARNING_RE.search(line):
            count += 1
            if len(lines) < MAX_WARNING_LINES:
                lines.append(ANSI_RE.sub("", line).strip())
    return count, lines


def _md_cell(value):
    if value is None:
        return ""
    if isinstance(value, bool):
        return "true" if value else "false"
    return " ".join(str(value).split()).replace("|", "\\|").replace("`", "'")


# ============================
# Image metrics
# ============================


def image_metrics(path):
    """Return brightness/saturation metrics for an image's first frame, or None."""
    if Image is None or np is None or path is None:
        return None
    try:
        with Image.open(path) as image:
            try:
                image.seek(0)
            except EOFError:
                pass
            pixels = np.asarray(image.convert("RGB"))
            arr = pixels.astype(np.float32) / 255.0
    except Exception:
        return None
    if arr.size == 0:
        return None
    near_black = np.all(pixels < 12, axis=2).mean()
    near_white = np.all(pixels > 245, axis=2).mean()
    channel_max = arr.max(axis=2)
    channel_min = arr.min(axis=2)
    saturated = channel_max > 0.05
    if saturated.any():
        saturation = np.divide(
            channel_max - channel_min,
            channel_max,
            out=np.zeros_like(channel_max),
            where=saturated,
        )[saturated].mean()
    else:
        saturation = 0.0
    return {
        "mean_brightness": round(float(arr.mean()), 6),
        "fraction_near_black": round(float(near_black), 6),
        "fraction_near_white": round(float(near_white), 6),
        "mean_saturation": round(float(saturation), 6),
    }


def preview_metrics(wp_dir, preview):
    if not preview:
        return None
    return image_metrics(wp_dir / preview)


# ============================
# Capture sweep
# ============================


def reference_run(runs):
    for run in runs:
        if run["t"] == "5":
            run["is_reference"] = True
            return run
    if runs:
        runs[-1]["is_reference"] = True
        return runs[-1]
    return None


def flags_for(runs, preview_m):
    ref = reference_run(runs)
    ref_m = ref["metrics"] if ref else None
    flags = []
    if ref_m and ref_m["fraction_near_black"] > BLANK_NEAR_BLACK_FRAC:
        flags.append("blank")
    if (
        ref_m
        and preview_m
        and ref_m["mean_saturation"] < GRAYSCALE_FRAME_MAX_SATURATION
        and preview_m["mean_saturation"] > GRAYSCALE_PREVIEW_MIN_SATURATION
    ):
        flags.append("grayscale-suspect")
    if ref_m and ref_m["fraction_near_white"] > BLOWN_WHITE_NEAR_WHITE_FRAC:
        flags.append("blown-white")
    if ref is None or ref["timeout"] or ref["exit_code"] != 0 or ref["frame"] is None:
        flags.append("no-frame")
    return flags


def run_capture(binary, assets_dir, size, wp_dir, out_dir, token):
    name = wp_dir.name
    capture_dir = out_dir / name / ("t" + token)
    log_path = out_dir / name / ("t" + token + ".log")
    capture_dir.mkdir(parents=True, exist_ok=True)
    log_path.parent.mkdir(parents=True, exist_ok=True)
    command = [
        str(binary),
        str(wp_dir),
        "--assets-dir",
        str(assets_dir),
        "--capture",
        token,
        "--capture-dir",
        str(capture_dir),
        "--capture-size",
        size,
    ]
    exit_code = None
    timeout = False
    error = None
    start = time.monotonic()
    try:
        with open(log_path, "wb") as log_file:
            completed = subprocess.run(
                command,
                stdout=log_file,
                stderr=subprocess.STDOUT,
                timeout=RUN_TIMEOUT_S,
            )
        exit_code = completed.returncode
    except subprocess.TimeoutExpired:
        timeout = True
    except OSError as exc:
        error = str(exc)
        try:
            log_path.write_text(error + "\n", encoding="utf-8")
        except OSError:
            pass
    elapsed_s = time.monotonic() - start
    duration_s = round(elapsed_s, 3)
    duration_ms = int(round(elapsed_s * 1000))
    frame = find_frame(capture_dir)
    warning_count, warning_lines = scan_warnings(log_path)
    return {
        "t": token,
        "exit_code": exit_code,
        "timeout": timeout,
        "error": error,
        "duration_s": duration_s,
        "duration_ms": duration_ms,
        "frame": frame.name if frame else None,
        "metrics": image_metrics(frame) if frame else None,
        "warning_count": warning_count,
        "warning_lines": warning_lines,
        "log": log_path.name,
    }


def sweep_one(binary, assets_dir, out_dir, size, times, wp_dir):
    title, wp_type, preview = read_project(wp_dir)
    preview_m = preview_metrics(wp_dir, preview)
    runs = [run_capture(binary, assets_dir, size, wp_dir, out_dir, token) for token in times]
    for run in runs:
        run.setdefault("is_reference", False)
    ref = reference_run(runs)
    flags = flags_for(runs, preview_m)
    return {
        "name": wp_dir.name,
        "title": title,
        "type": wp_type,
        "preview": preview,
        "preview_metrics": preview_m,
        "runs": runs,
        "reference_t": ref["t"] if ref else None,
        "flags": flags,
        "warning_count": sum(run["warning_count"] for run in runs),
    }


def sweep_one_gated(binary, assets_dir, out_dir, size, times, wp_dir, web_lock, is_web):
    if is_web:
        with web_lock:
            return sweep_one(binary, assets_dir, out_dir, size, times, wp_dir)
    return sweep_one(binary, assets_dir, out_dir, size, times, wp_dir)


def discover_wallpapers(root):
    return sorted(
        (p for p in root.iterdir() if p.is_dir() and (p / "project.json").is_file()),
        key=lambda p: p.name,
    )


# ============================
# Output
# ============================


def _t5_result(entry):
    for run in entry["runs"]:
        if run["t"] == "5":
            if run["timeout"]:
                return "timeout"
            if run["exit_code"] is None:
                return "error"
            return "exit %d" % run["exit_code"]
    return "no t=5 run"


def build_markdown(entries, total_s=None, jobs=None):
    lines = [
        "# Wallpaper sweep",
        "",
        "Generated by `.agents/wallpaper-sweep/wallpaper_sweep.py` — do not hand-edit.",
        "",
    ]
    if total_s is not None and jobs is not None:
        lines.append("Total time: %.3f s | Jobs: %d" % (total_s, jobs))
        lines.append("")
    lines.extend(
        [
            "| Folder | Title | Type | t=5 result | Flags | Warnings |",
            "| --- | --- | --- | --- | --- | ---: |",
        ]
    )
    for entry in entries:
        lines.append(
            "| %s | %s | %s | %s | %s | %d |"
            % (
                _md_cell(entry["name"]),
                _md_cell(entry["title"]),
                _md_cell(entry["type"]),
                _md_cell(_t5_result(entry)),
                _md_cell(", ".join(entry["flags"])),
                entry["warning_count"],
            )
        )
    lines.extend(
        [
            "",
            "Warning count totals warning-like lines across all runs; "
            "per-run counts and first warning lines are in `report.json`.",
            "Flags are judged on the t=5 frame (or the last run when t=5 was not captured).",
            "",
        ]
    )
    return "\n".join(lines)


def build_contact_sheet(entries, out_dir, sheet_path):
    if Image is None or ImageDraw is None:
        return None
    thumbs = []
    for entry in entries:
        if entry["reference_t"] is None:
            continue
        frame = find_frame(out_dir / entry["name"] / ("t" + entry["reference_t"]))
        if frame is None:
            continue
        try:
            with Image.open(frame) as image:
                image.load()
                rgb = image.convert("RGB")
        except Exception:
            continue
        width, height = rgb.size
        if width == 0:
            continue
        thumb_height = max(1, round(height * CONTACT_THUMB_WIDTH / width))
        thumbs.append((entry["name"], rgb.resize((CONTACT_THUMB_WIDTH, thumb_height), Image.LANCZOS)))
    if not thumbs:
        return None
    columns = min(CONTACT_COLUMNS, len(thumbs))
    rows = (len(thumbs) + columns - 1) // columns
    cell_width = CONTACT_THUMB_WIDTH
    cell_height = max(thumb.size[1] for _name, thumb in thumbs) + CONTACT_LABEL_HEIGHT
    sheet_width = CONTACT_PADDING + columns * (cell_width + CONTACT_PADDING)
    sheet_height = CONTACT_PADDING + rows * (cell_height + CONTACT_PADDING)
    sheet = Image.new("RGB", (sheet_width, sheet_height), (32, 32, 32))
    draw = ImageDraw.Draw(sheet)
    for index, (name, thumb) in enumerate(thumbs):
        col = index % columns
        row = index // columns
        x = CONTACT_PADDING + col * (cell_width + CONTACT_PADDING)
        y = CONTACT_PADDING + row * (cell_height + CONTACT_PADDING)
        sheet.paste(thumb, (x, y))
        draw.text((x + 4, y + thumb.size[1] + 3), name, fill=(255, 255, 255))
    sheet_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(sheet_path)
    return sheet_path


def write_outputs(entries, out_dir, total_s=None, jobs=None):
    entries = sorted(entries, key=lambda entry: entry["name"])
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "report.json").write_text(
        json.dumps(entries, indent=2) + "\n", encoding="utf-8"
    )
    (out_dir / "report.md").write_text(
        build_markdown(entries, total_s=total_s, jobs=jobs), encoding="utf-8"
    )
    return build_contact_sheet(entries, out_dir, out_dir / "contact-sheet.png")


# ============================
# Main
# ============================


def print_entry(entry):
    for run in entry["runs"]:
        print(
            "%s t=%s exit=%s timeout=%s frame=%s warnings=%d duration_s=%s duration_ms=%s"
            % (
                entry["name"],
                run["t"],
                run["exit_code"],
                run["timeout"],
                run["frame"],
                run["warning_count"],
                run.get("duration_s"),
                run.get("duration_ms"),
            ),
            flush=True,
        )
    print(
        "%s done elapsed=%.3fs" % (entry["name"], entry_duration_s(entry)),
        flush=True,
    )
    if entry["flags"]:
        print("%s flags: %s" % (entry["name"], ", ".join(entry["flags"])), flush=True)


def build_parser():
    parser = argparse.ArgumentParser(
        description="Capture wallpapers and record frame metrics and warnings."
    )
    parser.add_argument(
        "--binary",
        default=str(DEFAULT_BINARY),
        metavar="PATH",
        help="Engine binary (default: bin/debug/linux-wallpaperengine in this repo)",
    )
    parser.add_argument(
        "--root",
        required=True,
        metavar="DIR",
        help="Dir whose subdirs with project.json are swept",
    )
    parser.add_argument(
        "--assets-dir",
        required=True,
        metavar="DIR",
        help="Wallpaper Engine install root or its assets/ directory",
    )
    parser.add_argument(
        "--out",
        default="/tmp/opencode/wallpaper-sweep",
        metavar="DIR",
        help="Output dir (default: /tmp/opencode/wallpaper-sweep)",
    )
    parser.add_argument(
        "--size",
        default="640x360",
        metavar="WxH",
        help="Capture size (default: 640x360)",
    )
    parser.add_argument(
        "--times",
        default="1,5",
        metavar="LIST",
        help="Comma-separated capture times in scene seconds (default: 1,5)",
    )
    parser.add_argument(
        "--jobs",
        type=int,
        default=None,
        metavar="N",
        help="Parallel captures; web wallpapers still run one at a time "
        "(default: auto, min(6, CPU count))",
    )
    return parser


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        times = parse_times(args.times)
    except ValueError as exc:
        parser.error(str(exc))
    root = Path(args.root)
    if not root.is_dir():
        parser.error("--root is not a directory: %s" % args.root)
    binary = Path(args.binary)
    assets_dir = Path(args.assets_dir)
    out_dir = Path(args.out)
    jobs = args.jobs if args.jobs is not None else default_jobs()
    if jobs < 1:
        parser.error("--jobs must be >= 1")
    wallpapers = discover_wallpapers(root)
    entries = []
    web_lock = threading.Lock()
    total_start = time.monotonic()
    with ThreadPoolExecutor(max_workers=jobs) as executor:
        futures = {}
        for wp_dir in wallpapers:
            _, wp_type, _ = read_project(wp_dir)
            future = executor.submit(
                sweep_one_gated,
                binary,
                assets_dir,
                out_dir,
                args.size,
                times,
                wp_dir,
                web_lock,
                is_web_type(wp_type),
            )
            futures[future] = wp_dir
        for future in as_completed(futures):
            entry = future.result()
            entries.append(entry)
            print_entry(entry)
    entries.sort(key=lambda entry: entry["name"])
    # Web pages can miss their paint window under parallel load; rerun
    # blank web entries once, sequentially, before judging them.
    for index, entry in enumerate(entries):
        if not is_web_type(entry["type"]):
            continue
        if not {"blank", "no-frame"} & set(entry["flags"]):
            continue
        retry = sweep_one(
            binary, assets_dir, out_dir, args.size, times, root / entry["name"]
        )
        retry["retried_sequentially"] = True
        entries[index] = retry
        print_entry(retry)
    total_s = time.monotonic() - total_start
    sheet = write_outputs(entries, out_dir, total_s=total_s, jobs=jobs)
    print("wallpapers: %d" % len(entries))
    print("total time: %.3fs" % total_s)
    print("jobs: %d" % jobs)
    slowest = sorted(
        entries, key=lambda entry: (-entry_duration_s(entry), entry["name"])
    )[:5]
    print("slowest 5:")
    for entry in slowest:
        print("  %s: %.3fs" % (entry["name"], entry_duration_s(entry)))
    print("wrote %s" % (out_dir / "report.json"))
    print("wrote %s" % (out_dir / "report.md"))
    print("wrote %s" % sheet if sheet else "contact sheet: skipped (no frames or no PIL)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
