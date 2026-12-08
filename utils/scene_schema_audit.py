#!/usr/bin/env python3
"""Audit scene schema fields in a wallpaper corpus against engine use in src/."""

import argparse
import json
import os
import re
import struct
import sys
import tempfile
from collections import Counter
from pathlib import Path

# ============================
# Config
# ============================

MAX_PKG_JSON_BYTES = 4 * 1024 * 1024
MAX_EXAMPLE_CHARS = 80
MAX_DISTINCT_VALUES = 16
MAX_REFS = 8
INITIAL_DIR_BYTES = 1024 * 1024

EDITOR_METADATA_FIELDS = {
    "muteineditor",
    "locktransforms",
    "workshopid",
    "workshopurl",
    "tags",
    "ratingsex",
    "ratingviolence",
    "contentrating",
    "visibility",
    "approved",
    "description",
    "title",
    "preview",
    "file",
    "version",
    "id",
}

# WE bakes model size/origin into the scene at crop time; verified against
# previews of 3287654481 and 2867182492, where ignoring these matches WE.
MODEL_EDITOR_METADATA_FIELDS = {
    "autosize",
    "cropoffset",
}

EDITOR_METADATA_ANY_CATEGORY = {
    "muteineditor",
    "locktransforms",
}

WORD_RE = re.compile(r"[A-Za-z0-9_]+")
WORD_FULL_RE = re.compile(r"[A-Za-z0-9_]+\Z")
QUOTED_RE = re.compile(r'"([^"\n]*)"')
PARSER_LITERAL_RE = re.compile(r'"([a-z][a-z0-9_]{2,})"')


class WallpaperSkip(Exception):
    """One wallpaper cannot be read; reason is a short stable code."""

    def __init__(self, reason):
        super().__init__(reason)
        self.reason = reason


# ============================
# Pkg reader
# ============================


def _parse_pkg_directory(buf, count):
    """Parse directory entries from buf.

    Returns ("ok", entries, consumed), ("need", required_len) when the
    buffer is too short, or ("corrupt", None, None).
    """
    entries = []
    pos = 0
    for _ in range(count):
        if pos + 4 > len(buf):
            return ("need", pos + 4, None)
        (path_len,) = struct.unpack_from("<I", buf, pos)
        pos += 4
        if pos + path_len > len(buf):
            return ("need", pos + path_len, None)
        raw_path = buf[pos:pos + path_len]
        pos += path_len
        if pos + 8 > len(buf):
            return ("need", pos + 8, None)
        offset, length = struct.unpack_from("<II", buf, pos)
        pos += 8
        entries.append((raw_path.decode("utf-8", errors="replace"), offset, length))
    return ("ok", entries, pos)


def read_pkg_json_entries(pkg_path):
    """Return [(entry_path, bytes)] for .json entries under 4 MiB in a PKGV file."""
    fd = os.open(str(pkg_path), os.O_RDONLY)
    try:
        size = os.fstat(fd).st_size
        if size < 16:
            raise WallpaperSkip("bad_pkg_header")
        header = os.pread(fd, 16, 0)
        if len(header) < 16 or header[4:8] != b"PKGV":
            raise WallpaperSkip("bad_pkg_header")
        (count,) = struct.unpack_from("<I", header, 12)
        dir_capacity = size - 16
        if count > dir_capacity // 12:
            raise WallpaperSkip("bad_pkg_directory")
        buf_size = min(dir_capacity, INITIAL_DIR_BYTES)
        while True:
            buf = os.pread(fd, buf_size, 16) if buf_size > 0 else b""
            status, required, consumed = _parse_pkg_directory(buf, count)
            if status == "ok":
                entries = required
                break
            if required > dir_capacity or buf_size >= dir_capacity:
                raise WallpaperSkip("bad_pkg_directory")
            buf_size = min(dir_capacity, max(required, buf_size * 2))
        data_base = 16 + consumed
        docs = []
        for entry_path, offset, length in entries:
            if not entry_path.replace("\\", "/").endswith(".json"):
                continue
            if length >= MAX_PKG_JSON_BYTES:
                continue
            start = data_base + offset
            if start + length > size:
                continue
            data = os.pread(fd, length, start)
            if len(data) == length:
                docs.append((entry_path, data))
        return docs
    finally:
        os.close(fd)


