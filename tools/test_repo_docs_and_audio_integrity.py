#!/usr/bin/env python3
"""Starter audio pack WAV/manifest checks, host --audio-pack parity, and repo doc/git hygiene."""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import wave

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from tools import classic_creator_studio as studio  # noqa: E402
from tools import classic_mod_validator as validator  # noqa: E402
from tools import verify_all_offline as offline  # noqa: E402

BUILD_DIR = Path(
    os.environ.get("CAPTAIN_BUILD_DIR", str(REPO_ROOT / "build" / "task013-msvc-final"))
).resolve()

REQUIRED_DOC_PATHS = (
    "AGENTS.md",
    "GEMINI.md",
    "AUDIT.md",
    "docs/CLI_HANDOFF.md",
    "docs/WORK_LOG.md",
    "docs/PORT_STATUS.md",
    "docs/PLAYABLE_DEMO.md",
)

FORBIDDEN_TRACKED_EXTS = {
    ".nes",
    ".fds",
    ".unf",
    ".unif",
    ".rom",
    ".ips",
    ".bps",
    ".ups",
    ".xdelta",
    ".cmjpack",
    ".cmjpdist",
    ".cmjball",
    ".cmjsession",
    ".cmjmatch",
    ".cmjstate",
    ".ram",
    ".sav",
    ".srm",
    ".state",
    ".obj",
    ".o",
    ".pdb",
    ".exe",
    ".dll",
}


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _win32_hidden_startupinfo():
    if os.name != "nt":
        return None
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 0  # SW_HIDE
    return si


