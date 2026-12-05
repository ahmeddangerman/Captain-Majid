#!/usr/bin/env python3
"""Offline Classic/Rebirth folder validator and release privacy gate (stdlib only).

2026-12-02: standalone Task 019/022 tooling; no engine integration is implied.

Usage: python -B tools/classic_mod_validator.py PACK [--report OUTSIDE_PACK.json]
Exit codes: 0 valid, 1 invalid payload, 2 usage/output error. JSON on stdout is
stable: no timestamps, absolute source paths, locale-dependent order, or secrets.
``sha256`` hashes UTF-8 lines ``<file sha256>  <relative POSIX path>\n`` sorted
by path. It includes manifest.json and every regular file, including undeclared
assets. It is a content identity, not a signature or engine compatibility proof.

Supported manifest profiles are the engine's ``pack_id``/asset-layer profile
and ``mod_id``/Classic roster profile. The latter checks envelope, paths, text,
and collection types; gameplay stat/cross-reference validation remains native.
All title/description and nested language bundles must contain nonempty en/ar/ja
UTF-8 strings. Text/JSON files are strict UTF-8; original binary art/audio is
allowed. Links, reparse points, archives, private data and credentials fail closed.

The two release scripts call the ``package`` subcommand. Its allowlist selects
only named Classic executables from BuildDir; DLL/.so dependencies must be
explicitly named with --runtime-file. Everything in docs/ and the required
examples/sample-enhancement-kit is audited, then copied to a new portable folder.
Executable exceptions apply only to selected build artifacts, never mod assets.
SHA256SUMS covers all delivered files except itself. This tool does not build,
discover system dependencies, qualify gameplay, sign, archive, or publish.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile
import unicodedata


FORBIDDEN_EXTENSIONS = frozenset({
    ".nes", ".fds", ".unf", ".unif", ".rom", ".bin", ".ips", ".bps", ".ups",
    ".ram", ".sav", ".srm", ".state", ".cmjpack", ".cmjpdist", ".cmjball",
    ".exe", ".dll", ".com", ".scr", ".msi", ".so", ".dylib", ".o", ".obj",
    ".a", ".lib", ".pdb", ".dmp", ".zip", ".7z", ".rar", ".tar", ".gz",
    ".bz2", ".xz", ".iso", ".img", ".chd", ".cue", ".db", ".sqlite",
    ".sqlite3", ".pyc", ".pem", ".key", ".pfx", ".p12", ".kdbx", ".log",
})
PRIVATE_NAMES = frozenset({
    ".git", ".hg", ".svn", ".aws", ".azure", ".ssh", ".gnupg", ".codex",
    ".agents", ".venv", "__pycache__", "private", "captain-majid-analysis",
    "credentials", "credentials.json", "secrets", "secrets.json", "token.json",
    "tokens.json", "id_rsa", "id_ed25519", ".netrc", ".npmrc", ".pypirc",
})
TEXT_EXTENSIONS = frozenset({
    ".json", ".txt", ".md", ".rst", ".csv", ".tsv", ".yaml", ".yml", ".toml",
    ".ini", ".cfg", ".xml", ".svg", ".glsl", ".vert", ".frag", ".shader",
    ".slang", ".slangp", ".glslp", ".rebirth", ".team", ".series", ".html",
    ".css", ".js", ".lua", ".py", ".ps1", ".sh", ".license",
})
BINARY_EXTENSIONS = frozenset({".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp",
                               ".wav", ".ogg", ".flac", ".mp3", ".ttf", ".otf"})
PRIVATE_MAGIC = (b"NES\x1a", b"FDS\x1a", b"UNIF", b"PATCH", b"BPS1", b"UPS1", b"CMJ",
                 b"PK\x03\x04", b"PK\x05\x06", b"7z\xbc\xaf\x27\x1c", b"Rar!", b"\x1f\x8b")
EXECUTABLE_MAGIC = (b"MZ", b"\x7fELF", b"\xfe\xed\xfa\xce", b"\xce\xfa\xed\xfe",
                    b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe")
SECRET_PATTERN = re.compile(
    rb"-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----|"
    rb"\b(?:AKIA|ASIA)[A-Z0-9]{16}\b|\bgh[pousr]_[A-Za-z0-9]{20,}|"
    rb"\bgithub_pat_[A-Za-z0-9_]{20,}|\bsk-(?:proj-)?[A-Za-z0-9_-]{20,}|"
    rb"\bAIza[A-Za-z0-9_-]{30,}|"
    rb"(?i:(?:api[_-]?key|access[_-]?token|refresh[_-]?token|client[_-]?secret|"
    rb"aws_secret_access_key|password|passwd)[\"']?\s*[:=]\s*[\"']?[^\s\x00-\x1f\"',;<>]{8,})"
)
LAYERS = frozenset({"rules", "roster", "events", "dialogue", "sprites", "audio", "shader"})
ASSET_MAPS = frozenset({"sprite_sheets", "audio_tracks", "scene_files"})
TRILINGUAL_FIELDS = frozenset({"title", "description", "display_name", "move_name", "team_name"})
SEMVER = re.compile(r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\Z")
IDENTIFIER = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\Z")
RESERVED = re.compile(r"(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\..*)?\Z", re.I)
BINARIES = {
    "windows": ("captain-match-window.exe", "captain-classic-sdl.exe", "captain-match-lab.exe"),
    "linux": ("captain-classic-sdl", "captain-match-lab"),
}


def issue(errors, code, path, message):
    errors.append({"code": code, "path": path, "message": message})


def unsafe_path(path):
    """Require one unambiguous, portable relative POSIX spelling."""
    if not isinstance(path, str) or not path:
        return True
    if any(ord(c) < 32 or ord(c) == 127 or c in '\\:<>"|?*' for c in path):
        return True
    try:
        path.encode("utf-8", errors="strict")
    except UnicodeError:
        return True
    return any(part in ("", ".", "..") or part.endswith((" ", ".")) or RESERVED.fullmatch(part)
               for part in path.split("/"))


def is_link(path):
    info = path.lstat()
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) & getattr(stat, "FILE_ATTRIBUTE_REPARSE_POINT", 0x400))


def has_link_component(path):
    for part in (path, *path.parents):
        if os.path.lexists(part) and is_link(part):
            return True
    return False


def forbidden_extension(path):
    name = Path(path).name.lower()
    # Check every suffix so e.g. save.nes.txt and private.cmjpack.backup fail too.
    return any(s in FORBIDDEN_EXTENSIONS or s.startswith(".cmj") or re.fullmatch(r"\.state\d*", s)
               for s in Path("file" + name if name.startswith(".") else name).suffixes) or ".so." in name


def private_path(path):
    return any(part.lower() in PRIVATE_NAMES or part.lower().startswith(".env")
               or part.lower().startswith("credentials.") or part.lower().startswith("secrets.")
               for part in path.split("/"))


def strict_json(text):
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result:
                raise ValueError("Duplicate JSON key")
            result[key] = value
        return result

    def reject_constant(_):
        raise ValueError("Non-finite JSON number")

    def finite_float(value):
        result = float(value)
        if not math.isfinite(result):
            raise ValueError("Non-finite JSON number")
        return result

    return json.loads(text, object_pairs_hook=pairs, parse_constant=reject_constant, parse_float=finite_float)


def check_trilingual(value, label, errors):
    if not isinstance(value, dict) or any(
        not isinstance(value.get(lang), str) or not value[lang].strip() for lang in ("en", "ar", "ja")
    ):
        issue(errors, "trilingual", label, "Expected nonempty en, ar and ja strings")


def check_json_tree(value, label, errors, path_field=False):
    if isinstance(value, str):
        try:
            value.encode("utf-8", errors="strict")
        except UnicodeError:
            issue(errors, "utf8", label, "JSON contains an invalid Unicode scalar")
        if path_field and unsafe_path(value):
            issue(errors, "unsafe_path", label, "Expected a portable relative asset path")
    elif isinstance(value, dict):
        if {"en", "ar", "ja"}.intersection(value):
            check_trilingual(value, label, errors)
        for key, child in sorted(value.items()):
            check_json_tree(key, label, errors)
            if key in TRILINGUAL_FIELDS:
                check_trilingual(child, label + "/" + key, errors)
            check_json_tree(child, label + "/" + key, errors,
                            path_field or key in {"path", "file", "src"} or key.endswith(("_path", "_file")))
    elif isinstance(value, list):
        for i, child in enumerate(value):
            check_json_tree(child, label + "/" + str(i), errors, path_field)


def check_manifest(data, files, errors):
    if not isinstance(data, dict):
        issue(errors, "manifest_json", "manifest.json", "Manifest must be a JSON object")
        return
    roster = "mod_id" in data
    if roster == ("pack_id" in data):
        issue(errors, "manifest_schema", "manifest.json", "Expected exactly one of pack_id or mod_id")
        return
    required = {"mod_id", "version", "title", "target_mode"} if roster else {
        "pack_id", "version", "title", "description", "author", "license", "target_engine_api", "layers"}
    allowed = (required | {"schema_version", "description", "author", "players", "special_moves", "teams",
                           "stage_overrides", "assets"}) if roster else (required | {"schema_version"})
    for key in sorted(required - data.keys()):
        issue(errors, "manifest_schema", "manifest.json/" + key, "Required field is missing")
    for key in sorted(data.keys() - allowed):
        issue(errors, "manifest_schema", "manifest.json/" + key, "Unknown manifest field")
    identity = data.get("mod_id" if roster else "pack_id")
    if not isinstance(identity, str) or not IDENTIFIER.fullmatch(identity) or identity in (".", ".."):
        issue(errors, "manifest_schema", "manifest.json", "Invalid pack identifier")
    for key in ("version",) if roster else ("version", "target_engine_api"):
        version = data.get(key)
        if not isinstance(version, str) or not SEMVER.fullmatch(version) or any(
            len(n) > 10 or int(n) > 0xFFFFFFFF for n in version.split(".")
        ):
            issue(errors, "manifest_schema", "manifest.json/" + key, "Expected major.minor.patch (uint32)")
    for key in ("title", "description"):
        if key in data or key in required:
            check_trilingual(data.get(key), "manifest.json/" + key, errors)
    for key in ("author", "license"):
        if key in data and (not isinstance(data[key], str) or not data[key].strip()):
            issue(errors, "manifest_schema", "manifest.json/" + key, "Expected a nonempty string")
    references = []
    if roster:
        if data.get("target_mode") not in ("classic_override", "rebirth_mod"):
            issue(errors, "manifest_schema", "manifest.json/target_mode", "Unsupported Classic/Rebirth target mode")
        if "schema_version" in data and (type(data["schema_version"]) is not int or data["schema_version"] != 1):
            issue(errors, "manifest_schema", "manifest.json/schema_version", "Expected schema version 1")
        for key in ("players", "special_moves", "teams", "stage_overrides"):
            if key in data and (not isinstance(data[key], list) or any(not isinstance(x, dict) for x in data[key])):
                issue(errors, "manifest_schema", "manifest.json/" + key, "Expected an array of objects")
        assets = data.get("assets", {})
        if not isinstance(assets, dict) or assets.keys() - ASSET_MAPS:
            issue(errors, "manifest_schema", "manifest.json/assets", "Expected known asset maps")
        else:
            for key, mapping in sorted(assets.items()):
                if not isinstance(mapping, dict):
                    issue(errors, "manifest_schema", "manifest.json/assets/" + key, "Expected an asset map")
                else:
                    references.extend(("assets/" + key + "/" + name, path) for name, path in mapping.items())
    else:
        if "schema_version" in data and (type(data["schema_version"]) is not int or data["schema_version"] != 1):
            issue(errors, "manifest_schema", "manifest.json/schema_version", "Expected schema version 1")
        layers = data.get("layers")
        if not isinstance(layers, dict) or layers.keys() - LAYERS:
            issue(errors, "manifest_schema", "manifest.json/layers", "Expected known asset layers")
        else:
            references.extend(("layers/" + key, path) for key, path in layers.items() if path != "")
    for label, path in references:
        label = "manifest.json/" + label
        if unsafe_path(path):
            issue(errors, "unsafe_path", label, "Expected a portable relative asset path")
        elif path not in files and not any(name.startswith(path + "/") for name in files):
            issue(errors, "missing_asset", label, "Declared asset does not exist in the audited folder")
        elif forbidden_extension(path):
            issue(errors, "forbidden_extension", label, "Private/ROM/executable asset is forbidden")


def check_review_csv(text, relative, errors):
    """Validate optional Arabic dub / moves review CSVs when included in a pack."""
    stripped = text.lstrip("\ufeff")
    try:
        reader = csv.DictReader(io.StringIO(stripped))
        fieldnames = reader.fieldnames or []
        rows = list(reader)
    except csv.Error as exc:
        issue(errors, "csv_schema", relative, f"Malformed CSV: {exc}")
        return
    headers = [h.strip() for h in fieldnames if h is not None]
    if relative == "arabic_dub_template.csv":
        required = ("type_id", "role_hint", "english", "japanese", "current_arabic_default", "human_arabic_dub", "notes")
        id_col, ar_col = "type_id", "current_arabic_default"
    else:
        required = ("id", "category", "english", "japanese", "current_arabic_draft", "human_approved_arabic_dub", "notes")
        id_col, ar_col = "id", "current_arabic_draft"
    missing = [col for col in required if col not in headers]
    if missing:
        issue(errors, "csv_schema", relative, f"Missing required CSV column(s): {', '.join(missing)}")
        return
    if not rows:
        issue(errors, "csv_schema", relative, "Review CSV must contain at least one row")
        return
    for idx, raw in enumerate(rows, start=2):
        cleaned = {k.strip(): (v or "").strip() for k, v in raw.items() if k is not None}
        if not any(cleaned.values()):
            continue
        if not cleaned.get(id_col) or not cleaned.get("english") or not cleaned.get("japanese") or not cleaned.get(ar_col):
            issue(errors, "csv_schema", f"{relative}:{idx}", f"Row {idx} is missing required {id_col}/english/japanese/{ar_col}")
            return
        if id_col == "type_id":
            try:
                tid = int(cleaned["type_id"])
            except ValueError:
                issue(errors, "csv_schema", f"{relative}:{idx}", f"Row {idx} has non-integer type_id")
                return
            if not (1 <= tid <= 255):
                issue(errors, "csv_schema", f"{relative}:{idx}", f"Row {idx} type_id {tid} out of range 1..255")
                return


def audit_file(path, relative, errors, native=None):
    """Hash bytes and apply privacy policy, with an explicit native-build exception."""
    if private_path(relative):
        issue(errors, "private_path", relative, "Private or credential path is forbidden")
    if forbidden_extension(relative) and native is None:
        issue(errors, "forbidden_extension", relative, "Private/ROM/executable/archive extension is forbidden")
    try:
        contents = path.read_bytes()
    except OSError:
        issue(errors, "read", relative, "Cannot read regular file")
        return None, None
    if contents.startswith(PRIVATE_MAGIC) or (native is None and contents.startswith(EXECUTABLE_MAGIC)):
        issue(errors, "forbidden_content", relative, "Private/ROM/patch/archive/executable signature is forbidden")
    if native is not None and not contents.startswith(b"MZ" if native == "windows" else b"\x7fELF"):
        issue(errors, "native_binary", relative, "Selected build artifact has the wrong native binary signature")
    if SECRET_PATTERN.search(contents):
        issue(errors, "credential", relative, "Credential-like content is forbidden (value redacted)")
    data = None
    if native is None:
        ext = path.suffix.lower()
        if ext not in BINARY_EXTENSIONS or ext in TEXT_EXTENSIONS:
            try:
                text = contents.decode("utf-8", errors="strict")
                if "\x00" in text:
                    raise UnicodeError("NUL in text")
            except UnicodeError:
                issue(errors, "utf8", relative, "Text must be valid UTF-8 without NUL bytes")
            else:
                if ext == ".json":
                    try:
                        data = strict_json(text)
                        check_json_tree(data, relative, errors)
                    except (ValueError, RecursionError):
                        issue(errors, "manifest_json" if relative == "manifest.json" else "json",
                              relative, "Invalid JSON, duplicate keys, or unsupported nesting/number")
                elif ext == ".csv" and relative in ("arabic_dub_template.csv", "arabic_moves_and_ui_review.csv"):
                    check_review_csv(text, relative, errors)
    entry = {"path": relative, "size": len(contents), "sha256": hashlib.sha256(contents).hexdigest()}
    return entry, data


def walk_files(root, errors):
    files = {}
    collisions = {}

    def visit(directory):
        try:
            children = sorted(directory.iterdir(), key=lambda p: p.name)
        except OSError:
            issue(errors, "read", directory.relative_to(root).as_posix(), "Cannot enumerate directory")
            return
        for path in children:
            relative = path.relative_to(root).as_posix()
            if unsafe_path(relative):
                issue(errors, "unsafe_path", relative, "Nonportable or unsafe file path")
            key = unicodedata.normalize("NFC", relative).casefold()
            if key in collisions:
                issue(errors, "path_collision", relative, "Case/Unicode filename collision")
            collisions[key] = relative
            try:
                if is_link(path):
                    issue(errors, "link", relative, "Symbolic links and reparse points are forbidden")
                elif path.is_dir():
                    if private_path(relative):
                        issue(errors, "private_path", relative, "Private or credential directory is forbidden")
                    else:
                        visit(path)
                elif path.is_file():
                    files[relative] = path
                else:
                    issue(errors, "special_file", relative, "Only regular files and directories are allowed")
            except OSError:
                issue(errors, "read", relative, "Cannot inspect file")
    visit(root)
    return files


def final_report(entries, errors, **extra):
    entries.sort(key=lambda e: e["path"])
    errors.sort(key=lambda e: (e["path"], e["code"], e["message"]))
    sums = checksum_lines(entries)
    return {"report_version": 1, "valid": not errors, "sha256": hashlib.sha256(sums.encode("utf-8")).hexdigest(),
            "files": entries, "errors": errors, **extra}


def checksum_lines(entries):
    return "".join(f'{entry["sha256"]}  {entry["path"]}\n' for entry in entries)


def check_scripts(path, errors):
    try:
        from tools.classic_creator_studio import validate_script_pack_json
    except ImportError:  # Invoked directly via `python tools/classic_mod_validator.py`
        tools_dir = str(Path(__file__).resolve().parent)
        if tools_dir not in sys.path:
            sys.path.insert(0, tools_dir)
        from classic_creator_studio import validate_script_pack_json
    try:
        raw = path.read_bytes()
    except OSError:
        issue(errors, "read", "scripts.json", "Cannot read scripts.json")
        return
    diag = validate_script_pack_json(raw)
    if not diag["valid"]:
        for err in diag["errors"]:
            sid = err.get("script_id") or ""
            label = f"scripts.json/{sid}" if sid else "scripts.json"
            issue(errors, "script_schema", label, f"Line {err['line']}, column {err['column']}: {err['message']}")


def validate_pack(folder):
    """Return a deterministic, JSON-serializable validation report; never mutate input."""
    root = Path(os.path.abspath(folder))
    errors, entries = [], []
    try:
        if not root.is_dir():
            issue(errors, "root", ".", "Pack folder does not exist or is not a directory")
            return final_report(entries, errors)
        if has_link_component(root):
            issue(errors, "link", ".", "Pack root must not traverse links/reparse points")
            return final_report(entries, errors)
        files = walk_files(root, errors)
        manifest_data = None
        for relative, path in sorted(files.items()):
            entry, data = audit_file(path, relative, errors)
            if entry:
                entries.append(entry)
            if relative == "manifest.json":
                manifest_data = data
        if "manifest.json" not in files:
            issue(errors, "manifest_missing", "manifest.json", "Required manifest.json is missing")
        elif not any(e["path"] == "manifest.json" and e["code"] in ("manifest_json", "utf8") for e in errors):
            check_manifest(manifest_data, files, errors)
        if "scripts.json" in files and not any(
            e["path"] == "scripts.json" and e["code"] in ("json", "utf8") for e in errors
        ):
            check_scripts(files["scripts.json"], errors)
    except (OSError, RecursionError):
        issue(errors, "read", ".", "Cannot completely audit pack folder")
    return final_report(entries, errors)


def is_within(path, directory):
    return path == directory or directory in path.parents


def package_release(source_root, build_dir, output_dir, platform, dry_run=False, binaries=(), runtime_files=()):
    """Audit a fixed payload before writing; stage, rehash, then rename into new output."""
    source = Path(os.path.abspath(source_root))
    built = Path(os.path.abspath(build_dir))
    output = Path(os.path.abspath(output_dir))
    docs = source / "docs"
    kit = source / "examples" / "sample-enhancement-kit"
    errors, entries, sources = [], [], {}
    for label, path in (("source", source), ("build", built), ("docs", docs), ("kit", kit)):
        if not path.is_dir():
            issue(errors, "missing_input", label, "Required input directory is missing")
        elif has_link_component(path):
            issue(errors, "link", label, "Input directory must not traverse links/reparse points")
    if os.path.lexists(output):
        issue(errors, "output", ".", "Output must be a new directory; existing destinations are never overwritten")
    if has_link_component(output.parent):
        issue(errors, "output", ".", "Output must not traverse links/reparse points")
    for path in (built, docs, kit):
        if is_within(output, path) or is_within(path, output):
            issue(errors, "output", ".", "Output and input trees must not overlap")
    if errors:
        return final_report(entries, errors, platform=platform, dry_run=dry_run)
    kit_report = validate_pack(kit)
    for error in kit_report["errors"]:
        issue(errors, error["code"], "examples/sample-enhancement-kit/" + error["path"], error["message"])
    for prefix, directory in (("docs", docs), ("examples/sample-enhancement-kit", kit)):
        local_errors = []
        files = walk_files(directory, local_errors)
        for error in local_errors:
            issue(errors, error["code"], prefix + "/" + error["path"], error["message"])
        for relative, path in sorted(files.items()):
            destination = prefix + "/" + relative
            entry, _ = audit_file(path, destination, errors)
            if entry:
                entries.append(entry)
                sources[destination] = path
        if not files:
            issue(errors, "missing_input", prefix, "Required payload directory contains no regular files")
    selected = list(binaries) if binaries else [name for name in BINARIES[platform] if os.path.lexists(built / name)]
    if not selected:
        issue(errors, "missing_binary", "build", "No supported Classic binary was found")
    seen = set()
    for name, runtime in [(n, False) for n in selected] + [(n, True) for n in runtime_files]:
        if unsafe_path(name) or "/" in name or name.casefold() in seen:
            issue(errors, "unsafe_path", "build", "Build filenames must be unique portable basenames")
            continue
        seen.add(name.casefold())
        if (not runtime and name not in BINARIES[platform]) or (runtime and not (
            name.lower().endswith(".dll") if platform == "windows" else re.fullmatch(r"lib[^/]+\.so(?:\.[0-9]+)*", name)
        )):
            issue(errors, "native_binary", "build", "Unsupported executable or runtime dependency name")
            continue
        # The extension exception is exact, and never admits a private suffix chain.
        if runtime and forbidden_extension(name[:-4] if platform == "windows" else name.split(".so", 1)[0]):
            issue(errors, "forbidden_extension", "build", "Runtime dependency name contains a private extension")
            continue
        path = built / name
        try:
            if is_link(path) or not path.is_file():
                issue(errors, "link", name, "Selected build artifact must be a regular file without links")
                continue
        except OSError:
            issue(errors, "missing_binary", name, "Selected build artifact is missing")
            continue
        entry, _ = audit_file(path, name, errors, native=platform)
        if entry:
            entries.append(entry)
            sources[name] = path
    report = final_report(entries, errors, platform=platform, dry_run=dry_run)
    if errors or dry_run:
        return report
    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=".classic-release-", dir=output.parent))
    try:
        for entry in entries:
            destination = staging / entry["path"]
            original = sources[entry["path"]]
            if has_link_component(original):
                raise ValueError("Payload changed after privacy audit")
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(original, destination)
            if hashlib.sha256(destination.read_bytes()).hexdigest() != entry["sha256"]:
                raise ValueError("Payload changed after privacy audit")
            destination.chmod(0o755 if platform == "linux" and entry["path"] in seen else 0o644)
        (staging / "SHA256SUMS").write_bytes(checksum_lines(entries).encode("utf-8"))
        if os.path.lexists(output):
            raise ValueError("Output appeared during packaging; refusing to overwrite")
        staging.rename(output)
    except (OSError, ValueError):
        issue(errors, "package_write", ".", "Could not publish unchanged audited payload to a new output directory")
        report = final_report(entries, errors, platform=platform, dry_run=dry_run)
    finally:
        if staging.exists():
            shutil.rmtree(staging)
    return report


def render_report(report):
    # ensure_ascii also safely represents hostile filenames/surrogates in reports.
    return json.dumps(report, sort_keys=True, ensure_ascii=True, indent=2) + "\n"


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    if argv and argv[0] == "package":
        parser.add_argument("command", choices=["package"])
        parser.add_argument("--platform", choices=sorted(BINARIES), required=True)
        parser.add_argument("--source-root", type=Path, default=Path(__file__).resolve().parents[1])
        parser.add_argument("--build-dir", type=Path, required=True)
        parser.add_argument("--output-dir", type=Path, required=True)
        parser.add_argument("--dry-run", action="store_true")
        parser.add_argument("--binary", action="append", default=[])
        parser.add_argument("--runtime-file", action="append", default=[])
        args = parser.parse_args(argv)
        try:
            report = package_release(args.source_root, args.build_dir, args.output_dir, args.platform,
                                     args.dry_run, args.binary, args.runtime_file)
        except OSError:
            print("Packaging failed: cannot access input/output filesystem", file=sys.stderr)
            return 2
    else:
        parser.add_argument("pack", type=Path)
        parser.add_argument("--report", type=Path, help="Also save JSON outside the audited pack")
        args = parser.parse_args(argv)
        if args.report:
            if is_within(args.report.resolve(), args.pack.resolve()):
                parser.error("--report must be outside the audited pack")
        report = validate_pack(args.pack)
        if args.report:
            try:
                args.report.parent.mkdir(parents=True, exist_ok=True)
                args.report.write_bytes(render_report(report).encode("utf-8"))
            except OSError:
                print("Cannot write validation report", file=sys.stderr)
                return 2
    sys.stdout.write(render_report(report))
    return 0 if report["valid"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
