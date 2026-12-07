#!/usr/bin/env python3
"""Offline unit tests for tools/create_classic_mod_kit.py (stdlib only)."""

from __future__ import annotations

import contextlib
import csv
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import wave

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools import audit_mod_kit_readiness as readiness_audit
from tools import classic_mod_validator as validator
from tools import create_classic_mod_kit as scaffolder
from tools import resolve_hd2d_look_bridge as look_bridge


def _snapshot_tree(root: Path) -> dict[str, bytes]:
    out: dict[str, bytes] = {}
    for dirpath, _dirnames, filenames in os.walk(root):
        dp = Path(dirpath)
        for name in sorted(filenames):
            p = dp / name
            out[p.relative_to(root).as_posix()] = p.read_bytes()
    return out


def _assert_ready_both_gates(tc: unittest.TestCase, pack_dir: Path) -> tuple[dict, dict]:
    val_report = validator.validate_pack(pack_dir)
    tc.assertTrue(val_report["valid"], f"validator failed: {val_report['errors']}")
    tc.assertEqual(val_report["errors"], [])

    aud_report = readiness_audit.audit_mod_kit(pack_dir, run_release_gate=True)
    tc.assertTrue(aud_report["ready"], f"readiness failed: {aud_report['checks']}")
    tc.assertEqual(aud_report["summary"]["fail"], 0)
    tc.assertEqual(aud_report["summary"]["warn"], 0)
    return val_report, aud_report


