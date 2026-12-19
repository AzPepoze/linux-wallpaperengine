#!/usr/bin/env python3
"""Audit scene schema fields in a wallpaper corpus against engine use in src/.

Writes a Markdown page with coverage tables and a declare-style
schema declaration of the Wallpaper Engine data format.
"""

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
VEC_VALUE_RE = re.compile(r"^-?\d+(\.\d+)?( -?\d+(\.\d+)?){1,3}$")

CATEGORY_ORDER = ["scene", "project", "models", "materials", "effects", "other"]
ROOT_INTERFACE_NAMES = {
    "scene": "Scene",
    "project": "Project",
    "models": "Model",
    "materials": "Material",
    "effects": "Effect",
    "other": "Other",
}
BOUND_CHILD_KEYS = {"user", "value", "script", "scriptproperties", "animation"}
TRUNCATION_TYPES = {
    "constantshadervalues": "{ [key: string]: unknown }",
    "scriptproperties": "{ [key: string]: unknown }",
    "combos": "{ [key: string]: number }",
}
DECLARE_TYPE_ORDER = ("string", "number", "boolean", "object", "array")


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
    return {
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


def _raw_segments(path):
    return path.split(".") if path else []


def _parent_path(path):
    segments = _raw_segments(path)
    return ".".join(segments[:-1]) if len(segments) > 1 else ""


def _last_segment(path):
    segments = _raw_segments(path)
    return segments[-1] if segments else ""


def _strip_array_suffix(segment):
    while segment.endswith("[]"):
        segment = segment[:-2]
    return segment


def _singular_segment(segment):
    if len(segment) > 3 and segment.endswith("ies"):
        return segment[:-3] + "y"
    if segment.endswith("sses"):
        return segment[:-2]
    if segment.endswith(("ches", "shes", "xes", "zes")):
        return segment[:-2]
    if segment.endswith("s") and not segment.endswith("ss"):
        return segment[:-1]
    return segment


def _pascal_segment(segment):
    stripped = _strip_array_suffix(segment)
    if segment.endswith("[]") and stripped not in ("", "*"):
        stripped = _singular_segment(stripped)
    if stripped in ("", "*"):
        return "Entry"
    parts = [part for part in re.split(r"[^A-Za-z0-9]+", stripped) if part]
    if not parts:
        return "Entry"
    return "".join(part[0].upper() + part[1:] for part in parts)


def _category_key(category):
    if category in CATEGORY_ORDER:
        return (CATEGORY_ORDER.index(category), category)
    return (len(CATEGORY_ORDER), category)


def _root_name(category):
    if category in ROOT_INTERFACE_NAMES:
        return ROOT_INTERFACE_NAMES[category]
    name = _pascal_segment(category)
    return name if name != "Entry" else "Other"


def _ref_basename_line(ref):
    if isinstance(ref, (list, tuple)):
        if len(ref) >= 3 and ref[2]:
            basename = str(ref[2])
        elif ref:
            basename = str(ref[0]).replace("\\", "/").rsplit("/", 1)[-1]
        else:
            return None
        if len(ref) >= 2 and ref[1] is not None:
            return "%s:%s" % (basename, ref[1])
        return basename
    text = str(ref)
    if ":" in text:
        path_part, _, line = text.rpartition(":")
        if line.isdigit() and path_part:
            basename = path_part.replace("\\", "/").rsplit("/", 1)[-1]
            return "%s:%s" % (basename, line)
    return text.replace("\\", "/").rsplit("/", 1)[-1]


def _has_top_level_union(text):
    depth = 0
    in_quote = False
    escaped = False
    for char in text:
        if in_quote:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_quote = False
            continue
        if char == '"':
            in_quote = True
        elif char in "<{[(":
            depth += 1
        elif char in ">})]":
            if depth > 0:
                depth -= 1
        elif char == "|" and depth == 0:
            return True
    return False


def _declare_normalized(record):
    if not isinstance(record, dict):
        record = {}
    types = set(_schema_types(record))
    types.discard("null")
    raw_values = record.get("values")
    if isinstance(raw_values, (set, frozenset, list, tuple)):
        values = sorted(raw_values, key=lambda value: str(value))
    else:
        values = None
    example = None if record.get("has_example") is False else record.get("example")
    refs = []
    for ref in record.get("engine_refs") or []:
        rendered = _ref_basename_line(ref)
        if rendered:
            refs.append(rendered)
    return {
        "types": types,
        "values": values,
        "enum": _node_enum(record, types),
        "example": example,
        "wallpaper_count": _node_wallpaper_count(record),
        "classification": record.get("used_by_engine") or record.get("classification"),
        "refs": refs,
    }


def render_declare_schema(stats, corpus_read_count):
    """Render declare-style schema lines from per-(category, path) stats."""
    total = corpus_read_count
    if isinstance(total, dict):
        raw_total = total.get("wallpapers_read", total.get("count"))
        total = len(raw_total) if isinstance(raw_total, (list, tuple, set)) else raw_total
    if isinstance(total, (list, tuple, set)):
        total = len(total)
    if isinstance(total, bool) or not isinstance(total, int):
        total = None
    entries = {}
    if isinstance(stats, dict):
        for key in sorted(stats, key=lambda item: str(item)):
            record = stats[key]
            if isinstance(key, tuple) and len(key) == 2:
                category, path = str(key[0]), str(key[1])
            else:
                text = str(key)
                prefix, sep, rest = text.partition(":")
                if sep:
                    category, path = prefix, rest
                else:
                    category, path = "other", text
            entries[(category, path)] = _declare_normalized(record)
    if not entries:
        return []

    # ============================
    # Tree links
    # ============================

    children = {}
    for category, path in entries:
        children.setdefault((category, _parent_path(path)), []).append(path)
    for child_paths in children.values():
        child_paths.sort()

    def is_truncation_node(path):
        return _strip_array_suffix(_last_segment(path)) in TRUNCATION_TYPES

    def is_bound(category, path):
        norm = entries.get((category, path))
        if norm is None or not path:
            return False
        if norm["types"] and "object" not in norm["types"]:
            return False
        child_keys = set()
        for child_path in children.get((category, path), []):
            child_keys.add(_strip_array_suffix(_last_segment(child_path)))
        return bool(child_keys) and child_keys <= BOUND_CHILD_KEYS and "value" in child_keys

    bound_nodes = set()
    for category, path in entries:
        if is_bound(category, path):
            bound_nodes.add((category, path))

    def suppressed_by_ancestor(category, path):
        segments = _raw_segments(path)
        stripped = [_strip_array_suffix(segment) for segment in segments]
        if any(segment in TRUNCATION_TYPES for segment in stripped[:-1]):
            return True
        for index in range(len(segments) - 1):
            ancestor = ".".join(segments[: index + 1])
            if (category, ancestor) in bound_nodes and stripped[index + 1] != "value":
                return True
        return False

    # ============================
    # Interface names
    # ============================

    categories = sorted({category for category, _path in entries}, key=_category_key)
    candidates = []
    for category in categories:
        candidates.append((category, ""))
    for category, path in entries:
        if not path:
            continue
        norm = entries[(category, path)]
        if norm["types"] and "object" not in norm["types"]:
            continue
        if not norm["types"] and (category, path) not in children:
            continue
        if (category, path) in bound_nodes:
            continue
        if is_truncation_node(path):
            continue
        if suppressed_by_ancestor(category, path):
            continue
        candidates.append((category, path))

    interface_names = {}
    taken_names = {}
    for category, path in sorted(candidates, key=lambda item: (_category_key(item[0]), item[1])):
        if path:
            base = _root_name(category) + "".join(
                _pascal_segment(segment) for segment in _raw_segments(path)
            )
        else:
            base = _root_name(category)
        name = base
        suffix = 2
        while name in taken_names and taken_names[name] != (category, path):
            name = "%s%d" % (base, suffix)
            suffix += 1
        taken_names[name] = (category, path)
        interface_names[(category, path)] = name

    # ============================
    # Type rendering
    # ============================

    used = {"bound": False, "vec": {}}

    def vec_alias(norm):
        if "string" not in norm["types"]:
            return None
        example = norm["example"]
        if not isinstance(example, str) or not VEC_VALUE_RE.match(example):
            return None
        count = len(example.split(" "))
        if count not in (2, 3, 4):
            return None
        for value in norm["values"] or []:
            if not isinstance(value, str) or not VEC_VALUE_RE.match(value):
                return None
            if len(value.split(" ")) != count:
                return None
        return "Vec%dString" % count

    def enum_literal(value):
        text = str(value).replace("\\", "\\\\").replace('"', '\\"')
        return '"%s"' % text

    def bound_value_path(category, path):
        options = [
            child_path
            for child_path in children.get((category, path), [])
            if _strip_array_suffix(_last_segment(child_path)) == "value"
        ]
        if not options:
            return None
        options.sort(key=lambda p: (1 if _last_segment(p).endswith("[]") else 0, p))
        return options[0]

    def render_bound(category, path, active):
        used["bound"] = True
        value_path = bound_value_path(category, path)
        inner = render_type(category, value_path, active) if value_path else "unknown"
        return "Bound<%s>" % inner

    def render_type(category, path, active=()):
        if not path:
            return interface_names.get((category, ""), _root_name(category))
        norm = entries.get((category, path))
        if norm is None:
            return "unknown"
        if is_truncation_node(path):
            segment = _strip_array_suffix(_last_segment(path))
            return TRUNCATION_TYPES[segment]
        if (category, path) in active:
            return "unknown"
        active = active + ((category, path),)
        if (category, path) in bound_nodes:
            return render_bound(category, path, active)
        ordered = [type_name for type_name in DECLARE_TYPE_ORDER if type_name in norm["types"]]
        if not ordered:
            return interface_names.get((category, path), "unknown")
        parts = []
        for type_name in ordered:
            if type_name == "string":
                alias = vec_alias(norm)
                if alias is not None:
                    used["vec"].setdefault(alias, norm["example"])
                    parts.append(alias)
                elif norm["enum"]:
                    parts.append(" | ".join(enum_literal(value) for value in norm["enum"]))
                else:
                    parts.append("string")
            elif type_name == "number":
                parts.append("number")
            elif type_name == "boolean":
                parts.append("boolean")
            elif type_name == "object":
                parts.append(interface_names.get((category, path), "{ [key: string]: unknown }"))
            elif type_name == "array":
                segments = _raw_segments(path)
                segments[-1] = _strip_array_suffix(segments[-1]) + "[]"
                item_path = ".".join(segments)
                if (category, item_path) not in entries:
                    parts.append("unknown[]")
                else:
                    inner = render_type(category, item_path, active)
                    if _has_top_level_union(inner):
                        inner = "(%s)" % inner
                    parts.append(inner + "[]")
        return " | ".join(parts)

    def engine_label(category, path, norm):
        if is_truncation_node(path) and _strip_array_suffix(_last_segment(path)) == "constantshadervalues":
            return "dynamic uniform"
        classification = norm["classification"]
        if classification == "used":
            if norm["refs"]:
                return "used (%s)" % norm["refs"][0]
            return "used"
        if classification == "parsed_only":
            return "parsed only"
        if classification == "editor_metadata":
            return "ignored (editor metadata)"
        if classification == "dynamic_uniform":
            return "dynamic uniform"
        return "IGNORED (no engine ref)"

    def fields_for(category, path):
        fields = []
        for child_path in children.get((category, path), []):
            segment = _last_segment(child_path)
            stripped = _strip_array_suffix(segment)
            is_element_fallback = False
            if segment.endswith("[]"):
                array_segments = _raw_segments(child_path)
                array_segments[-1] = stripped
                if (category, ".".join(array_segments)) in entries or not stripped:
                    continue
                is_element_fallback = True
            if suppressed_by_ancestor(category, child_path):
                continue
            fields.append((stripped if segment.endswith("[]") else segment, child_path, is_element_fallback))
        fields.sort(key=lambda field: (field[0], field[1]))
        return fields

    # ============================
    # Interfaces
    # ============================

    blocks = []
    emission = sorted(
        candidates,
        key=lambda item: (_category_key(item[0]), len(_raw_segments(item[1])), interface_names[item]),
    )
    for category, path in emission:
        block = ["declare interface %s {" % interface_names[(category, path)]]
        for field_name, field_path, is_element_fallback in fields_for(category, path):
            norm = entries[(category, field_path)]
            if is_element_fallback:
                type_text = render_type(category, field_path) + "[]"
            else:
                type_text = render_type(category, field_path)
            optional = (
                "?"
                if total is not None
                and isinstance(norm["wallpaper_count"], int)
                and norm["wallpaper_count"] < total
                else ""
            )
            block.append(
                "  %s%s: %s;  // engine: %s"
                % (field_name, optional, type_text, engine_label(category, field_path, norm))
            )
        block.append("}")
        blocks.append(block)

    lines = []
    for suffix in (2, 3, 4):
        alias = "Vec%dString" % suffix
        if alias in used["vec"]:
            lines.append('type %s = string;  // "%s"' % (alias, used["vec"][alias]))
    if used["bound"]:
        lines.append("type Bound<T> = T | { user?: string; value?: T };")
    if lines and blocks:
        lines.append("")
    for index, block in enumerate(blocks):
        if index:
            lines.append("")
        lines.extend(block)
    return lines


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


def build_markdown(result):
    coverage = result["coverage"]
    schema_output = result["schema_output"]
    lines = []
    lines.append("# Scene schema")
    lines.append("")
    lines.append("Generated by `utils/scene_schema_audit.py` — do not hand-edit.")
    lines.append(
        "Corpus coverage and a declare-style schema declaration for "
        "Wallpaper Engine scene data."
    )
    lines.append("Regenerate: `python3 utils/scene_schema_audit.py`")
    lines.append("")
    lines.append("## Corpus coverage")
    lines.append("")
    lines.append("| Item | Count |")
    lines.append("| --- | ---: |")
    lines.append("| Wallpapers found | %d |" % coverage["found"])
    corpus_read = coverage["wallpapers_read"]
    read_count = corpus_read if isinstance(corpus_read, int) else len(corpus_read)
    lines.append("| Wallpapers read | %d |" % read_count)
    lines.append("| Wallpapers skipped | %d |" % coverage["skipped_wallpapers"])
    if coverage.get("missing_source_dirs"):
        lines.append("| Missing source dirs | %d |" % coverage["missing_source_dirs"])
    lines.append("")
    skipped = coverage.get("wallpapers_skipped") or {}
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
    lines.append("## Schema (declare-style)")
    lines.append("")
    lines.append(
        "Generated declaration of the Wallpaper Engine data format. Not actual "
        "TypeScript — documentation only. Each field is annotated with whether "
        "the engine uses it."
    )
    lines.append("")
    lines.append("```text")
    lines.extend(render_declare_schema(schema_output, read_count))
    lines.append("```")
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
        "Distinct string values are listed in the schema above as literal "
        "unions when a field has at most %d distinct values. Fields with "
        "more distinct values omit the literal union. String fields whose "
        "values are space-separated numbers use a Vec alias instead."
        % MAX_DISTINCT_VALUES
    )
    lines.append("")
    return "\n".join(lines)


