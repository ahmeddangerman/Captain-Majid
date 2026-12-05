#!/usr/bin/env python3
"""Unit tests & schema/BOM/roundtrip verifier for Arabic review CSVs (stdlib + Creator Studio)."""

from __future__ import annotations

import argparse
import csv
import io
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest

TOOLS_DIR = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_DIR.parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import classic_creator_studio as studio  # noqa: E402

ARABIC_RE = re.compile(r"[\u0600-\u06FF\u0750-\u077F\u08A0-\u08FF\uFB50-\uFDFF\uFE70-\uFEFF]")
JAPANESE_RE = re.compile(r"[\u3040-\u309F\u30A0-\u30FF\u4E00-\u9FFF\uFF00-\uFFEF]")
UTF8_BOM = b"\xef\xbb\xbf"

DUB_TEMPLATE_COLUMNS = [
    "type_id",
    "role_hint",
    "english",
    "japanese",
    "current_arabic_default",
    "human_arabic_dub",
    "notes",
]

MOVES_UI_REVIEW_COLUMNS = [
    "id",
    "category",
    "english",
    "japanese",
    "current_arabic_draft",
    "human_approved_arabic_dub",
    "notes",
]

KIT_DIR = REPO_ROOT / "examples" / "classic_mod_kit"
DUB_TEMPLATE_PATH = KIT_DIR / "arabic_dub_template.csv"
MOVES_UI_REVIEW_PATH = KIT_DIR / "arabic_moves_and_ui_review.csv"

STRICT_MODE = os.environ.get("STRICT_ARABIC_REVIEW_CSVS", "") == "1"


def _read_utf8_bom_csv(path: Path) -> tuple[list[str], list[dict[str, str]]]:
    raw = path.read_bytes()
    if not raw.startswith(UTF8_BOM):
        raise ValueError(f"{path.name}: missing UTF-8 BOM (expected EF BB BF prefix for Excel/Sheets)")
    try:
        text = raw.decode("utf-8-sig", errors="strict")
    except UnicodeDecodeError as exc:
        raise ValueError(f"{path.name}: invalid UTF-8 encoding: {exc}") from exc
    if "\ufffd" in text:
        raise ValueError(f"{path.name}: contains U+FFFD replacement character")
    reader = csv.DictReader(io.StringIO(text))
    if not reader.fieldnames:
        raise ValueError(f"{path.name}: missing CSV header row")
    fieldnames = [col.strip() for col in reader.fieldnames]
    rows: list[dict[str, str]] = []
    for raw_row in reader:
        if None in raw_row:
            raise ValueError(f"{path.name}: row has extra unmapped columns: {raw_row[None]!r}")
        cleaned = {k.strip(): (v or "") for k, v in raw_row.items() if k is not None}
        if not any(val.strip() for val in cleaned.values()):
            continue
        rows.append(cleaned)
    return fieldnames, rows