def loose_json_paths(wp_dir):
    paths = [p for p in wp_dir.rglob("*.json") if p.is_file()]
    paths.sort(key=lambda p: p.relative_to(wp_dir).as_posix())
    return paths


def raw_docs_for_wallpaper(wp_dir, source_kind):
    """Return ([(rel_path, bytes)], [read_error reasons]). Raises WallpaperSkip."""
    pkg_path = wp_dir / "scene.pkg"
    if source_kind == "workshop" and pkg_path.is_file():
        docs = read_pkg_json_entries(pkg_path)
        if not docs:
            raise WallpaperSkip("no_json_in_pkg")
        return docs, []
    paths = loose_json_paths(wp_dir)
    if not paths:
        raise WallpaperSkip("no_scene_pkg_or_files")
    docs = []
    errors = []
    for path in paths:
        try:
            docs.append((path.relative_to(wp_dir).as_posix(), path.read_bytes()))
        except OSError:
            errors.append("read_error")
    return docs, errors


def parse_json_bytes(data):
    return json.loads(data.decode("utf-8-sig"))


# ============================
# Walk
# ============================


def category_for(rel_path):
    normalized = rel_path.replace("\\", "/")
    parts = [p for p in normalized.split("/") if p not in ("", ".")]
    if not parts:
        return "other"
    basename = parts[-1]
    if basename == "scene.json":
        return "scene"
    if basename == "project.json":
        return "project"
    ancestors = parts[:-1]
    if "models" in ancestors:
        return "models"
    if "materials" in ancestors:
        return "materials"
    if "effects" in ancestors:
        return "effects"
    return "other"


def json_type(node):
    if node is None:
        return "null"
    if isinstance(node, bool):
        return "bool"
    if isinstance(node, (int, float)):
        return "number"
    if isinstance(node, str):
        return "string"
    if isinstance(node, list):
        return "array"
    return "object"


def _new_record():
    return {
        "types": set(),
        "values": set(),
        "wallpapers": set(),
        "occurrences": 0,
        "example": None,
        "has_example": False,
    }


def _record_node(schema, category, segments, node, wp_id):
    path = ".".join(segments)
    key = (category, path)
    record = schema.get(key)
    if record is None:
        record = _new_record()
        schema[key] = record
    record["types"].add(json_type(node))
    record["wallpapers"].add(wp_id)
    record["occurrences"] += 1
    if isinstance(node, str):
        record["values"].add(node)
    if isinstance(node, (dict, list)):
        return record
    if not record["has_example"]:
        record["has_example"] = True
        if isinstance(node, str):
            record["example"] = node[:MAX_EXAMPLE_CHARS]
        else:
            record["example"] = node
    return record


def walk(node, segments, owner_key, category, wp_id, schema):
    """Walk one JSON value, recording a schema entry for every node below root."""
    if segments:
        _record_node(schema, category, segments, node, wp_id)
    if isinstance(node, dict):
        for child_key, child in node.items():
            if owner_key in ("properties", "constantshadervalues"):
                segment = "*"
            else:
                segment = child_key
            walk(child, segments + [segment], child_key, category, wp_id, schema)
    elif isinstance(node, list):
        if segments:
            last = segments[-1]
            while last.endswith("[]"):
                last = last[:-2]
            element_segments = segments[:-1] + [last + "[]"]
        else:
            element_segments = ["[]"]
        for element in node:
            walk(element, element_segments, owner_key, category, wp_id, schema)


def leaf_key(path):
    segment = path.split(".")[-1] if path else ""
    while segment.endswith("[]"):
        segment = segment[:-2]
    return segment


def path_segments_stripped(path):
    segments = []
    for segment in path.split("."):
        while segment.endswith("[]"):
            segment = segment[:-2]
        segments.append(segment)
    return segments


# ============================
# Engine refs
# ============================