class RepoDocsAndAudioIntegrityTests(unittest.TestCase):
    def test_starter_audio_pack_manifest_and_wav_headers(self) -> None:
        audio_dir = REPO_ROOT / "examples" / "classic_mod_kit" / "audio_pack"
        manifest_path = audio_dir / "audio_manifest.json"
        self.assertTrue(manifest_path.is_file(), f"Missing {manifest_path}")

        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(manifest.get("format_version"), 1)
        overrides = manifest.get("track_overrides", {})
        self.assertIsInstance(overrides, dict)
        for cue, wav_name in (
            ("text_typewriter_blip", "blip.wav"),
            ("referee_whistle_short", "whistle.wav"),
        ):
            self.assertIn(cue, overrides)
            self.assertEqual(overrides[cue].get("path"), wav_name)
            wav_path = audio_dir / wav_name
            self.assertTrue(wav_path.is_file(), f"Missing {wav_path}")
            raw = wav_path.read_bytes()
            self.assertGreaterEqual(len(raw), 44)
            self.assertEqual(raw[:4], b"RIFF", f"{wav_name} missing RIFF header")
            self.assertEqual(raw[8:12], b"WAVE", f"{wav_name} missing WAVE header")
            with wave.open(str(wav_path), "rb") as wf:
                self.assertEqual(wf.getcomptype(), "NONE", f"{wav_name} must be uncompressed PCM")
                self.assertIn(wf.getnchannels(), (1, 2))
                self.assertIn(wf.getsampwidth(), (1, 2))
                self.assertGreater(wf.getframerate(), 0)
                self.assertGreater(wf.getnframes(), 0)

        errors: list[dict] = []
        files = validator.walk_files(audio_dir, errors)
        for rel, path in sorted(files.items()):
            validator.audit_file(path, rel, errors)
        self.assertEqual(errors, [], f"Audio pack audit errors: {errors}")

    def test_audio_mixer_and_mod_manifest_cpp_suites(self) -> None:
        suffix = ".exe" if os.name == "nt" else ""
        stems = ("classic-agy-audio-mixer-tests", "classic-agy-mod-manifest-tests")
        for stem in stems:
            exe = BUILD_DIR / f"{stem}{suffix}"
            if not exe.is_file():
                self.skipTest(f"Binary not found in {BUILD_DIR}: {exe.name}")
            with self.subTest(binary=exe.name):
                proc = subprocess.run(
                    [str(exe)],
                    cwd=str(REPO_ROOT),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=30,
                )
                self.assertEqual(
                    proc.returncode,
                    0,
                    f"{exe.name} failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}",
                )

    def test_both_hosts_accept_starter_audio_pack_en_and_ar(self) -> None:
        suffix = ".exe" if os.name == "nt" else ""
        sdl_exe = BUILD_DIR / f"captain-classic-sdl{suffix}"
        win_exe = BUILD_DIR / f"captain-match-window{suffix}"
        rt_exe = BUILD_DIR / f"match-runtime-tests{suffix}"
        lab_exe = BUILD_DIR / f"captain-match-lab{suffix}"

        if not (sdl_exe.is_file() and win_exe.is_file() and rt_exe.is_file() and lab_exe.is_file()):
            self.skipTest(f"Host or runtime/lab binaries missing in {BUILD_DIR}")

        audio_dir = REPO_ROOT / "examples" / "classic_mod_kit" / "audio_pack"
        audio_manifest = audio_dir / "audio_manifest.json"
        audio_modes = (
            ("dir", audio_dir),
            ("manifest", audio_manifest),
        )
        with tempfile.TemporaryDirectory(prefix="captain_audio_pack_host_") as tmp:
            work = Path(tmp)
            pack = work / "syn.cmjpack"
            pack.write_bytes(offline.synthetic_pack())
            sess = work / "syn.cmjsession"
            save = work / "syn.cmjmatch"
            subprocess.run(
                [str(rt_exe), "--write-synthetic-pass-target", str(sess)],
                check=True,
                capture_output=True,
                timeout=20,
            )
            raw_sess = bytearray(sess.read_bytes())
            field_idx = raw_sess.find(b"CMJFIELD1")
            if field_idx >= 0:
                struct.pack_into("<BBH", raw_sess, field_idx + 23 + 2 * 4, 1, 5, 700)
                sess.write_bytes(bytes(raw_sess))
            subprocess.run(
                [str(lab_exe), str(pack), str(sess), "--demo", "1", "6", "--save", str(save)],
                check=True,
                capture_output=True,
                timeout=20,
            )

            hosts = (
                ("sdl", sdl_exe, "--lang", dict(os.environ, SDL_VIDEODRIVER="dummy")),
                ("win32", win_exe, "--language", None),
            )
            for mode_name, audio_arg in audio_modes:
                for hname, exe, lang_flag, env in hosts:
                    digests: dict[str, str] = {}
                    for lang in ("en", "ar"):
                        with self.subTest(mode=mode_name, host=hname, lang=lang):
                            out_bmp = work / f"audio_{mode_name}_{hname}_{lang}.bmp"
                            # Place --no-audio --render-check <bmp> first
                            cmd = [
                                str(exe),
                                str(pack),
                                "--resume",
                                str(save),
                                "--no-audio",
                                "--render-check",
                                str(out_bmp),
                                "--audio-pack",
                                str(audio_arg),
                                lang_flag,
                                lang,
                            ]
                            proc = subprocess.run(
                                cmd,
                                cwd=str(REPO_ROOT),
                                env=env,
                                startupinfo=_win32_hidden_startupinfo(),
                                capture_output=True,
                                text=True,
                                encoding="utf-8",
                                errors="replace",
                                timeout=30,
                            )
                            self.assertEqual(
                                proc.returncode,
                                0,
                                f"{hname} --audio-pack ({mode_name}) {lang} failed:\n{proc.stdout}\n{proc.stderr}",
                            )
                            w, h, nbytes = offline.verify_bmp(out_bmp)
                            self.assertGreater(w, 0)
                            self.assertGreater(h, 0)
                            self.assertGreater(nbytes, 10_000)
                            digests[lang] = _sha256(out_bmp)
                    with self.subTest(mode=mode_name, host=hname, check="en_distinct_from_ar"):
                        self.assertNotEqual(digests["en"], digests["ar"])

    def test_repo_docs_and_git_hygiene_invariants(self) -> None:
        for rel in REQUIRED_DOC_PATHS:
            with self.subTest(doc=rel):
                p = REPO_ROOT / rel
                self.assertTrue(p.is_file(), f"Missing required doc: {rel}")
                self.assertFalse(validator.is_link(p), f"Doc path is a link: {rel}")
                self.assertGreater(p.stat().st_size, 0, f"Empty required doc: {rel}")

        if not (REPO_ROOT / ".git").exists():
            return
        proc = subprocess.run(
            ["git", "ls-files"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=20,
        )
        self.assertEqual(proc.returncode, 0, f"git ls-files failed: {proc.stderr}")
        forbidden_hits: list[str] = []
        for line in proc.stdout.splitlines():
            rel = line.strip()
            if not rel:
                continue
            ext = Path(rel).suffix.lower()
            if ext in FORBIDDEN_TRACKED_EXTS:
                forbidden_hits.append(rel)
        self.assertEqual(
            forbidden_hits,
            [],
            f"Forbidden ROM/RAM/dump/binary files tracked in git: {forbidden_hits}",
        )

    def test_studio_assigned_audio_pack_loads_in_both_hosts(self) -> None:
        suffix = ".exe" if os.name == "nt" else ""
        sdl_exe = BUILD_DIR / f"captain-classic-sdl{suffix}"
        win_exe = BUILD_DIR / f"captain-match-window{suffix}"
        rt_exe = BUILD_DIR / f"match-runtime-tests{suffix}"
        lab_exe = BUILD_DIR / f"captain-match-lab{suffix}"

        if not (sdl_exe.is_file() and win_exe.is_file() and rt_exe.is_file() and lab_exe.is_file()):
            self.skipTest(f"Host or runtime/lab binaries missing in {BUILD_DIR}")

        buf = io.BytesIO()
        with wave.open(buf, "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(22050)
            wf.writeframes(b"\x00\x20\x00\xe0" * 200)
        wav_bytes = buf.getvalue()

        with tempfile.TemporaryDirectory(prefix="captain_studio_audio_e2e_") as tmp:
            work = Path(tmp)
            tmp_kit = work / "mod_kit_audio"
            shutil.copytree(REPO_ROOT / "examples" / "classic_mod_kit", tmp_kit)
            tmp_audio_dir = tmp_kit / "audio_pack"
            assigned = studio.assign_audio_event_wav(
                tmp_audio_dir,
                "crowd_goal_cheer",
                wav_bytes,
                target_rel_path="goal_cheer_synth.wav",
            )
            self.assertTrue(assigned["ok"])

            audio_check = studio.validate_audio_pack_files(tmp_audio_dir)
            self.assertTrue(audio_check["valid"], f"Audio dir invalid: {audio_check['errors']}")
            mod_check = validator.validate_pack(tmp_kit)
            self.assertTrue(mod_check.get("valid"), f"Mod kit validator failed: {mod_check}")
            self.assertEqual(mod_check.get("errors"), [])

            pack = work / "syn.cmjpack"
            pack.write_bytes(offline.synthetic_pack())
            sess = work / "syn.cmjsession"
            save = work / "syn.cmjmatch"
            subprocess.run(
                [str(rt_exe), "--write-synthetic-pass-target", str(sess)],
                check=True,
                capture_output=True,
                timeout=20,
            )
            raw_sess = bytearray(sess.read_bytes())
            field_idx = raw_sess.find(b"CMJFIELD1")
            if field_idx >= 0:
                struct.pack_into("<BBH", raw_sess, field_idx + 23 + 2 * 4, 1, 5, 700)
                sess.write_bytes(bytes(raw_sess))
            subprocess.run(
                [str(lab_exe), str(pack), str(sess), "--demo", "1", "6", "--save", str(save)],
                check=True,
                capture_output=True,
                timeout=20,
            )

            hosts = (
                ("sdl", sdl_exe, "--lang", dict(os.environ, SDL_VIDEODRIVER="dummy")),
                ("win32", win_exe, "--language", None),
            )
            for hname, exe, lang_flag, env in hosts:
                digests: dict[str, str] = {}
                for lang in ("en", "ar"):
                    with self.subTest(host=hname, lang=lang):
                        out_bmp = work / f"studio_audio_{hname}_{lang}.bmp"
                        cmd = [
                            str(exe),
                            str(pack),
                            "--resume",
                            str(save),
                            "--no-audio",
                            "--render-check",
                            str(out_bmp),
                            "--audio-pack",
                            str(tmp_audio_dir),
                            lang_flag,
                            lang,
                        ]
                        proc = subprocess.run(
                            cmd,
                            cwd=str(REPO_ROOT),
                            env=env,
                            startupinfo=_win32_hidden_startupinfo(),
                            capture_output=True,
                            text=True,
                            encoding="utf-8",
                            errors="replace",
                            timeout=30,
                        )
                        self.assertEqual(
                            proc.returncode,
                            0,
                            f"{hname} Studio audio_pack dir ({lang}) failed:\n{proc.stdout}\n{proc.stderr}",
                        )
                        w, h, nbytes = offline.verify_bmp(out_bmp)
                        self.assertGreater(w, 0)
                        self.assertGreater(h, 0)
                        self.assertGreater(nbytes, 10_000)
                        digests[lang] = _sha256(out_bmp)
                with self.subTest(host=hname, check="en_distinct_from_ar"):
                    self.assertNotEqual(digests["en"], digests["ar"])

    def test_starter_kit_csvs_and_audio_slots_align_with_studio_tables(self) -> None:
        kit_dir = REPO_ROOT / "examples" / "classic_mod_kit"
        dub_csv = kit_dir / "arabic_dub_template.csv"
        rev_csv = kit_dir / "arabic_moves_and_ui_review.csv"
        audio_manifest_path = kit_dir / "audio_pack" / "audio_manifest.json"

        self.assertTrue(dub_csv.read_bytes().startswith(b"\xef\xbb\xbf"), "arabic_dub_template.csv must be UTF-8-BOM")
        self.assertTrue(rev_csv.read_bytes().startswith(b"\xef\xbb\xbf"), "arabic_moves_and_ui_review.csv must be UTF-8-BOM")

        with dub_csv.open("r", encoding="utf-8-sig", newline="") as fh:
            dub_rows = list(csv.DictReader(fh))
        self.assertEqual(len(dub_rows), 63, f"Expected 63 actor rows in {dub_csv}")

        dub_by_id: dict[int, dict[str, str]] = {}
        for row in dub_rows:
            tid_raw = str(row.get("type_id", "")).strip()
            self.assertTrue(tid_raw.isdigit(), f"Non-numeric type_id: {tid_raw!r}")
            tid = int(tid_raw)
            self.assertNotIn(tid, dub_by_id, f"Duplicate type_id in arabic_dub_template.csv: {tid}")
            self.assertTrue(str(row.get("english", "")).strip(), f"Empty english on type_id={tid}")
            self.assertTrue(str(row.get("japanese", "")).strip(), f"Empty japanese on type_id={tid}")
            self.assertTrue(str(row.get("current_arabic_default", "")).strip(), f"Empty Arabic default on type_id={tid}")
            dub_by_id[tid] = row

        self.assertEqual(sorted(dub_by_id.keys()), list(range(1, 64)))
        for actor in studio.CLASSIC_DEFAULT_DUB_ACTORS:
            aid = int(actor["actor_id"])
            self.assertIn(aid, dub_by_id, f"Missing Studio actor_id={aid} in arabic_dub_template.csv")
            self.assertEqual(dub_by_id[aid]["english"].strip(), actor["en"])
            self.assertEqual(dub_by_id[aid]["japanese"].strip(), actor["ja"])

        rev_rows = studio.load_arabic_moves_and_ui_review_csv(rev_csv)
        rev_ids: list[str] = []
        for row in rev_rows:
            rid = str(row.get("id", "")).strip()
            self.assertTrue(rid, f"Empty id in arabic_moves_and_ui_review.csv: {row}")
            self.assertNotIn(rid, rev_ids, f"Duplicate id in arabic_moves_and_ui_review.csv: {rid}")
            self.assertTrue(str(row.get("english", "")).strip(), f"Empty english on {rid}")
            self.assertTrue(str(row.get("japanese", "")).strip(), f"Empty japanese on {rid}")
            self.assertTrue(str(row.get("current_arabic_draft", "")).strip(), f"Empty Arabic draft on {rid}")
            rev_ids.append(rid)

        spec_move_ids = set(studio.CLASSIC_REVIEW_MOVE_SPECS.keys())
        csv_move_ids = {rid for rid in rev_ids if rid.startswith("move_")}
        self.assertEqual(csv_move_ids, spec_move_ids, "Starter review move_* IDs diverged from CLASSIC_REVIEW_MOVE_SPECS")

        slot_ids = [slot["cue_id"] for slot in studio.CLASSIC_AUDIO_PACK_SLOTS]
        self.assertEqual(len(slot_ids), len(set(slot_ids)), "Duplicate cue_id in CLASSIC_AUDIO_PACK_SLOTS")
        manifest = json.loads(audio_manifest_path.read_text(encoding="utf-8"))
        for cue_id in manifest.get("track_overrides", {}):
            self.assertIn(cue_id, slot_ids, f"Unknown audio_manifest cue_id not in CLASSIC_AUDIO_PACK_SLOTS: {cue_id}")


def main(argv: list[str] | None = None) -> int:
    global BUILD_DIR
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--build-dir",
        type=Path,
        default=BUILD_DIR,
        help="Path to compiled Classic build directory",
    )
    args, remaining = parser.parse_known_args(argv)
    BUILD_DIR = args.build_dir.resolve()
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(RepoDocsAndAudioIntegrityTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