def validate_arabic_dub_template_csv(path: Path) -> list[dict[str, str]]:
    """Validate UTF-8-BOM, schema, non-empty EN/JA/AR defaults, and IDs for arabic_dub_template.csv."""
    fieldnames, rows = _read_utf8_bom_csv(path)
    if fieldnames != DUB_TEMPLATE_COLUMNS:
        raise ValueError(
            f"{path.name}: unexpected columns {fieldnames!r}; expected {DUB_TEMPLATE_COLUMNS!r}"
        )
    if not rows:
        raise ValueError(f"{path.name}: CSV has no data rows")

    seen_ids: set[int] = set()
    for idx, row in enumerate(rows, 2):
        tid_raw = row["type_id"].strip()
        if not tid_raw.isdigit():
            raise ValueError(f"{path.name}:{idx}: invalid type_id {tid_raw!r}")
        tid = int(tid_raw)
        if not (1 <= tid <= studio.MAX_CLASSIC_TYPE_ID):
            raise ValueError(f"{path.name}:{idx}: type_id {tid} outside 1..{studio.MAX_CLASSIC_TYPE_ID}")
        if tid in seen_ids:
            raise ValueError(f"{path.name}:{idx}: duplicate type_id {tid}")
        seen_ids.add(tid)

        for col in ("role_hint", "english", "japanese", "current_arabic_default"):
            if not row[col].strip():
                raise ValueError(f"{path.name}:{idx} (type_id={tid}): empty required column {col!r}")
        if not JAPANESE_RE.search(row["japanese"]):
            raise ValueError(
                f"{path.name}:{idx} (type_id={tid}): japanese column lacks Japanese script ({row['japanese']!r})"
            )
        if not ARABIC_RE.search(row["current_arabic_default"]):
            raise ValueError(
                f"{path.name}:{idx} (type_id={tid}): current_arabic_default lacks Arabic script ({row['current_arabic_default']!r})"
            )
        human_dub = row["human_arabic_dub"].strip()
        if human_dub and not ARABIC_RE.search(human_dub):
            raise ValueError(
                f"{path.name}:{idx} (type_id={tid}): non-empty human_arabic_dub lacks Arabic script ({human_dub!r})"
            )
    return rows


def validate_arabic_moves_and_ui_review_csv(path: Path) -> list[dict[str, str]]:
    """Validate UTF-8-BOM, schema, non-empty EN/JA/AR draft cells, and unique IDs."""
    fieldnames, rows = _read_utf8_bom_csv(path)
    if fieldnames != MOVES_UI_REVIEW_COLUMNS:
        raise ValueError(
            f"{path.name}: unexpected columns {fieldnames!r}; expected {MOVES_UI_REVIEW_COLUMNS!r}"
        )
    if not rows:
        raise ValueError(f"{path.name}: CSV has no data rows")

    seen_ids: set[str] = set()
    technical_ascii = {"4:3", "16:9", "1x", "2x", "4x"}
    for idx, row in enumerate(rows, 2):
        rid = row["id"].strip()
        if not rid:
            raise ValueError(f"{path.name}:{idx}: empty 'id'")
        if rid in seen_ids:
            raise ValueError(f"{path.name}:{idx}: duplicate id {rid!r}")
        seen_ids.add(rid)

        for col in ("category", "english", "japanese", "current_arabic_draft"):
            if not row[col].strip():
                raise ValueError(f"{path.name}:{idx} (id={rid}): empty required column {col!r}")
        if row["english"].strip() not in technical_ascii:
            if not JAPANESE_RE.search(row["japanese"]):
                raise ValueError(
                    f"{path.name}:{idx} (id={rid}): japanese column lacks Japanese script ({row['japanese']!r})"
                )
            if not ARABIC_RE.search(row["current_arabic_draft"]):
                raise ValueError(
                    f"{path.name}:{idx} (id={rid}): current_arabic_draft lacks Arabic script ({row['current_arabic_draft']!r})"
                )
        human_dub = row["human_approved_arabic_dub"].strip()
        if human_dub and row["english"].strip() not in technical_ascii and not ARABIC_RE.search(human_dub):
            raise ValueError(
                f"{path.name}:{idx} (id={rid}): non-empty human_approved_arabic_dub lacks Arabic script ({human_dub!r})"
            )
    return rows