def is_parser_file(basename):
    name = basename.lower()
    return "parser" in name or name == "scene_document.h" or name.endswith("_document.h")


def _display_path(path, src_root):
    if path.is_absolute():
        try:
            return path.relative_to(src_root.parent).as_posix()
        except ValueError:
            return path.relative_to(src_root).as_posix()
    return path.as_posix()


def build_engine_index(src_root):
    """Index src/**/*.{cpp,h,hpp} lines by word token and by quoted literal."""
    token_index = {}
    lines = []
    parser_literals = {}
    if not src_root.is_dir():
        return {"tokens": token_index, "lines": lines, "parser_literals": parser_literals}
    files = sorted(
        p for p in src_root.rglob("*") if p.is_file() and p.suffix.lower() in (".cpp", ".h", ".hpp")
    )
    for path in files:
        display = _display_path(path, src_root)
        basename = path.name
        parser = is_parser_file(basename)
        is_parser_cpp = parser and path.suffix.lower() == ".cpp"
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for lineno, line in enumerate(text.splitlines(), start=1):
            lines.append((display, lineno, basename, parser, line))
            tokens = set(WORD_RE.findall(line))
            tokens.update(lit for lit in QUOTED_RE.findall(line) if lit)
            ref = (display, lineno, basename, parser)
            for token in tokens:
                token_index.setdefault(token, []).append(ref)
            if is_parser_cpp:
                for literal in set(PARSER_LITERAL_RE.findall(line)):
                    parser_literals.setdefault(literal, []).append(ref)
    return {"tokens": token_index, "lines": lines, "parser_literals": parser_literals}


def _sort_refs(refs):
    return sorted(refs, key=lambda r: (0 if r[3] else 1, r[0], r[1]))


def refs_for_leaf(engine, leaf):
    if not leaf or leaf == "*":
        return []
    tokens = engine["tokens"]
    if leaf in tokens:
        return _sort_refs(tokens[leaf])
    if WORD_FULL_RE.match(leaf):
        return []
    quoted = '"' + leaf + '"'
    pattern = re.compile(r"\b" + re.escape(leaf) + r"\b")
    refs = []
    for display, lineno, basename, parser, line in engine["lines"]:
        if quoted in line or pattern.search(line):
            refs.append((display, lineno, basename, parser))
    return _sort_refs(refs)


def _ref_count_text(count):
    return "1 ref" if count == 1 else "%d refs" % count


def classify_and_comment(category, path, leaf, refs):
    segments = path_segments_stripped(path)
    if any(seg.startswith("ui_editor_") for seg in segments):
        return "editor_metadata", "Editor metadata — safe to ignore"
    if leaf in EDITOR_METADATA_ANY_CATEGORY:
        return "editor_metadata", "Editor metadata — safe to ignore"
    if category == "project" and leaf in EDITOR_METADATA_FIELDS:
        return "editor_metadata", "Editor metadata — safe to ignore"
    if category == "models" and leaf in MODEL_EDITOR_METADATA_FIELDS:
        return "editor_metadata", "Editor metadata — size/origin already baked into the scene by the editor; no runtime effect"
    if "constantshadervalues" in segments:
        return "dynamic_uniform", "Dynamic shader uniform — bound by name, check shader side"
    if not refs:
        return "no_ref", "No reference in src/ — scene data the engine ignores"
    if all(ref[3] for ref in refs):
        return "parsed_only", "Parsed but only referenced in parser files — verify it is consumed"
    parser_ref = next((ref for ref in refs if ref[3]), None)
    if parser_ref is not None:
        comment = "Used: parsed in %s:%d and consumed elsewhere (%s)" % (
            parser_ref[2],
            parser_ref[1],
            _ref_count_text(len(refs)),
        )
    else:
        comment = "Used: referenced in %s:%d (%s)" % (
            refs[0][2],
            refs[0][1],
            _ref_count_text(len(refs)),
        )
    return "used", comment