def write_markdown(result, out_path):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    text = build_markdown(result)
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
            "general": {
                "clearcolor": {"user": "backgroundcolor", "value": "0.1 0.2 0.3"},
                "padding": 8,
            },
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
            "int size = 1;\nint padding = 1;\n", encoding="utf-8"
        )
        result = run_audit([], [loose], src, None)
        assert "json_data" not in result, "self-test: result must not carry JSON data"
        assert not hasattr(build_parser().parse_args([]), "out_json"), (
            "self-test: parser must not accept a JSON output option"
        )
        assert len(result["coverage"]["wallpapers_read"]) == 1, (
            "self-test: wallpaper not read: %r" % (result["coverage"],)
        )
        schema_output = result["schema_output"]
        assert "scene:objects" in schema_output, "self-test: missing scene objects"
        size_entry = schema_output["scene:objects[].size"]
        assert size_entry["used_by_engine"] == "used", (
            "self-test: size expected used, got %r" % (size_entry,)
        )
        autosize_entry = schema_output["scene:objects[].autosize"]
        assert autosize_entry["used_by_engine"] == "no_ref", (
            "self-test: autosize expected no_ref, got %r" % (autosize_entry,)
        )
        uniform_entry = schema_output[
            "scene:objects[].effects[].passes[].constantshadervalues.*"
        ]
        assert uniform_entry["used_by_engine"] == "dynamic_uniform", (
            "self-test: constantshadervalues expected dynamic_uniform, got %r"
            % (uniform_entry,)
        )
        editor_entry = schema_output["project:muteineditor"]
        assert editor_entry["used_by_engine"] == "editor_metadata", (
            "self-test: muteineditor expected editor_metadata, got %r" % (editor_entry,)
        )
        models_autosize = schema_output["models:autosize"]
        assert models_autosize["used_by_engine"] == "editor_metadata", (
            "self-test: models autosize expected editor_metadata, got %r"
            % (models_autosize,)
        )
        for entry in schema_output.values():
            assert type(entry["wallpaper_count"]) is int, (
                "self-test: wallpaper_count must be a count, got %r" % (entry,)
            )
        schema_lines = render_declare_schema(schema_output, 1)
        schema_text = "\n".join(schema_lines)
        assert "declare interface SceneObject" in schema_text, (
            "self-test: missing SceneObject interface: %s" % schema_text
        )
        assert "type Vec3String = string;" in schema_text, (
            "self-test: missing Vec3String alias: %s" % schema_text
        )
        field_lines = [line for line in schema_lines if line.startswith("  ")]
        assert any(
            line.strip().startswith("padding") and "engine: used" in line
            for line in field_lines
        ), "self-test: padding line must be used: %r" % (field_lines,)
        assert any(
            line.strip().startswith("clearcolor") and "Bound<" in line
            for line in field_lines
        ), "self-test: clearcolor line must be bound: %r" % (field_lines,)
        model_index = schema_lines.index("declare interface Model {")
        model_lines = schema_lines[model_index : model_index + 6]
        assert any(
            line.strip().startswith("autosize") and "editor metadata" in line
            for line in model_lines
        ), "self-test: models autosize must be editor metadata: %r" % (model_lines,)
        markdown = build_markdown(result)
        assert "## Schema (declare-style)" in markdown, (
            "self-test: markdown missing schema section"
        )
        assert "```text" in markdown, "self-test: markdown missing text fence"
        assert ".json" not in markdown, (
            "self-test: markdown must not reference a JSON output"
        )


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
        "--out-md",
        default="docs/dev/scene-schema.md",
        metavar="PATH",
        help="Markdown output path (default: docs/dev/scene-schema.md)",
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
    out_md = Path(args.out_md)
    write_markdown(result, out_md)
    coverage = result["coverage"]
    print("wallpapers found: %d" % coverage["found"])
    corpus_read = coverage["wallpapers_read"]
    read_count = corpus_read if isinstance(corpus_read, int) else len(corpus_read)
    print("wallpapers read: %d" % read_count)
    print("wallpapers skipped: %d" % coverage["skipped_wallpapers"])
    if coverage.get("missing_source_dirs"):
        print("missing source dirs: %d" % coverage["missing_source_dirs"])
    print("schema fields: %d" % len(result["schema_output"]))
    print("wrote %s" % args.out_md)
    return 0


if __name__ == "__main__":
    sys.exit(main())