class ArabicReviewCsvHarnessTests(unittest.TestCase):
    def _write_csv(self, path: Path, columns: list[str], rows: list[list[str]], *, bom: bool = True) -> None:
        buf = io.StringIO()
        writer = csv.writer(buf, lineterminator="\n")
        writer.writerow(columns)
        writer.writerows(rows)
        payload = buf.getvalue().encode("utf-8")
        path.write_bytes((UTF8_BOM + payload) if bom else payload)

    def test_synthetic_dub_template_validates_and_rejects_corruption(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_dub_csv_test_") as tmp:
            tmp_dir = Path(tmp)
            valid_csv = tmp_dir / "arabic_dub_template.csv"
            self._write_csv(
                valid_csv,
                DUB_TEMPLATE_COLUMNS,
                [
                    ["1", "Main Captain / FW", "Tsubasa Oozora", "大空翼", "تسوباسا أوزورا", "", "keep transliterated default"],
                    ["2", "Playmaker / MF", "Taro Misaki", "岬太郎", "تارو ميساكي", "ياسين", "human override sample"],
                ],
            )
            rows = validate_arabic_dub_template_csv(valid_csv)
            self.assertEqual(len(rows), 2)

            # Reject missing BOM
            no_bom = tmp_dir / "no_bom.csv"
            self._write_csv(
                no_bom,
                DUB_TEMPLATE_COLUMNS,
                [["1", "FW", "Tsubasa", "大空翼", "تسوباسا", "", ""]],
                bom=False,
            )
            with self.assertRaisesRegex(ValueError, "missing UTF-8 BOM"):
                validate_arabic_dub_template_csv(no_bom)

            # Reject empty Arabic default
            empty_ar = tmp_dir / "empty_ar.csv"
            self._write_csv(
                empty_ar,
                DUB_TEMPLATE_COLUMNS,
                [["1", "FW", "Tsubasa", "大空翼", "", "", ""]],
            )
            with self.assertRaisesRegex(ValueError, "empty required column 'current_arabic_default'"):
                validate_arabic_dub_template_csv(empty_ar)

            # Reject U+FFFD replacement char
            corrupt = tmp_dir / "corrupt.csv"
            self._write_csv(
                corrupt,
                DUB_TEMPLATE_COLUMNS,
                [["1", "FW", "Tsubasa", "大空翼", "تسوباسا \ufffd", "", ""]],
            )
            with self.assertRaisesRegex(ValueError, "U\\+FFFD"):
                validate_arabic_dub_template_csv(corrupt)

    def test_synthetic_moves_and_ui_review_validates_and_rejects_corruption(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_moves_csv_test_") as tmp:
            tmp_dir = Path(tmp)
            valid_csv = tmp_dir / "arabic_moves_and_ui_review.csv"
            self._write_csv(
                valid_csv,
                MOVES_UI_REVIEW_COLUMNS,
                [
                    ["shot_drive", "special_move", "Drive Shot", "ドライブシュート", "الضربة الساحقة", "", "review dub vs literal"],
                    ["ui_kickoff", "ui_banner", "Kickoff", "キックオフ", "ضربة البداية", "", ""],
                ],
            )
            rows = validate_arabic_moves_and_ui_review_csv(valid_csv)
            self.assertEqual(len(rows), 2)

            # Reject duplicate ID
            dup_csv = tmp_dir / "dup.csv"
            self._write_csv(
                dup_csv,
                MOVES_UI_REVIEW_COLUMNS,
                [
                    ["shot_drive", "special_move", "Drive Shot", "ドライブシュート", "تسديدة", "", ""],
                    ["shot_drive", "special_move", "Tiger Shot", "タイガーショット", "ضربة النمر", "", ""],
                ],
            )
            with self.assertRaisesRegex(ValueError, "duplicate id"):
                validate_arabic_moves_and_ui_review_csv(dup_csv)

            # Reject non-Japanese in japanese column
            bad_ja = tmp_dir / "bad_ja.csv"
            self._write_csv(
                bad_ja,
                MOVES_UI_REVIEW_COLUMNS,
                [["shot_drive", "special_move", "Drive Shot", "Drive Shot", "تسديدة", "", ""]],
            )
            with self.assertRaisesRegex(ValueError, "lacks Japanese script"):
                validate_arabic_moves_and_ui_review_csv(bad_ja)

    def test_creator_studio_name_bank_csv_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory(prefix="captain_studio_csv_rt_") as tmp:
            csv_path = Path(tmp) / "name_bank.csv"
            defaults = studio.default_classic_dub_name_bank()
            csv_text = studio.export_name_bank_csv(defaults, csv_path)
            self.assertIn("actor_id,en,ar,ja", csv_text)
            reimported = studio.import_name_bank_csv(csv_path)
            self.assertEqual(len(reimported), len(defaults))
            self.assertEqual(
                [(r["actor_id"], r["en"], r["ar"], r["ja"]) for r in reimported],
                [(r["actor_id"], r["en"], r["ar"], r["ja"]) for r in defaults],
            )

    def test_live_arabic_dub_template_csv_and_studio_roundtrip(self) -> None:
        if not DUB_TEMPLATE_PATH.is_file():
            if STRICT_MODE:
                self.fail(f"--strict enabled and missing {DUB_TEMPLATE_PATH}")
            self.skipTest(f"Waiting for Block 31 artifact: {DUB_TEMPLATE_PATH}")

        rows = validate_arabic_dub_template_csv(DUB_TEMPLATE_PATH)
        type_ids = {int(r["type_id"]) for r in rows}
        self.assertTrue(
            {1, 2, 3, 4, 32}.issubset(type_ids),
            "arabic_dub_template.csv must cover core Classic actors including type_id 1..4 and 32",
        )

        # Creator Studio import_name_bank_csv must read arabic_dub_template.csv cleanly
        imported = studio.import_name_bank_csv(DUB_TEMPLATE_PATH)
        report = studio.validate_name_bank_entries(imported)
        self.assertTrue(report["ok"], report["summary"])
        self.assertEqual(len(imported), len(rows))

        # Verify human_arabic_dub preference + fallback to current_arabic_default
        by_id = {entry["actor_id"]: entry for entry in imported}
        for row in rows:
            tid = int(row["type_id"])
            expected_ar = row["human_arabic_dub"].strip() or row["current_arabic_default"].strip()
            self.assertEqual(by_id[tid]["ar"], expected_ar)
            self.assertEqual(by_id[tid]["en"], row["english"].strip())
            self.assertEqual(by_id[tid]["ja"], row["japanese"].strip())

        # Roundtrip through export_name_bank_csv -> import_name_bank_csv
        with tempfile.TemporaryDirectory(prefix="captain_live_dub_rt_") as tmp:
            roundtrip_csv = Path(tmp) / "exported.csv"
            studio.export_name_bank_csv(imported, roundtrip_csv)
            reloaded = studio.import_name_bank_csv(roundtrip_csv)
            self.assertEqual(
                [(r["actor_id"], r["en"], r["ar"], r["ja"]) for r in reloaded],
                [(r["actor_id"], r["en"], r["ar"], r["ja"]) for r in imported],
            )

    def test_live_arabic_moves_and_ui_review_csv(self) -> None:
        if not MOVES_UI_REVIEW_PATH.is_file():
            if STRICT_MODE:
                self.fail(f"--strict enabled and missing {MOVES_UI_REVIEW_PATH}")
            self.skipTest(f"Waiting for Block 31 artifact: {MOVES_UI_REVIEW_PATH}")

        rows = validate_arabic_moves_and_ui_review_csv(MOVES_UI_REVIEW_PATH)
        categories = {r["category"].strip() for r in rows}
        self.assertGreaterEqual(len(rows), 10)
        self.assertTrue(
            any("move" in cat.lower() or "shot" in cat.lower() for cat in categories),
            f"Expected special move/shot category in {categories!r}",
        )


def main(argv: list[str] | None = None) -> int:
    global STRICT_MODE
    parser = argparse.ArgumentParser(description=__doc__, add_help=True)
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Fail if examples/classic_mod_kit/arabic_*.csv files do not exist yet",
    )
    args, remaining = parser.parse_known_args(argv)
    if args.strict:
        STRICT_MODE = True
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(ArabicReviewCsvHarnessTests)
    runner = unittest.TextTestRunner(verbosity=2)
    result = runner.run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