def annotate_schema(schema, engine):
    """Convert internal schema records to output entries with engine annotation."""
    leaf_keys = set()
    for _category, path in schema:
        leaf_keys.add(leaf_key(path))
    output = {}
    for (category, path), record in schema.items():
        leaf = leaf_key(path)
        refs = refs_for_leaf(engine, leaf)
        classification, comment = classify_and_comment(category, path, leaf, refs)
        entry = {
            "types": sorted(record["types"]),
            "example": record["example"] if record["has_example"] else None,
            "wallpapers": sorted(record["wallpapers"]),
            "wallpaper_count": len(record["wallpapers"]),
            "occurrences": record["occurrences"],
            "used_by_engine": classification,
            "engine_refs": ["%s:%d" % (ref[0], ref[1]) for ref in refs[:MAX_REFS]],
            "comment": comment,
        }
        if "string" in record["types"]:
            if len(record["values"]) <= MAX_DISTINCT_VALUES:
                entry["values"] = sorted(record["values"])
            else:
                entry["values"] = None
                entry["distinct_count"] = len(record["values"])
        output["%s:%s" % (category, path)] = entry
    engine_only = {}
    for field in sorted(engine["parser_literals"]):
        if field in leaf_keys:
            continue
        refs = _sort_refs(engine["parser_literals"][field])
        engine_only[field] = ["%s:%d" % (ref[0], ref[1]) for ref in refs[:MAX_REFS]]
    return output, engine_only


# ============================
# Corpus collection
# ============================


def default_workshop_dirs():
    dirs = []
    seen = set()
    env_value = os.environ.get("WE_WORKSHOP_DIR", "")
    for part in env_value.split(os.pathsep):
        part = part.strip()
        if not part:
            continue
        candidate = Path(part).expanduser()
        key = str(candidate)
        if key not in seen:
            seen.add(key)
            dirs.append(candidate)
    try:
        home = Path.home()
    except RuntimeError:
        return dirs
    for root in (
        home / ".local/share/Steam",
        home / ".steam/steam",
        home / ".steam/root",
        home / "Steam",
    ):
        candidate = root / "steamapps/workshop/content/431960"
        if candidate.is_dir() and str(candidate) not in seen:
            seen.add(str(candidate))
            dirs.append(candidate)
    return dirs


def discover_source_dirs(source_dir, limit):
    """Sorted wallpaper subdirs of one source dir, first `limit` if given."""
    if not source_dir.is_dir():
        return None
    subdirs = sorted((p for p in source_dir.iterdir() if p.is_dir()), key=lambda p: p.name)
    if limit is not None:
        subdirs = subdirs[:limit]
    return subdirs


def collect_corpus(workshop_dirs, loose_dirs, limit):
    schema = {}
    wallpapers_read = []
    skipped = Counter()
    found = 0
    skipped_wallpapers = 0
    missing_source_dirs = 0
    sources = [("workshop", d) for d in workshop_dirs] + [("loose", d) for d in loose_dirs]
    for source_kind, source_dir in sources:
        if not source_dir.is_dir():
            missing_source_dirs += 1
            continue
        for wp_dir in discover_source_dirs(source_dir, limit):
            found += 1
            wp_id = wp_dir.name
            try:
                raw_docs, file_errors = raw_docs_for_wallpaper(wp_dir, source_kind)
            except WallpaperSkip as skip:
                skipped[skip.reason] += 1
                skipped_wallpapers += 1
                continue
            parsed_docs = []
            bad_files = 0
            for rel_path, data in raw_docs:
                try:
                    parsed_docs.append((rel_path, parse_json_bytes(data)))
                except (UnicodeDecodeError, ValueError):
                    bad_files += 1
            if not parsed_docs:
                reason = "read_error" if file_errors and bad_files == 0 else "bad_json"
                skipped[reason] += 1
                skipped_wallpapers += 1
                continue
            wallpapers_read.append(wp_id)
            for _ in file_errors:
                skipped["read_error"] += 1
            for _ in range(bad_files):
                skipped["bad_json"] += 1
            for rel_path, doc in parsed_docs:
                walk(doc, [], None, category_for(rel_path), wp_id, schema)
    return {
        "schema": schema,
        "wallpapers_read": sorted(wallpapers_read),
        "wallpapers_skipped": {reason: skipped[reason] for reason in sorted(skipped)},
        "found": found,
        "skipped_wallpapers": skipped_wallpapers,
        "missing_source_dirs": missing_source_dirs,
    }


