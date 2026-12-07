#!/usr/bin/env python3
"""Pre-release mod-pack readiness audit (stdlib only, strictly read-only).

Usage:
    python -B tools/audit_mod_kit_readiness.py --mod-dir examples/classic_mod_kit [--json]

Checks (each reported as pass / warn / fail / skip):
  * ``layout``            mod folder exists and is a real directory (no links)
  * ``release_gate``      tools/classic_mod_validator.validate_pack (manifest schema,
                          privacy/ROM/credential gate, strict UTF-8 JSON, scripts.json)
  * ``manifest_layers``   every declared layer parses and has the expected shape
  * ``trilingual``        every en/ar/ja bundle complete and script-plausible
                          (reuses audit_trilingual_coverage.check_string_validity)
  * ``arabic_rtl``        bidi overrides, unbalanced isolates, presentation-form
                          glyphs, bare LTR score runs, edge whitespace
  * ``story_pack``        scene graph: entry scene, unique ids, choice targets
  * ``audio_pack``        track_overrides paths exist and carry WAV/OGG/FLAC/MP3 data
  * ``sprite_pack``       optional sprite layer files exist and PNG/JPEG/GIF signatures
  * ``shader``            shader preset files and external GLSL references
  * ``hd2d_look_bundle``  every hd2d_look_bundle / look_bundle_name / *.lookdev.json
                          validated through tools/resolve_hd2d_look_bridge

The existing validators are imported, never modified. Nothing is written to the
mod folder. ``ready`` is true when no check fails (warnings are advisory).
Exit codes: 0 ready, 1 not ready, 2 usage error.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import stat
import sys
from typing import Any, Callable, Dict, Iterable, List, Optional, Sequence, Tuple
import wave

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

try:  # Package-style import (python -m unittest tools.test_...)
    from tools import resolve_hd2d_look_bridge as look_bridge
except ImportError:  # pragma: no cover - direct script execution fallback
    sys.path.insert(0, str(TOOLS_DIR))
    import resolve_hd2d_look_bridge as look_bridge  # type: ignore[no-redef]

REPORT_VERSION = 1
LANGS = ("en", "ar", "ja")
STATUS_ORDER = {"pass": 0, "skip": 0, "warn": 1, "fail": 2}

ARABIC_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF\uFB50-\uFDFF\uFE70-\uFEFF]")
JAPANESE_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF\uFF00-\uFFEF]")
ARABIC_PRESENTATION_RE = re.compile(r"[\uFB50-\uFDFF\uFE70-\uFEFC]")
SCORE_BARE_RE = re.compile(r"(?<!\d)\d+[ \t]*[-:\u2013\u2212][ \t]*\d+(?!\d)")
BIDI_OVERRIDES = {"\u202D": "LRO", "\u202E": "RLO"}
BIDI_EMBEDDINGS = {"\u202A": "LRE", "\u202B": "RLE"}
ISOLATE_OPENERS = ("\u2066", "\u2067", "\u2068")
ISOLATE_CLOSER = "\u2069"
LTR_GUARDS = ("\u2066", "\u202A", "\u200E", "\u2068")
AUDIO_MAGIC = {
    ".wav": (b"RIFF",),
    ".ogg": (b"OggS",),
    ".flac": (b"fLaC",),
    ".mp3": (b"ID3", b"\xff\xfb", b"\xff\xf3", b"\xff\xf2"),
}
IMAGE_MAGIC = {
    ".png": (b"\x89PNG\r\n\x1a\n",),
    ".jpg": (b"\xff\xd8\xff",),
    ".jpeg": (b"\xff\xd8\xff",),
    ".gif": (b"GIF87a", b"GIF89a"),
    ".bmp": (b"BM",),
    ".webp": (b"RIFF",),
}
SKIP_DIR_NAMES = {".git", "__pycache__", ".venv"}
MAX_JSON_BYTES = 4 << 20


# ----------------------------------------------------------------- optional deps

def _load_trilingual_checker() -> Optional[Callable[..., None]]:
    """Reuse audit_trilingual_coverage.check_string_validity when importable."""
    try:
        from tools.audit_trilingual_coverage import check_string_validity  # type: ignore
        return check_string_validity
    except Exception:  # pragma: no cover - fallback keeps the audit self-contained
        try:
            sys.path.insert(0, str(TOOLS_DIR))
            from audit_trilingual_coverage import check_string_validity  # type: ignore
            return check_string_validity
        except Exception:
            return None


def _fallback_string_validity(value: str, lang: str, location: str, errors: List[str],
                              advisories: List[str]) -> None:
    if not value.strip():
        errors.append(f"{location} [{lang}]: empty or whitespace-only string")
        return
    if "\ufffd" in value:
        errors.append(f"{location} [{lang}]: contains U+FFFD replacement character")
    if lang == "ar" and not ARABIC_RE.search(value):
        advisories.append(f"{location} [ar]: contains no Arabic script characters ({value!r})")
    if lang == "ja" and not JAPANESE_RE.search(value):
        advisories.append(f"{location} [ja]: contains no Hiragana/Katakana/Kanji characters ({value!r})")


def _load_validate_pack() -> Optional[Callable[[Any], Dict[str, Any]]]:
    try:
        from tools.classic_mod_validator import validate_pack  # type: ignore
        return validate_pack
    except Exception:  # pragma: no cover
        try:
            sys.path.insert(0, str(TOOLS_DIR))
            from classic_mod_validator import validate_pack  # type: ignore
            return validate_pack
        except Exception:
            return None


# --------------------------------------------------------------------- helpers

class Check:
    def __init__(self, check_id: str, title: str) -> None:
        self.id = check_id
        self.title = title
        self.status = "pass"
        self.messages: List[str] = []
        self.stats: Dict[str, Any] = {}

    def fail(self, message: str) -> None:
        self.status = "fail"
        self.messages.append("FAIL: " + message)

    def warn(self, message: str) -> None:
        if self.status in ("pass", "skip"):
            self.status = "warn"
        self.messages.append("WARN: " + message)

    def note(self, message: str) -> None:
        self.messages.append(message)

    def skip(self, message: str) -> None:
        if self.status == "pass" and not self.messages:
            self.status = "skip"
        self.messages.append(message)

    def to_dict(self) -> Dict[str, Any]:
        out: Dict[str, Any] = {"id": self.id, "title": self.title, "status": self.status,
                               "messages": list(self.messages)}
        if self.stats:
            out["stats"] = dict(sorted(self.stats.items()))
        return out


def _is_link(path: Path) -> bool:
    try:
        info = path.lstat()
    except OSError:
        return False
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400))


def _walk_files(root: Path) -> List[Path]:
    files: List[Path] = []
    for dirpath, dirnames, filenames in os.walk(root, followlinks=False):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIR_NAMES and not _is_link(Path(dirpath) / d))
        for name in sorted(filenames):
            path = Path(dirpath) / name
            if not _is_link(path) and path.is_file():
                files.append(path)
    return files


def _rel(root: Path, path: Path) -> str:
    return path.relative_to(root).as_posix()


def _safe_member(root: Path, base: Path, relative: Any) -> Optional[Path]:
    """Resolve a portable relative path under ``base`` that stays inside ``root``."""
    if not isinstance(relative, str) or not relative or "\\" in relative or ":" in relative:
        return None
    parts = relative.split("/")
    if any(part in ("", ".", "..") for part in parts):
        return None
    candidate = (base / relative)
    try:
        candidate.resolve().relative_to(root.resolve())
    except ValueError:
        return None
    return candidate


def _load_json(path: Path) -> Tuple[Any, Optional[str]]:
    try:
        data = path.read_bytes()
    except OSError as exc:
        return None, f"cannot read: {exc}"
    if len(data) > MAX_JSON_BYTES:
        return None, f"file larger than {MAX_JSON_BYTES} bytes"
    try:
        text = data.decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        return None, f"not valid UTF-8: {exc}"
    try:
        return look_bridge.strict_json_loads(text.lstrip("\ufeff")), None
    except (ValueError, RecursionError) as exc:
        return None, f"invalid JSON: {exc}"


def _iter_nodes(node: Any, label: str) -> Iterable[Tuple[str, Any]]:
    yield label, node
    if isinstance(node, dict):
        for key in sorted(node):
            yield from _iter_nodes(node[key], f"{label}/{key}")
    elif isinstance(node, list):
        for idx, item in enumerate(node):
            yield from _iter_nodes(item, f"{label}[{idx}]")


# ---------------------------------------------------------------------- checks

def check_layout(root: Path) -> Check:
    chk = Check("layout", "Mod folder layout")
    if not root.exists():
        chk.fail("mod folder does not exist")
    elif _is_link(root):
        chk.fail("mod folder must not be a symbolic link / reparse point")
    elif not root.is_dir():
        chk.fail("mod folder is not a directory")
    elif not (root / "manifest.json").is_file():
        chk.fail("manifest.json is missing")
    return chk


def check_release_gate(root: Path, enabled: bool) -> Tuple[Check, Optional[Dict[str, Any]]]:
    chk = Check("release_gate", "classic_mod_validator release/privacy gate")
    if not enabled:
        chk.skip("skipped by request (--skip-release-gate)")
        return chk, None
    validate_pack = _load_validate_pack()
    if validate_pack is None:
        chk.warn("tools/classic_mod_validator.py not importable; release gate not run")
        return chk, None
    try:
        report = validate_pack(str(root))
    except Exception as exc:  # validator is fail-closed, but never crash the audit
        chk.fail(f"classic_mod_validator raised {type(exc).__name__}: {exc}")
        return chk, None
    chk.stats["files"] = len(report.get("files", []))
    chk.stats["content_sha256"] = report.get("sha256")
    for err in report.get("errors", []):
        chk.fail(f"[{err.get('code')}] {err.get('path')}: {err.get('message')}")
    return chk, report


def _manifest(root: Path) -> Tuple[Optional[Dict[str, Any]], Optional[str]]:
    data, err = _load_json(root / "manifest.json")
    if err:
        return None, err
    if not isinstance(data, dict):
        return None, "manifest.json must be a JSON object"
    return data, None


def _layers(manifest: Optional[Dict[str, Any]]) -> Dict[str, str]:
    if not manifest:
        return {}
    layers = manifest.get("layers")
    if isinstance(layers, dict):
        return {k: v for k, v in layers.items() if isinstance(v, str) and v}
    return {}


def check_manifest_layers(root: Path, manifest: Optional[Dict[str, Any]], manifest_err: Optional[str]) -> Check:
    chk = Check("manifest_layers", "Manifest layer references")
    if manifest_err:
        chk.fail(f"manifest.json: {manifest_err}")
        return chk
    if manifest is None:
        chk.fail("manifest.json unavailable")
        return chk
    if "mod_id" in manifest:
        chk.note("roster profile (mod_id); asset maps are covered by the release gate")
        return chk
    layers = manifest.get("layers")
    if not isinstance(layers, dict) or not layers:
        chk.fail("manifest.json/layers must be a non-empty object")
        return chk
    expected_type = {"dialogue": dict, "events": (dict, list), "roster": (dict, list), "shader": dict,
                     "rules": dict, "audio": dict, "sprites": (dict, list)}
    for key, rel in sorted(layers.items()):
        if rel == "":
            chk.note(f"layer '{key}' intentionally empty")
            continue
        target = _safe_member(root, root, rel)
        if target is None:
            chk.fail(f"layer '{key}': unsafe path {rel!r}")
            continue
        if not target.exists():
            chk.fail(f"layer '{key}': {rel} does not exist")
            continue
        if target.is_dir():
            chk.note(f"layer '{key}': directory {rel}")
            continue
        if target.suffix.lower() == ".json":
            data, err = _load_json(target)
            if err:
                chk.fail(f"layer '{key}' ({rel}): {err}")
            elif key in expected_type and not isinstance(data, expected_type[key]):
                chk.fail(f"layer '{key}' ({rel}): unexpected top-level JSON type {type(data).__name__}")
    chk.stats["layers"] = len(layers)
    return chk


def check_trilingual(root: Path, json_docs: Dict[str, Any]) -> Check:
    chk = Check("trilingual", "Trilingual AR/EN/JA completeness")
    checker = _load_trilingual_checker() or _fallback_string_validity
    bundles = 0
    errors: List[str] = []
    advisories: List[str] = []
    for rel, data in sorted(json_docs.items()):
        for label, node in _iter_nodes(data, rel):
            if isinstance(node, dict) and set(LANGS).intersection(node):
                bundles += 1
                for lang in LANGS:
                    value = node.get(lang)
                    if not isinstance(value, str):
                        errors.append(f"{label}: missing or non-string {lang!r} key")
                    else:
                        checker(value, lang, label, errors, advisories)
    for msg in errors:
        chk.fail(msg)
    for msg in advisories:
        chk.warn(msg)
    chk.stats["trilingual_bundles"] = bundles
    if bundles == 0:
        chk.warn("no en/ar/ja text bundles found; player-facing text will not be localized")
    return chk


def _arabic_strings(json_docs: Dict[str, Any]) -> Iterable[Tuple[str, str]]:
    for rel, data in sorted(json_docs.items()):
        for label, node in _iter_nodes(data, rel):
            if isinstance(node, dict) and isinstance(node.get("ar"), str):
                yield label + " [ar]", node["ar"]


def check_arabic_rtl(json_docs: Dict[str, Any], csv_texts: Dict[str, str]) -> Check:
    chk = Check("arabic_rtl", "Arabic right-to-left text hygiene")
    count = 0
    sources = [(label, value, True) for label, value in _arabic_strings(json_docs)]
    for rel, text in sorted(csv_texts.items()):
        for line_no, line in enumerate(text.splitlines(), start=1):
            if ARABIC_RE.search(line):
                sources.append((f"{rel}:{line_no}", line, False))
    for label, value, from_json in sources:
        count += 1
        for ch, name in BIDI_OVERRIDES.items():
            if ch in value:
                chk.fail(f"{label}: contains bidi override {name} (U+{ord(ch):04X}); use isolates (U+2066..U+2069)")
        for ch, name in BIDI_EMBEDDINGS.items():
            if ch in value:
                chk.warn(f"{label}: legacy bidi embedding {name} (U+{ord(ch):04X}); prefer isolates")
        opened = sum(value.count(o) for o in ISOLATE_OPENERS)
        closed = value.count(ISOLATE_CLOSER)
        if opened != closed:
            chk.fail(f"{label}: unbalanced bidi isolates ({opened} open, {closed} close)")
        if ARABIC_PRESENTATION_RE.search(value):
            chk.warn(f"{label}: Arabic presentation-form glyphs found; store logical letters and let the engine shape")
        if SCORE_BARE_RE.search(value) and not any(g in value for g in LTR_GUARDS):
            chk.warn(f"{label}: bare score/number range without LTR isolation may reorder in RTL")
        if from_json and value != value.strip():
            chk.warn(f"{label}: leading/trailing whitespace")
    chk.stats["arabic_strings"] = count
    return chk


def check_story_pack(root: Path, layers: Dict[str, str]) -> Check:
    chk = Check("story_pack", "Story pack scene graph")
    rel = layers.get("dialogue")
    if rel is None:
        if (root / "story_pack.json").is_file():
            rel = "story_pack.json"
        else:
            chk.skip("no dialogue/story pack declared")
            return chk
    target = _safe_member(root, root, rel)
    if target is None or not target.is_file():
        chk.fail(f"story pack {rel!r} missing or unsafe")
        return chk
    data, err = _load_json(target)
    if err:
        chk.fail(f"{rel}: {err}")
        return chk
    if not isinstance(data, dict):
        chk.fail(f"{rel}: must be a JSON object")
        return chk
    scenes = data.get("scenes")
    if not isinstance(scenes, list) or not scenes:
        chk.fail(f"{rel}: 'scenes' must be a non-empty array")
        return chk
    ids: List[str] = []
    for idx, scene in enumerate(scenes):
        if not isinstance(scene, dict) or not isinstance(scene.get("scene_id"), str) or not scene["scene_id"]:
            chk.fail(f"{rel}: scenes[{idx}] needs a non-empty string scene_id")
            continue
        ids.append(scene["scene_id"])
    dupes = sorted({s for s in ids if ids.count(s) > 1})
    for d in dupes:
        chk.fail(f"{rel}: duplicate scene_id {d!r}")
    id_set = set(ids)
    entry = data.get("entry_scene_id")
    if not isinstance(entry, str) or entry not in id_set:
        chk.fail(f"{rel}: entry_scene_id {entry!r} does not name a scene")
    edges: Dict[str, List[str]] = {s: [] for s in id_set}
    lines_total = 0
    for scene in scenes:
        if not isinstance(scene, dict) or not isinstance(scene.get("scene_id"), str):
            continue
        sid = scene["scene_id"]
        lines = scene.get("lines")
        if not isinstance(lines, list) or not lines:
            chk.fail(f"{rel}: scene {sid!r} has no lines")
            continue
        for li, line in enumerate(lines):
            lines_total += 1
            if not isinstance(line, dict):
                chk.fail(f"{rel}: scene {sid!r} line {li} must be an object")
                continue
            for field in ("speaker", "body"):
                if not isinstance(line.get(field), dict):
                    chk.fail(f"{rel}: scene {sid!r} line {li} missing trilingual {field}")
            choices = line.get("choices", [])
            if not isinstance(choices, list):
                chk.fail(f"{rel}: scene {sid!r} line {li} choices must be an array")
                continue
            seen: set = set()
            for ci, choice in enumerate(choices):
                if not isinstance(choice, dict):
                    chk.fail(f"{rel}: scene {sid!r} line {li} choice {ci} must be an object")
                    continue
                cid = choice.get("choice_id")
                if not isinstance(cid, str) or not cid:
                    chk.fail(f"{rel}: scene {sid!r} line {li} choice {ci} needs choice_id")
                elif cid in seen:
                    chk.fail(f"{rel}: scene {sid!r} line {li} duplicate choice_id {cid!r}")
                seen.add(cid)
                if not isinstance(choice.get("label"), dict):
                    chk.fail(f"{rel}: scene {sid!r} choice {cid!r} missing trilingual label")
                nxt = choice.get("next_scene_id", "")
                if nxt not in ("", None):
                    if nxt not in id_set:
                        chk.fail(f"{rel}: scene {sid!r} choice {cid!r} targets unknown scene {nxt!r}")
                    else:
                        edges[sid].append(nxt)
    if isinstance(entry, str) and entry in id_set:
        reached = {entry}
        stack = [entry]
        while stack:
            for nxt in edges.get(stack.pop(), []):
                if nxt not in reached:
                    reached.add(nxt)
                    stack.append(nxt)
        for orphan in sorted(id_set - reached):
            chk.warn(f"{rel}: scene {orphan!r} is unreachable from entry_scene_id")
    chk.stats["scenes"] = len(id_set)
    chk.stats["lines"] = lines_total
    return chk


def _check_magic(path: Path, table: Dict[str, Tuple[bytes, ...]]) -> Optional[str]:
    suffix = path.suffix.lower()
    if suffix not in table:
        return f"unsupported file type {suffix or '(none)'}"
    try:
        with path.open("rb") as handle:
            head = handle.read(16)
    except OSError as exc:
        return f"cannot read: {exc}"
    if not head.startswith(table[suffix]):
        return f"file signature does not match {suffix}"
    if suffix == ".webp" and head[8:12] != b"WEBP":
        return "file signature does not match .webp"
    return None


def check_audio_pack(root: Path, layers: Dict[str, str]) -> Check:
    chk = Check("audio_pack", "Audio pack")
    rel = layers.get("audio")
    if rel is None:
        chk.skip("no audio layer declared (optional)")
        return chk
    target = _safe_member(root, root, rel)
    if target is None or not target.is_file():
        chk.fail(f"audio manifest {rel!r} missing or unsafe")
        return chk
    data, err = _load_json(target)
    if err:
        chk.fail(f"{rel}: {err}")
        return chk
    if not isinstance(data, dict):
        chk.fail(f"{rel}: must be a JSON object")
        return chk
    tracks = data.get("track_overrides", {})
    if not isinstance(tracks, dict):
        chk.fail(f"{rel}: track_overrides must be an object")
        return chk
    if not tracks:
        chk.warn(f"{rel}: track_overrides is empty")
    base = target.parent
    durations: List[float] = []
    for cue, spec in sorted(tracks.items()):
        path_value = spec.get("path") if isinstance(spec, dict) else spec
        member = _safe_member(root, base, path_value)
        if member is None:
            chk.fail(f"{rel}: cue {cue!r} has unsafe or missing path {path_value!r}")
            continue
        if not member.is_file():
            chk.fail(f"{rel}: cue {cue!r} file {path_value!r} does not exist")
            continue
        problem = _check_magic(member, AUDIO_MAGIC)
        if problem:
            chk.fail(f"{rel}: cue {cue!r} ({path_value}): {problem}")
            continue
        if member.suffix.lower() == ".wav":
            try:
                with wave.open(str(member), "rb") as wav:
                    frames, rate = wav.getnframes(), wav.getframerate()
                    if rate <= 0 or wav.getnchannels() not in (1, 2):
                        chk.fail(f"{rel}: cue {cue!r} unsupported WAV format (rate={rate}, ch={wav.getnchannels()})")
                        continue
                    durations.append(frames / float(rate))
            except (wave.Error, EOFError, OSError) as exc:
                chk.fail(f"{rel}: cue {cue!r} unreadable WAV: {exc}")
    chk.stats["cues"] = len(tracks)
    if durations:
        chk.stats["wav_total_seconds"] = round(sum(durations), 3)
    return chk


def check_sprite_pack(root: Path, layers: Dict[str, str], files: Sequence[Path]) -> Check:
    chk = Check("sprite_pack", "Sprite pack")
    images = [p for p in files if p.suffix.lower() in IMAGE_MAGIC]
    for img in images:
        problem = _check_magic(img, IMAGE_MAGIC)
        if problem:
            chk.fail(f"{_rel(root, img)}: {problem}")
    rel = layers.get("sprites")
    if rel is None:
        if images:
            chk.note(f"{len(images)} image file(s) present without a sprites layer")
        else:
            chk.skip("no sprite layer declared (optional)")
        chk.stats["images"] = len(images)
        return chk
    target = _safe_member(root, root, rel)
    if target is None or not target.exists():
        chk.fail(f"sprites layer {rel!r} missing or unsafe")
        return chk
    if target.is_file() and target.suffix.lower() == ".json":
        data, err = _load_json(target)
        if err:
            chk.fail(f"{rel}: {err}")
            return chk
        for label, node in _iter_nodes(data, rel):
            if isinstance(node, str) and Path(node).suffix.lower() in IMAGE_MAGIC:
                member = _safe_member(root, target.parent, node)
                if member is None or not member.is_file():
                    chk.fail(f"{label}: referenced image {node!r} missing or unsafe")
    chk.stats["images"] = len(images)
    return chk


def check_shader(root: Path, layers: Dict[str, str]) -> Check:
    chk = Check("shader", "Shader preset")
    rel = layers.get("shader")
    if rel is None:
        chk.skip("no shader layer declared (optional)")
        return chk
    target = _safe_member(root, root, rel)
    if target is None or not target.is_file():
        chk.fail(f"shader preset {rel!r} missing or unsafe")
        return chk
    data, err = _load_json(target)
    if err:
        chk.fail(f"{rel}: {err}")
        return chk
    presets = data.get("presets") if isinstance(data, dict) and "presets" in data else [data]
    if not isinstance(presets, list) or not presets:
        chk.fail(f"{rel}: presets must be a non-empty array")
        return chk
    names = [p.get("name") for p in presets if isinstance(p, dict)]
    active = data.get("active_preset") if isinstance(data, dict) else None
    if active is not None and active not in names:
        chk.fail(f"{rel}: active_preset {active!r} does not name a preset")
    for idx, preset in enumerate(presets):
        if not isinstance(preset, dict):
            chk.fail(f"{rel}: presets[{idx}] must be an object")
            continue
        ext = preset.get("external_shader_path")
        if ext is None:
            continue
        member = _safe_member(root, target.parent, ext)
        if member is None or not member.is_file():
            chk.fail(f"{rel}: presets[{idx}] external_shader_path {ext!r} missing or unsafe")
            continue
        try:
            source = member.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            chk.fail(f"{rel}: {ext} unreadable as UTF-8: {exc}")
            continue
        if "#version" not in source:
            chk.warn(f"{ext}: no #version directive (GLSL 330 core expected)")
    chk.stats["presets"] = len(presets)
    return chk


def check_hd2d_look_bundles(json_docs: Dict[str, Any]) -> Check:
    chk = Check("hd2d_look_bundle", "HD-2D look bundles (engine parity)")
    found = 0
    for rel, data in sorted(json_docs.items()):
        if rel.endswith(".lookdev.json"):
            found += 1
            try:
                cdl, hints, name = look_bridge.split_resolve_document(data)
                report = look_bridge.resolve_to_bundle(cdl, hints, name=name)
            except (look_bridge.ResolveImportError, look_bridge.LookBundleError) as exc:
                chk.fail(f"{rel}: Look-Dev JSON does not convert: {exc}")
            else:
                for w in report["warnings"]:
                    chk.warn(f"{rel}: {w}")
            continue
        for label, node in _iter_nodes(data, rel):
            if not isinstance(node, dict):
                continue
            if "hd2d_look_bundle" in node:
                found += 1
                report = look_bridge.validate_look_bundle(node["hd2d_look_bundle"])
                for e in report["errors"]:
                    chk.fail(f"{label}/hd2d_look_bundle: {e}")
                for w in report["warnings"]:
                    chk.warn(f"{label}/hd2d_look_bundle: {w}")
                if report["valid"]:
                    chk.note(f"{label}/hd2d_look_bundle: valid ({report['matches_preset'] or 'custom look'})")
            if "look_bundle_name" in node:
                found += 1
                name = node["look_bundle_name"]
                try:
                    look_bridge._check_bundle_name(name)
                except look_bridge.LookBundleError:
                    chk.fail(f"{label}/look_bundle_name: must be printable string (1..47 chars)")
                else:
                    if name not in look_bridge.LOOK_BUNDLE_PRESETS:
                        chk.note(f"{label}/look_bundle_name: custom name {name!r} (no built-in seed)")
    chk.stats["bundles"] = found
    if found == 0:
        chk.skip("no hd2d_look_bundle declared (Classic flat identity)")
    return chk


# ---------------------------------------------------------------------- driver

def audit_mod_kit(mod_dir: Any, *, run_release_gate: bool = True) -> Dict[str, Any]:
    """Run every readiness check; never writes. Returns a deterministic report dict."""
    root = Path(os.path.abspath(str(mod_dir)))
    checks: List[Check] = []
    layout = check_layout(root)
    checks.append(layout)
    if layout.status == "fail":
        return _finish(mod_dir, checks)

    files = _walk_files(root)
    json_docs: Dict[str, Any] = {}
    csv_texts: Dict[str, str] = {}
    parse_issues = Check("json_parse", "JSON/CSV decoding")
    for path in files:
        rel = _rel(root, path)
        if path.suffix.lower() == ".json":
            data, err = _load_json(path)
            if err:
                parse_issues.fail(f"{rel}: {err}")
            else:
                json_docs[rel] = data
        elif path.suffix.lower() == ".csv":
            try:
                csv_texts[rel] = path.read_bytes().decode("utf-8", errors="strict").lstrip("\ufeff")
            except (OSError, UnicodeDecodeError) as exc:
                parse_issues.fail(f"{rel}: not valid UTF-8: {exc}")
    parse_issues.stats.update(json_files=len(json_docs), csv_files=len(csv_texts))

    gate, _report = check_release_gate(root, run_release_gate)
    manifest, manifest_err = _manifest(root)
    layers = _layers(manifest)
    checks.extend([
        gate,
        parse_issues,
        check_manifest_layers(root, manifest, manifest_err),
        check_trilingual(root, json_docs),
        check_arabic_rtl(json_docs, csv_texts),
        check_story_pack(root, layers),
        check_audio_pack(root, layers),
        check_sprite_pack(root, layers, files),
        check_shader(root, layers),
        check_hd2d_look_bundles(json_docs),
    ])
    report = _finish(mod_dir, checks)
    if manifest:
        report["pack_id"] = manifest.get("pack_id") or manifest.get("mod_id")
        report["version"] = manifest.get("version")
    return report


def _finish(mod_dir: Any, checks: List[Check]) -> Dict[str, Any]:
    counts = {"pass": 0, "warn": 0, "fail": 0, "skip": 0}
    for chk in checks:
        counts[chk.status] += 1
    return {
        "report_version": REPORT_VERSION,
        "mod_dir": Path(str(mod_dir)).as_posix(),
        "ready": counts["fail"] == 0,
        "summary": counts,
        "checks": [c.to_dict() for c in checks],
    }


def render_text(report: Dict[str, Any], *, verbose: bool = False) -> str:
    lines = [f"Mod kit readiness: {report['mod_dir']}"]
    if report.get("pack_id"):
        lines.append(f"  pack: {report['pack_id']} {report.get('version') or ''}".rstrip())
    for chk in report["checks"]:
        lines.append(f"  [{chk['status'].upper():4}] {chk['id']:<17} {chk['title']}")
        shown = chk["messages"] if verbose or chk["status"] in ("fail", "warn") else []
        for msg in shown[:50]:
            lines.append(f"         - {msg}")
        if len(shown) > 50:
            lines.append(f"         ... {len(shown) - 50} more")
    s = report["summary"]
    verdict = "READY" if report["ready"] else "NOT READY"
    lines.append(f"{verdict}: pass={s['pass']} warn={s['warn']} fail={s['fail']} skip={s['skip']}")
    return "\n".join(lines) + "\n"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Read-only pre-release mod-pack readiness audit.")
    parser.add_argument("--mod-dir", required=True, type=Path, help="Mod pack folder (contains manifest.json).")
    parser.add_argument("--json", action="store_true", help="Print the deterministic JSON report.")
    parser.add_argument("--verbose", action="store_true", help="Show notes for passing checks too.")
    parser.add_argument("--skip-release-gate", action="store_true",
                        help="Do not run tools/classic_mod_validator.py (faster; not for release sign-off).")
    args = parser.parse_args(argv)
    report = audit_mod_kit(args.mod_dir, run_release_gate=not args.skip_release_gate)
    if args.json:
        sys.stdout.write(json.dumps(report, indent=2, ensure_ascii=False, sort_keys=False) + "\n")
    else:
        text = render_text(report, verbose=args.verbose)
        try:
            sys.stdout.write(text)
        except UnicodeEncodeError:
            sys.stdout.write(text.encode("ascii", "backslashreplace").decode("ascii"))
    layout = report["checks"][0]
    if layout["id"] == "layout" and layout["status"] == "fail" and not Path(args.mod_dir).is_dir():
        return 2
    return 0 if report["ready"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