class CreateClassicModKitTests(unittest.TestCase):
    def test_classic_profile_default_ready(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-classic-") as tmp:
            dest = Path(tmp) / "my_classic_mod"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = scaffolder.main([
                    "--output-dir", str(dest),
                    "--pack-id", "test.classic.starter",
                    "--profile", "classic",
                    "--verify",
                    "--json",
                ])
            self.assertEqual(rc, 0, buf.getvalue())
            payload = json.loads(buf.getvalue())
            self.assertTrue(payload["verified"])
            self.assertTrue(payload["ready"])
            self.assertEqual(payload["profile"], "classic")
            self.assertIsNone(payload["hd2d_preset"])
            self.assertFalse((dest / "hd2d_look_bundle.json").exists())
            self.assertFalse((dest / "grade_template.cdl").exists())
            self.assertFalse((dest / "audio_pack").exists())

            val_rep, aud_rep = _assert_ready_both_gates(self, dest)
            self.assertEqual(val_rep["sha256"], payload["validator"]["sha256"])
            self.assertEqual(aud_rep["pack_id"], "test.classic.starter")

            story = json.loads((dest / "story_pack.json").read_text(encoding="utf-8"))
            for scene in story["scenes"]:
                cue = scene.get("default_bgm_cue")
                self.assertIn(cue, scaffolder.VERIFIED_AUDIO_CUE_IDS)

            with (dest / "dub_lines.csv").open("r", encoding="utf-8", newline="") as fh:
                rows = list(csv.DictReader(fh))
            self.assertGreaterEqual(len(rows), 2)
            for row in rows:
                self.assertIn(row["cue_id"], scaffolder.VERIFIED_AUDIO_CUE_IDS)

            # Verify zero forbidden/ROM/cmj* files emitted.
            for rel in _snapshot_tree(dest):
                self.assertFalse(validator.forbidden_extension(rel), rel)
                self.assertNotIn(".cmj", rel.lower())

    def test_classic_with_explicit_hd2d_preset_and_starter_audio(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-cl-hd2d-") as tmp:
            dest = Path(tmp) / "classic_hd2d_audio"
            with contextlib.redirect_stdout(io.StringIO()):
                rc = scaffolder.main([
                    "--output-dir", str(dest),
                    "--pack-id", "test.classic.hd2d",
                    "--profile", "classic",
                    "--hd2d-preset", "tsubasa_hd2d_noon",
                    "--include-starter-audio",
                    "--verify",
                ])
            self.assertEqual(rc, 0)
            _val_rep, aud_rep = _assert_ready_both_gates(self, dest)
            checks = {c["id"]: c for c in aud_rep["checks"]}
            self.assertEqual(checks["audio_pack"]["status"], "pass")
            self.assertEqual(checks["audio_pack"]["stats"]["cues"], 2)
            self.assertEqual(checks["hd2d_look_bundle"]["status"], "pass")
            self.assertTrue((dest / "grade_template.cdl").is_file())

            audio_manifest = json.loads((dest / "audio_pack" / "audio_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(audio_manifest["format_version"], 1)
            for cue, spec in audio_manifest["track_overrides"].items():
                self.assertIn(cue, scaffolder.VERIFIED_AUDIO_CUE_IDS)
                wav_path = dest / "audio_pack" / spec["path"]
                self.assertTrue(wav_path.is_file())
                with wave.open(str(wav_path), "rb") as wf:
                    self.assertEqual(wf.getnchannels(), 1)
                    self.assertEqual(wf.getsampwidth(), 2)
                    self.assertEqual(wf.getframerate(), 22050)
                    self.assertGreater(wf.getnframes(), 0)

    def test_rebirth_profile_default_and_cdl_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-rebirth-") as tmp:
            dest = Path(tmp) / "my_rebirth_mod"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = scaffolder.main([
                    "--output-dir", str(dest),
                    "--pack-id", "test.rebirth.showcase",
                    "--title-en", "Night Stadium Mod",
                    "--title-ar", "تعديل ملعب الأضواء",
                    "--title-ja", "ナイターモッド",
                    "--profile", "rebirth",
                    "--include-starter-audio",
                    "--verify",
                    "--json",
                ])
            self.assertEqual(rc, 0, buf.getvalue())
            payload = json.loads(buf.getvalue())
            self.assertEqual(payload["hd2d_preset"], scaffolder.DEFAULT_REBIRTH_HD2D_PRESET)
            _val_rep, aud_rep = _assert_ready_both_gates(self, dest)
            checks = {c["id"]: c for c in aud_rep["checks"]}
            self.assertEqual(checks["hd2d_look_bundle"]["status"], "pass")
            self.assertEqual(checks["shader"]["status"], "pass")
            self.assertEqual(checks["shader"]["stats"]["presets"], 2)

            manifest = json.loads((dest / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["title"]["en"], "Night Stadium Mod")
            self.assertEqual(manifest["title"]["ar"], "تعديل ملعب الأضواء")
            self.assertEqual(manifest["title"]["ja"], "ナイターモッド")

            bundle_doc = json.loads((dest / "hd2d_look_bundle.json").read_text(encoding="utf-8"))
            bundle_res = look_bridge.validate_look_bundle(bundle_doc["hd2d_look_bundle"])
            self.assertTrue(bundle_res["valid"])
            self.assertEqual(bundle_res["matches_preset"], scaffolder.DEFAULT_REBIRTH_HD2D_PRESET)

            cdl_text = (dest / "grade_template.cdl").read_text(encoding="utf-8")
            cdl = look_bridge.parse_cdl_xml(cdl_text)
            roundtrip = look_bridge.resolve_to_bundle(
                cdl, {}, name=scaffolder.DEFAULT_REBIRTH_HD2D_PRESET,
                base_preset=scaffolder.DEFAULT_REBIRTH_HD2D_PRESET, strict=True
            )
            self.assertEqual(
                roundtrip["bundle"]["color_grade"],
                bundle_doc["hd2d_look_bundle"]["color_grade"],
            )

    def test_determinism_across_runs(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-det-") as tmp:
            dir_a = Path(tmp) / "a"
            dir_b = Path(tmp) / "b"
            for target in (dir_a, dir_b):
                with contextlib.redirect_stdout(io.StringIO()):
                    rc = scaffolder.main([
                        "--output-dir", str(target),
                        "--pack-id", "test.deterministic.kit",
                        "--profile", "rebirth",
                        "--hd2d-preset", "tsubasa_hd2d_rain_derby",
                        "--include-starter-audio",
                        "--verify",
                    ])
                self.assertEqual(rc, 0)

            snap_a = _snapshot_tree(dir_a)
            snap_b = _snapshot_tree(dir_b)
            self.assertEqual(set(snap_a.keys()), set(snap_b.keys()))
            for rel in snap_a:
                self.assertEqual(
                    hashlib.sha256(snap_a[rel]).hexdigest(),
                    hashlib.sha256(snap_b[rel]).hexdigest(),
                    f"Non-deterministic file content for {rel}",
                )
            self.assertEqual(
                validator.validate_pack(dir_a)["sha256"],
                validator.validate_pack(dir_b)["sha256"],
            )

    def test_overwrite_safety_and_force(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-force-") as tmp:
            root = Path(tmp)

            # Empty existing dir is allowed without --force.
            empty_dir = root / "empty_dir"
            empty_dir.mkdir()
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(scaffolder.main(["--output-dir", str(empty_dir)]), 0)
            self.assertTrue((empty_dir / "manifest.json").is_file())

            # Non-empty dir without --force must fail and leave existing file intact.
            non_empty = root / "non_empty"
            non_empty.mkdir()
            marker = non_empty / "keep.txt"
            marker.write_text("original", encoding="utf-8")
            err_buf = io.StringIO()
            with contextlib.redirect_stderr(err_buf):
                rc = scaffolder.main(["--output-dir", str(non_empty)])
            self.assertEqual(rc, 2)
            self.assertEqual(marker.read_text(encoding="utf-8"), "original")
            self.assertFalse((non_empty / "manifest.json").exists())

            # With --force, scaffolding succeeds.
            with contextlib.redirect_stdout(io.StringIO()):
                rc = scaffolder.main(["--output-dir", str(non_empty), "--force"])
            self.assertEqual(rc, 0)
            self.assertTrue((non_empty / "manifest.json").is_file())

            # Existing regular file is always rejected even with --force.
            reg_file = root / "file_target.txt"
            reg_file.write_text("not a dir", encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                rc = scaffolder.main(["--output-dir", str(reg_file), "--force"])
            self.assertEqual(rc, 2)

            # If a forbidden file sits in a --force dir, --verify must fail nonzero (exit 1).
            dirty = root / "dirty_force"
            dirty.mkdir()
            (dirty / "leak.nes").write_bytes(b"NES\x1a\x00\x00")
            with contextlib.redirect_stdout(io.StringIO()):
                rc = scaffolder.main(["--output-dir", str(dirty), "--force", "--verify", "--json"])
            self.assertEqual(rc, 1)

    def test_symlink_and_reparse_rejection(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-link-") as tmp:
            root = Path(tmp)
            real_target = root / "real_target"
            real_target.mkdir()
            link_path = root / "link_out"

            created_real_link = False
            try:
                os.symlink(real_target, link_path, target_is_directory=True)
                created_real_link = True
            except OSError:
                if os.name == "nt":
                    proc = subprocess.run(
                        ["cmd", "/c", "mklink", "/J", str(link_path), str(real_target)],
                        capture_output=True,
                        text=True,
                    )
                    created_real_link = proc.returncode == 0 and os.path.lexists(link_path)

            if created_real_link:
                with contextlib.redirect_stderr(io.StringIO()):
                    rc = scaffolder.main(["--output-dir", str(link_path), "--force"])
                self.assertEqual(rc, 2)
                self.assertEqual(list(real_target.iterdir()), [])
                # Also reject creating a subdirectory under a link parent.
                with contextlib.redirect_stderr(io.StringIO()):
                    rc = scaffolder.main(["--output-dir", str(link_path / "child"), "--force"])
                self.assertEqual(rc, 2)
            else:
                # Fallback if OS policy forbids creating symlinks/junctions in temp.
                with mock.patch.object(validator, "is_link", side_effect=lambda p: Path(p) == real_target):
                    with contextlib.redirect_stderr(io.StringIO()):
                        rc = scaffolder.main(["--output-dir", str(real_target), "--force"])
                    self.assertEqual(rc, 2)

    def test_invalid_inputs_and_forbidden_trees_rejected(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ct2-scaff-bad-") as tmp:
            root = Path(tmp)

            bad_pack_ids = ("", ".", "..", "bad/id", "bad id", "pack.nes", "pack.cmjpack", "CON")
            for bad_id in bad_pack_ids:
                with self.subTest(pack_id=bad_id):
                    with contextlib.redirect_stderr(io.StringIO()):
                        rc = scaffolder.main([
                            "--output-dir", str(root / "ok_dir"),
                            "--pack-id", bad_id,
                        ])
                    self.assertEqual(rc, 2)

            with contextlib.redirect_stderr(io.StringIO()):
                rc = scaffolder.main([
                    "--output-dir", str(root / "ok_dir"),
                    "--hd2d-preset", "nonexistent_preset",
                ])
            self.assertEqual(rc, 2)

            # Empty / bidi-override titles rejected.
            with contextlib.redirect_stderr(io.StringIO()):
                rc = scaffolder.main(["--output-dir", str(root / "ok_dir"), "--title-en", "   "])
            self.assertEqual(rc, 2)
            with contextlib.redirect_stderr(io.StringIO()):
                rc = scaffolder.main(["--output-dir", str(root / "ok_dir"), "--title-ar", "\u202eهدف"])
            self.assertEqual(rc, 2)

            # Private / forbidden tree paths rejected.
            forbidden_paths = (
                root / "Captain-Majid-analysis" / "mod",
                root / ".git" / "mod",
                root / "private" / "mod",
                root / ".venv" / "mod",
                root / "mod.nes",
                root / "mod.cmjpack",
                REPO_ROOT / "examples" / "classic_mod_kit",
                REPO_ROOT / "engine" / "new_mod",
            )
            for target in forbidden_paths:
                with self.subTest(target=str(target)):
                    with contextlib.redirect_stderr(io.StringIO()):
                        rc = scaffolder.main(["--output-dir", str(target), "--force"])
                    self.assertEqual(rc, 2)


if __name__ == "__main__":
    unittest.main()