def run_audit(workshop_dirs, loose_dirs, src_root, limit):
    collected = collect_corpus(workshop_dirs, loose_dirs, limit)
    engine = build_engine_index(src_root)
    schema_output, engine_only = annotate_schema(collected["schema"], engine)
    json_data = schema_document(
        collected["schema"],
        {
            "wallpapers_read": len(collected["wallpapers_read"]),
            "wallpapers_skipped": collected["wallpapers_skipped"],
        },
        engine,
    )
    return {
        "json_data": json_data,
        "coverage": collected,
        "schema_output": schema_output,
        "engine_only": engine_only,
    }


# ============================
# Output
# ============================


def _schema_types(record):
    mapped = set()
    for type_name in record.get("types") or []:
        mapped.add("boolean" if type_name == "bool" else type_name)
    return sorted(mapped)


def _node_wallpaper_count(record):
    count = record.get("wallpaper_count")
    if isinstance(count, int) and not isinstance(count, bool):
        return count
    wallpapers = record.get("wallpapers")
    if isinstance(wallpapers, (set, list, tuple)):
        return len(wallpapers)
    if isinstance(wallpapers, int) and not isinstance(wallpapers, bool):
        return wallpapers
    return None


def _node_enum(record, types):
    if "string" not in types:
        return None
    values = record.get("values")
    if values is None:
        return None
    distinct = sorted(values)
    if not distinct or len(distinct) > MAX_DISTINCT_VALUES:
        return None
    return distinct


def _fill_missing_types(node):
    if "type" not in node:
        inferred = []
        if "items" in node:
            inferred.append("array")
        if "properties" in node:
            inferred.append("object")
        node["type"] = sorted(inferred) if inferred else ["object"]
    for child in (node.get("properties") or {}).values():
        _fill_missing_types(child)
    if "items" in node:
        _fill_missing_types(node["items"])


def build_schema_tree(stats, engine=None):
    """Build the format-schema definitions tree from per-path stats."""
    definitions = {}
    for key, record in stats.items():
        if isinstance(key, tuple) and len(key) == 2:
            category, path = key
        else:
            text = str(key)
            prefix, sep, rest = text.partition(":")
            if sep:
                category, path = prefix, rest
            else:
                category, path = "other", text
        root = definitions.setdefault(category, {"type": ["object"]})
        if not path:
            continue
        node = root
        for segment in path.split("."):
            base = segment
            depth = 0
            while base.endswith("[]"):
                base = base[:-2]
                depth += 1
            if not (base == "" and depth > 0):
                properties = node.setdefault("properties", {})
                if base not in properties:
                    properties[base] = {}
                node = properties[base]
            for _ in range(depth):
                if "items" not in node:
                    node["items"] = {}
                node = node["items"]
        types = _schema_types(record)
        if types:
            node["type"] = types
        count = _node_wallpaper_count(record)
        if count is not None:
            node["wallpapers"] = count
        enum = _node_enum(record, types)
        if enum is not None:
            node["enum"] = enum
        if "has_example" in record:
            if record["has_example"]:
                node["example"] = record.get("example")
        elif record.get("example") is not None:
            node["example"] = record["example"]
        used_by_engine = record.get("used_by_engine")
        engine_refs = record.get("engine_refs")
        comment = record.get("comment")
        if used_by_engine is None and engine is not None:
            leaf = leaf_key(path)
            refs = refs_for_leaf(engine, leaf)
            used_by_engine, comment = classify_and_comment(category, path, leaf, refs)
            engine_refs = ["%s:%d" % (ref[0], ref[1]) for ref in refs[:MAX_REFS]]
        if used_by_engine is not None:
            node["used_by_engine"] = used_by_engine
        if engine_refs is not None:
            node["engine_refs"] = list(engine_refs)
        if comment is not None:
            node["comment"] = comment
    for root in definitions.values():
        _fill_missing_types(root)
    return definitions


def schema_document(stats, corpus_counts=None, engine=None):
    """Build the top-level JSON document written to --out-json."""
    wallpapers_read = 0
    wallpapers_skipped = {}
    if isinstance(corpus_counts, dict):
        raw_read = corpus_counts.get(
            "wallpapers_read", corpus_counts.get("count", 0)
        )
        if isinstance(raw_read, (set, list, tuple)):
            wallpapers_read = len(raw_read)
        elif isinstance(raw_read, int):
            wallpapers_read = raw_read
        raw_skipped = corpus_counts.get("wallpapers_skipped", {})
        if isinstance(raw_skipped, dict):
            wallpapers_skipped = {
                str(reason): int(count) for reason, count in raw_skipped.items()
            }
    elif isinstance(corpus_counts, (list, tuple)):
        if corpus_counts:
            first = corpus_counts[0]
            wallpapers_read = (
                len(first) if isinstance(first, (set, list, tuple)) else int(first)
            )
        if len(corpus_counts) > 1 and isinstance(corpus_counts[1], dict):
            wallpapers_skipped = {
                str(reason): int(count)
                for reason, count in corpus_counts[1].items()
            }
    elif isinstance(corpus_counts, int):
        wallpapers_read = corpus_counts
    return {
        "$schema": "https://json-schema.org/draft/2020-12/schema",
        "title": "Wallpaper Engine scene data schema",
        "description": "Format schema inferred from a corpus of real wallpapers. Each node also records whether the engine uses the field. Generated by utils/scene_schema_audit.py — do not hand-edit.",
        "generated_by": "utils/scene_schema_audit.py",
        "corpus": {
            "wallpapers_read": wallpapers_read,
            "wallpapers_skipped": wallpapers_skipped,
        },
        "definitions": build_schema_tree(stats, engine=engine),
    }


def write_json(json_data, out_path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(json_data, sort_keys=True, indent=1, ensure_ascii=False)
    out_path.write_text(text + "\n", encoding="utf-8")


def _md_cell(value):
    if value is None:
        return ""
    if isinstance(value, bool):
        return "true" if value else "false"
    return " ".join(str(value).split()).replace("|", "\\|").replace("`", "'")


def _sorted_entries(schema_output, classification):
    items = [
        (key, entry)
        for key, entry in schema_output.items()
        if entry["used_by_engine"] == classification
    ]
    items.sort(key=lambda item: (-item[1]["wallpaper_count"], item[0]))
    return items


def _md_table(items):
    if not items:
        return ["None."]
    lines = ["| Path | Wallpapers | Example |", "| --- | ---: | --- |"]
    for key, entry in items:
        lines.append(
            "| `%s` | %d | %s |"
            % (key, entry["wallpaper_count"], _md_cell(entry["example"]))
        )
    return lines


def build_markdown(result, out_json_name):
    json_data = result["json_data"]
    coverage = result["coverage"]
    schema_output = result["schema_output"]
    lines = []
    lines.append("# Scene schema")
    lines.append("")
    lines.append("Generated by `utils/scene_schema_audit.py` — do not hand-edit.")
    lines.append(
        "The JSON output (`%s`) is the format schema declaration for "
        "Wallpaper Engine scene data." % out_json_name
    )
    lines.append("Regenerate: `python3 utils/scene_schema_audit.py`")
    lines.append("")
    lines.append("## Corpus coverage")
    lines.append("")
    lines.append("| Item | Count |")
    lines.append("| --- | ---: |")
    lines.append("| Wallpapers found | %d |" % coverage["found"])
    corpus_read = json_data["corpus"]["wallpapers_read"]
    read_count = corpus_read if isinstance(corpus_read, int) else len(corpus_read)
    lines.append("| Wallpapers read | %d |" % read_count)
    lines.append("| Wallpapers skipped | %d |" % coverage["skipped_wallpapers"])
    if coverage.get("missing_source_dirs"):
        lines.append("| Missing source dirs | %d |" % coverage["missing_source_dirs"])
    lines.append("")
    skipped = json_data["corpus"]["wallpapers_skipped"]
    if skipped:
        lines.append("| Skip reason | Count |")
        lines.append("| --- | ---: |")
        for reason in sorted(skipped):
            lines.append("| %s | %d |" % (reason, skipped[reason]))
        lines.append("")
        if sum(skipped.values()) != coverage["skipped_wallpapers"]:
            lines.append(
                "Skip reason counts can include individual files inside a "
                "wallpaper that was still read."
            )
            lines.append("")
    else:
        lines.append("Skip reasons: none.")
        lines.append("")
    counts = Counter(entry["used_by_engine"] for entry in schema_output.values())
    lines.append("| Engine use | Fields |")
    lines.append("| --- | ---: |")
    for classification in ("used", "parsed_only", "no_ref", "editor_metadata", "dynamic_uniform"):
        lines.append("| %s | %d |" % (classification, counts.get(classification, 0)))
    lines.append("")
    lines.append("## Real gaps (no engine reference)")
    lines.append("")
    lines.extend(_md_table(_sorted_entries(schema_output, "no_ref")))
    lines.append("")
    lines.append("## Parsed but not consumed")
    lines.append("")
    lines.extend(_md_table(_sorted_entries(schema_output, "parsed_only")))
    lines.append("")
    lines.append("## Enum and string values")
    lines.append("")
    lines.append(
        "Distinct string values are listed in `%s` as `enum` on the field's "
        "schema node when a field has at most %d distinct values. Fields with "
        "more distinct values omit `enum`."
        % (out_json_name, MAX_DISTINCT_VALUES)
    )
    lines.append("")
    return "\n".join(lines)


def write_markdown(result, out_path, out_json_path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    text = build_markdown(result, out_json_path.name)
    out_path.write_text(text, encoding="utf-8")


# ============================
# Self-test
# ============================


def run_self_test():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        loose = root / "loose"
        wp = loose / "wp1"
        wp.mkdir(parents=True)
        scene = {
            "objects": [
                {
                    "size": [100, 100],
                    "autosize": True,
                    "effects": [
                        {"passes": [{"constantshadervalues": {"myuniform": 1.5}}]}
                    ],
                }
            ]
        }
        project = {"muteineditor": True, "title": "Fixture"}
        (wp / "scene.json").write_text(json.dumps(scene), encoding="utf-8")
        (wp / "project.json").write_text(json.dumps(project), encoding="utf-8")
        models_dir = wp / "models"
        models_dir.mkdir()
        (models_dir / "x.json").write_text(
            json.dumps({"autosize": True}), encoding="utf-8"
        )
        src = root / "src"
        parser_dir = src / "wallpaper" / "parser"
        parser_dir.mkdir(parents=True)
        (parser_dir / "scene_parser_fixture.cpp").write_text(
            'auto *x = get("size");\n', encoding="utf-8"
        )
        (src / "wallpaper" / "runtime.cpp").write_text(
            "int size = 1;\n", encoding="utf-8"
        )
        result = run_audit([], [loose], src, None)
        document = result["json_data"]
        assert document["corpus"]["wallpapers_read"] == 1, (
            "self-test: wallpaper not read: %r" % (document["corpus"],)
        )
        assert not any(
            isinstance(value, list) for value in document["corpus"].values()
        ), "self-test: corpus must use counts only: %r" % (document["corpus"],)
        definitions = document["definitions"]
        assert "scene" in definitions, "self-test: missing definitions.scene"
        size_entry = definitions["scene"]["properties"]["objects"]["items"][
            "properties"
        ]["size"]
        assert size_entry["used_by_engine"] == "used", (
            "self-test: size expected used, got %r" % (size_entry,)
        )
        autosize_entry = definitions["scene"]["properties"]["objects"]["items"][
            "properties"
        ]["autosize"]
        assert autosize_entry["used_by_engine"] == "no_ref", (
            "self-test: autosize expected no_ref, got %r" % (autosize_entry,)
        )
        uniform_entry = (
            definitions["scene"]["properties"]["objects"]["items"]["properties"][
                "effects"
            ]["items"]["properties"]["passes"]["items"]["properties"][
                "constantshadervalues"
            ]["properties"]["*"]
        )
        assert uniform_entry["used_by_engine"] == "dynamic_uniform", (
            "self-test: constantshadervalues expected dynamic_uniform, got %r"
            % (uniform_entry,)
        )
        editor_entry = definitions["project"]["properties"]["muteineditor"]
        assert editor_entry["used_by_engine"] == "editor_metadata", (
            "self-test: muteineditor expected editor_metadata, got %r" % (editor_entry,)
        )
        models_autosize = definitions["models"]["properties"]["autosize"]
        assert models_autosize["used_by_engine"] == "editor_metadata", (
            "self-test: models autosize expected editor_metadata, got %r"
            % (models_autosize,)
        )
        stack = [definitions]
        while stack:
            current = stack.pop()
            if isinstance(current, dict):
                for node_key, node_value in current.items():
                    if node_key == "wallpapers":
                        assert type(node_value) is int, (
                            "self-test: wallpapers must be a count, got %r"
                            % (node_value,)
                        )
                    stack.append(node_value)
            elif isinstance(current, list):
                stack.extend(current)


# ============================
# Main
# ============================


def build_parser():
    parser = argparse.ArgumentParser(
        description="Audit scene schema fields against engine use in src/."
    )
    parser.add_argument(
        "--workshop-dir",
        action="append",
        default=[],
        metavar="DIR",
        help="Steam workshop content dir; each subdir is one wallpaper (repeatable)",
    )
    parser.add_argument(
        "--loose-dir",
        action="append",
        default=[],
        metavar="DIR",
        help="Dir of loose wallpaper folders; each subdir is one wallpaper (repeatable)",
    )
    parser.add_argument(
        "--limit",
        type=int,
        default=None,
        metavar="N",
        help="Only read the first N wallpapers per source dir, sorted by id",
    )
    parser.add_argument(
        "--src-dir",
        default="src",
        metavar="DIR",
        help="Engine source tree to scan for field references (default: src)",
    )
    parser.add_argument(
        "--out-json",
        default="docs/scene-schema.json",
        metavar="PATH",
        help="JSON output path (default: docs/scene-schema.json)",
    )
    parser.add_argument(
        "--out-md",
        default="docs/scene-schema.md",
        metavar="PATH",
        help="Markdown output path (default: docs/scene-schema.md)",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run the built-in fixture test and exit",
    )
    return parser


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.self_test:
        run_self_test()
        print("self-test OK")
        return 0
    if args.limit is not None and args.limit < 0:
        parser.error("--limit must be 0 or more")
    if not args.workshop_dir and not args.loose_dir:
        workshop_dirs = default_workshop_dirs()
        loose_dirs = []
        if Path("extracted").is_dir():
            loose_dirs.append(Path("extracted"))
    else:
        workshop_dirs = [Path(p) for p in args.workshop_dir]
        loose_dirs = [Path(p) for p in args.loose_dir]
    result = run_audit(workshop_dirs, loose_dirs, Path(args.src_dir), args.limit)
    out_json = Path(args.out_json)
    out_md = Path(args.out_md)
    write_json(result["json_data"], out_json)
    write_markdown(result, out_md, out_json)
    coverage = result["coverage"]
    print("wallpapers found: %d" % coverage["found"])
    corpus_read = result["json_data"]["corpus"]["wallpapers_read"]
    read_count = corpus_read if isinstance(corpus_read, int) else len(corpus_read)
    print("wallpapers read: %d" % read_count)
    print("wallpapers skipped: %d" % coverage["skipped_wallpapers"])
    if coverage.get("missing_source_dirs"):
        print("missing source dirs: %d" % coverage["missing_source_dirs"])
    print("schema fields: %d" % len(result["schema_output"]))
    print("wrote %s and %s" % (args.out_json, args.out_md))
    return 0


if __name__ == "__main__":
    sys.exit(main())
