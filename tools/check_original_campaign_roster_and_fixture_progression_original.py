#!/usr/bin/env python3
"""Suite 83: Original campaign XP, 21-slot roster progression & fixture roster 6502 parity.

Verifies C++ engine implementations in:
  - engine/src/classic_original_campaign_progression.cpp
  - engine/src/classic_original_roster_progression.cpp
  - engine/src/classic_fixture_roster.cpp
  - engine/src/classic_level_progression.cpp
  - engine/src/classic_progression_content.cpp
against controlled Japanese NES 6502 ROM executions via `--campaign-roster-fixture-batch`:
  1. [1/4] `classic_original_campaign_progression`: `award_classic_original_campaign_experience`
     (`01:$A012/$AF79` win, `01:$A015/$AF8A` loss `>> 2`, `$AF9E` 11-word unsigned
     saturation across all 34 stages `0..33`) and `remap_classic_original_campaign_experience`
     (`01:$A018/$B050` stage 6/12/16 remaps, duplicate sources, word 10 preservation,
     no-ops on other stages) + atomic rejections.
  2. [2/4] `classic_original_roster_progression`: `apply_classic_original_roster_levels`
     (`01:$A580/$A611/$B013/$B023/$B02E` across campaigns 0..2, `<16` vs `>=16`
     reserve gating, reward-nibble mask, byte-wrap mapping, level decreases,
     duplicate `changed_types`, and `$0468` alias knownness incl. 0) + rejections.
  3. [3/4] `classic_fixture_roster`: `setup_classic_original_fixture_roster`
     (`02:$A855` home seeds + `28:$8B22` away record + `game_mode` 5 vs keeper 38),
     `apply_classic_original_fixture_levels` (`01:$A580/$A611` on NEW campaign),
     and `restore_classic_original_fixture_stamina` (`28:$CE08` / `28:$8000`
     home `10..0` + campaign 2 reserves `31..22` + `30:$DB81` Misugi raw32 `$044D`
     guard) + atomic rejections.
  4. [4/4] 5 C++ unit suites (`classic-original-campaign-progression-tests`,
     `classic-original-roster-progression-tests`, `classic-fixture-roster-tests`,
     `classic-level-progression-tests`, `classic-progression-content-tests`).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import random
import subprocess
import sys
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple

ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

SUITE_NUMBER = 83
SUITE_NAME = "original_campaign_roster_and_fixture_progression"
CPP_SUITES = (
    "classic-original-campaign-progression-tests",
    "classic-original-roster-progression-tests",
    "classic-fixture-roster-tests",
    "classic-level-progression-tests",
    "classic-progression-content-tests",
)
EXPECTED_PAYLOAD_SHA256 = "e36f43f90501bad2cb43407922bd2ed686a8a9bd5e2be6bc1e7e4b94f02933bd"
PACK_NAME = "field-ai-pipe-20261204.cmjpack"
ROM_NAME = "Japanese-base-md5-77012436.nes"


def _exe_name(stem: str) -> str:
    return f"{stem}.exe" if os.name == "nt" else stem


def resolve_default_build_dir(repo_root: pathlib.Path) -> pathlib.Path:
    env_dir = os.environ.get("CAPTAIN_BUILD_DIR")
    if env_dir:
        return pathlib.Path(env_dir)
    cands: List[pathlib.Path] = [
        repo_root / "build" / "worktree-msvc",
        repo_root / "build" / "w",
        repo_root / "build" / "task013-msvc-final",
        repo_root / "build" / "msvc-work",
        repo_root / "build" / "Release",
        repo_root / "build",
    ]
    if os.name == "nt":
        cands.append(pathlib.Path(r"F:\Captain Tsubasa\build\task013-msvc-final"))
    for cand in cands:
        if (cand / _exe_name("captain-phase-session")).is_file():
            return cand
    return repo_root / "build"


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    names = (f"{stem}.exe", stem) if os.name == "nt" else (stem, f"{stem}.exe")
    for d in (build_dir, build_dir / "Release", build_dir / "Debug"):
        for n in names:
            p = d / n
            if p.is_file():
                return p
    raise FileNotFoundError(f"Missing binary {stem} under {build_dir}")


def _load_rom_prg(rom_path: pathlib.Path) -> bytes:
    raw = rom_path.read_bytes()
    if len(raw) != 393232 or raw[:4] != b"NES\x1a" or hashlib.sha256(raw[16:]).hexdigest() != EXPECTED_PAYLOAD_SHA256:
        raise RuntimeError(f"Unexpected NES payload identity at {rom_path}")
    return raw[16:262160]


def _import_py65_deps() -> Dict[str, Any]:
    from py65.devices.mpu6502 import MPU
    from tools.trace_field_script import ObservedCartridge

    return {"MPU": MPU, "ObservedCartridge": ObservedCartridge}


def _resolve_rom_and_pack(
    analysis_dir: Optional[pathlib.Path],
    rom_path: Optional[pathlib.Path],
    pack_path: Optional[pathlib.Path],
) -> Tuple[Optional[pathlib.Path], Optional[pathlib.Path]]:
    search_dirs: List[pathlib.Path] = []
    if analysis_dir is not None:
        search_dirs.append(analysis_dir)
    search_dirs.append(ROOT.parent / "Captain-Majid-analysis")
    if os.name == "nt":
        search_dirs.append(pathlib.Path(r"F:\Captain-Majid-analysis"))

    resolved_rom = rom_path
    if resolved_rom is None:
        for base in search_dirs:
            cand = base / ROM_NAME
            if cand.is_file():
                resolved_rom = cand
                break
    elif not resolved_rom.is_file():
        resolved_rom = None

    resolved_pack = pack_path
    if resolved_pack is None:
        for base in search_dirs:
            cand = base / PACK_NAME
            if cand.is_file():
                resolved_pack = cand
                break
    elif not resolved_pack.is_file():
        resolved_pack = None

    return resolved_rom, resolved_pack


def _run_batch(phase_exe: pathlib.Path, pack_path: pathlib.Path, requests: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
    payload = "\n".join(json.dumps(r) for r in requests) + "\n"
    proc = subprocess.run(
        [str(phase_exe), "--campaign-roster-fixture-batch", str(pack_path)],
        input=payload,
        capture_output=True,
        text=True,
        timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"captain-phase-session failed ({proc.returncode}): {proc.stderr}")
    lines = [line for line in proc.stdout.splitlines() if line.strip()]
    if len(lines) != len(requests):
        raise RuntimeError(f"Expected {len(requests)} JSONL lines, got {len(lines)}: {proc.stdout}")
    return [json.loads(line) for line in lines]


def _run_6502_sub(
    prg: bytes,
    deps: Dict[str, Any],
    *,
    bank6: int,
    bank7: int,
    entry: int,
    ram_init: Optional[Dict[int, int]] = None,
    a: int = 0,
    x: int = 0,
    y: int = 0,
    ignore_jsrs: Sequence[int] = (),
    stop_pcs: Sequence[int] = (0x0200,),
    max_steps: int = 60000,
) -> Tuple[Any, Any]:
    MPU = deps["MPU"]
    ObservedCartridge = deps["ObservedCartridge"]
    ram = bytearray(2048)
    if ram_init:
        for addr, val in ram_init.items():
            ram[addr] = val & 0xFF
    ram[0x1FE], ram[0x1FF] = 0xFF, 0x01
    mem = ObservedCartridge(prg, bytes(ram), None, set())
    mem.registers[6:8] = [bank6, bank7]
    mem.ram[0x22:0x26] = bytes([0, 7, bank6, bank7])
    mem.select = 7
    cpu = MPU(memory=mem)
    cpu.pc, cpu.sp, cpu.p = entry, 0xFD, cpu.UNUSED
    cpu.a, cpu.x, cpu.y = a & 0xFF, x & 0xFF, y & 0xFF
    ignore_set = set(ignore_jsrs)
    stop_set = set(stop_pcs)
    for _ in range(max_steps):
        if cpu.pc in stop_set:
            return mem, cpu
        if cpu.pc in ignore_set:
            cpu.pc = (cpu.stPopWord() + 1) & 0xFFFF
            continue
        cpu.step()
    raise RuntimeError(f"6502 {bank7}:${entry:04X} exceeded {max_steps} steps at ${cpu.pc:04X}")


def _verify_campaign_progression_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[1/4] Verify award_classic_original_campaign_experience (01:$AF79/$AF8A/$AF9E)
    & remap_classic_original_campaign_experience (01:$B050)."""
    rng = random.Random(0x83AF79)
    reqs: List[Dict[str, Any]] = []
    wants: List[Dict[str, Any]] = []

    # 1a) Awards across all 34 stages x win/loss + saturation boundary
    award_cases = 0
    for stage in range(34):
        camp = 0 if stage < 6 else (1 if stage < 12 else 2)
        for loss in (0, 1):
            src = [rng.randrange(0, 65536) for _ in range(11)]
            if stage in (0, 16, 33):
                src[0] = 65530
                src[10] = 65535
            ram_init: Dict[int, int] = {0x2A: camp, 0x26: stage}
            for i, v in enumerate(src):
                ram_init[0x454 + 2 * i] = v & 0xFF
                ram_init[0x454 + 2 * i + 1] = v >> 8
            entry = 0xAF8A if loss else 0xAF79
            mem_a, _ = _run_6502_sub(prg, deps, bank6=0, bank7=1, entry=entry, ram_init=ram_init)
            dst = [int(mem_a[0x454 + 2 * i]) | (int(mem_a[0x454 + 2 * i + 1]) << 8) for i in range(11)]
            reqs.append({
                "version": "CMJCRFP1", "op": "award_campaign_xp",
                "campaign": camp, "opponent_stage": stage, "totals": src,
                "result": "loss" if loss else "win",
            })
            wants.append({"ok": True, "campaign": camp, "opponent_stage": stage, "totals": dst})
            award_cases += 1

    # 1b) Remaps across stage 6/12/16 + non-remap no-op stages (preserving word 10)
    remap_cases = 0
    for stage in (0, 5, 6, 7, 11, 12, 13, 15, 16, 17, 33):
        for _ in range(2):
            src = [rng.randrange(0, 65536) for _ in range(11)]
            ram_init = {0x26: stage}
            for i, v in enumerate(src):
                ram_init[0x454 + 2 * i] = v & 0xFF
                ram_init[0x454 + 2 * i + 1] = v >> 8
            mem_r, _ = _run_6502_sub(prg, deps, bank6=0, bank7=1, entry=0xB050, ram_init=ram_init)
            dst = [int(mem_r[0x454 + 2 * i]) | (int(mem_r[0x454 + 2 * i + 1]) << 8) for i in range(11)]
            reqs.append({
                "version": "CMJCRFP1", "op": "remap_campaign_xp",
                "totals": src, "new_stage": stage,
            })
            wants.append({"ok": True, "totals": dst})
            remap_cases += 1

    # 1c) Atomic negative rejections
    neg_reqs = [
        {"version": "CMJCRFP1", "op": "award_campaign_xp", "campaign": 0, "opponent_stage": 34, "totals": [0] * 11, "result": "win"},
        {"version": "CMJCRFP1", "op": "award_campaign_xp", "campaign": 0, "opponent_stage": 0, "totals": [0] * 11, "result": "draw"},
        {"version": "CMJCRFP1", "op": "remap_campaign_xp", "totals": [0] * 11, "new_stage": 6,
         "source_slots": [[0, 1, 2, 3, 4, 5, 6, 7, 8, 10], [0] * 10, [0] * 10]},
    ]

    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    for idx, (want, got) in enumerate(zip(wants, resps[:len(wants)])):
        if got != want:
            raise RuntimeError(f"campaign_progression case {idx} mismatch: ROM={want} vs C++={got}")
    for idx, nr in enumerate(resps[len(wants):]):
        if nr.get("ok"):
            raise RuntimeError(f"campaign_progression negative {idx} accepted: {nr}")

    return {"award_cases": award_cases, "remap_cases": remap_cases, "negative_rejections": len(neg_reqs)}


def _verify_roster_progression_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[2/4] Verify apply_classic_original_roster_levels vs 6502 01:$A580/$A611/$B02E."""
    rng = random.Random(0x83A611)
    configs: List[Tuple[int, int, Optional[int], List[List[int]]]] = []
    for camp in (0, 1, 2):
        for stage in (0, 5, 15, 16, 22, 33):
            for _ in range(3):
                alias_val = rng.choice((0, 1200, 6300, 65535))
                pl = [[rng.randrange(1, 35), rng.randrange(0, 128)] for _ in range(21)]
                configs.append((camp, stage, alias_val, pl))
    # Duplicate types & equality boundary
    configs.append((2, 16, 0, [[1, 0]] * 21))
    configs.append((0, 0, 5000, [[i % 10 + 1, 5] for i in range(21)]))

    reqs: List[Dict[str, Any]] = []
    wants: List[Dict[str, Any]] = []
    for camp, stage, alias_val, players in configs:
        totals = [rng.randrange(0, 65536) for _ in range(10)]
        ram_init: Dict[int, int] = {0x2A: camp, 0x26: stage}
        for i in range(10):
            w = 0x454 + 2 * i
            ram_init[w], ram_init[w + 1] = totals[i] & 0xFF, totals[i] >> 8
        assert alias_val is not None
        ram_init[0x468], ram_init[0x469] = alias_val & 0xFF, alias_val >> 8
        for idx, (pt, lv) in enumerate(players):
            if idx < 11:
                ram_init[0x300 + 12 * idx] = pt
                ram_init[0x300 + 12 * idx + 3] = lv
            else:
                ram_init[0x408 + 4 * (idx - 11)] = pt
                ram_init[0x408 + 4 * (idx - 11) + 3] = lv
        mem, _ = _run_6502_sub(
            prg, deps, bank6=0, bank7=1, entry=0xA580,
            ram_init=ram_init, ignore_jsrs=(0x98A0,), stop_pcs=(0x0200, 0xA59D),
        )
        out_levels = [int(mem[0x300 + 12 * i + 3]) for i in range(11)] + [
            int(mem[0x408 + 4 * j + 3]) for j in range(10)
        ]
        chg_cnt = int(mem[0xEC])
        changed = [int(mem[0x0656 + k]) for k in range(chg_cnt)]
        reqs.append({
            "version": "CMJCRFP1", "op": "apply_roster_levels",
            "players": players, "campaign": camp, "opponent_stage": stage,
            "totals": [*totals, alias_val], "actual_alias468": alias_val,
        })
        wants.append({"ok": True, "levels": out_levels, "changed_types": changed})

    # Rejection: campaign=3 and type=70
    neg_reqs = [
        {**reqs[0], "campaign": 3},
        {**reqs[0], "players": [[70, 0]] + reqs[0]["players"][1:]},
    ]
    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    for idx, (want, got) in enumerate(zip(wants, resps[:len(wants)])):
        if got != want:
            raise RuntimeError(f"roster_progression case {idx} mismatch: ROM={want} vs C++={got}")
    for idx, nr in enumerate(resps[len(wants):]):
        if nr.get("ok"):
            raise RuntimeError(f"roster_progression negative {idx} accepted: {nr}")

    return {"roster_cases": len(reqs), "negative_rejections": len(neg_reqs)}


def _verify_fixture_roster_6502(
    prg: bytes,
    deps: Dict[str, Any],
    phase_exe: pathlib.Path,
    pack_path: pathlib.Path,
) -> Dict[str, Any]:
    """[3/4] Verify setup/levels/stamina of classic_fixture_roster vs 6502 02:$A855, 28:$8B22, 01:$A580, 28:$8000, 30:$DB81."""
    rng = random.Random(0x83A855)
    camp_tbl = prg[2 * 8192 + (0xAA75 - 0xA000):2 * 8192 + (0xAA75 - 0xA000) + 34]

    def build_base_ram(stage: int, camp: int, misugi_44d: int = 0) -> bytearray:
        ram = bytearray(2048)
        ram[0x26], ram[0x2A], ram[0x2B] = stage, camp, stage + 3
        ram[0x2C], ram[0x2D], ram[0x2E], ram[0x2F] = 1, 0, 2, 0
        ram[0x446] = 0
        ram[0x44D] = misugi_44d
        for slot in range(22):
            at = 0x300 + 12 * slot
            ram[at] = 33 if slot == 0 else (34 if slot == 11 else ((slot % 10) + 1 if slot < 11 else 25))
            stam = rng.randrange(100, 900)
            ram[at + 1], ram[at + 2] = stam & 0xFF, stam >> 8
            ram[at + 3] = rng.randrange(0, 32)
        for idx in range(10):
            at = 0x408 + 4 * idx
            ram[at] = (idx % 10) + 1
            stam = rng.randrange(100, 900)
            ram[at + 1], ram[at + 2] = stam & 0xFF, stam >> 8
            ram[at + 3] = rng.randrange(0, 32)
        for i in range(10):
            xp = rng.randrange(0, 65000)
            w = 0x454 + 2 * i
            ram[w], ram[w + 1] = xp & 0xFF, xp >> 8
        return ram

    def read_roster_json(ram: Sequence[int], reserves: bool) -> Dict[str, Any]:
        roster = [
            [int(ram[0x300 + 12 * i]), int(ram[0x300 + 12 * i + 3]),
             int(ram[0x300 + 12 * i + 1]) | (int(ram[0x300 + 12 * i + 2]) << 8)]
            for i in range(22)
        ]
        res = None
        if reserves:
            res = [
                [int(ram[0x408 + 4 * j]), int(ram[0x408 + 4 * j + 3]),
                 int(ram[0x408 + 4 * j + 1]) | (int(ram[0x408 + 4 * j + 2]) << 8)]
                for j in range(10)
            ]
        return {
            "campaign": int(ram[0x2A]),
            "opponent_stage": int(ram[0x26]),
            "game_mode": int(ram[0x446]),
            "teams": [[int(ram[0x2C]), int(ram[0x2D])], [int(ram[0x2E]), int(ram[0x2F])]],
            "roster": roster,
            "reserves": res,
        }

    reqs: List[Dict[str, Any]] = []
    wants: List[Dict[str, Any]] = []

    # 3a) setup_classic_original_fixture_roster
    setup_count = 0
    for stage in (0, 1, 5, 6, 12, 16, 25, 33):
        camp = int(camp_tbl[stage])
        for e4_mode in (0, 1):
            for old_mode in (0, 5):
                ram = build_base_ram(stage, camp)
                ram[0x446] = old_mode
                e4_val = max(0, stage - 1) if e4_mode == 1 else stage
                ram[0xE4] = e4_val
                reserves_known = stage >= 16
                mem_h, _ = _run_6502_sub(
                    prg, deps, bank6=0, bank7=2, entry=0xA855,
                    ram_init={i: ram[i] for i in range(2048)},
                )
                after = bytearray(ram)
                for slot in range(11):
                    after[0x300 + 12 * slot] = mem_h[0x300 + 12 * slot]
                if reserves_known:
                    for idx in range(10):
                        after[0x408 + 4 * idx] = mem_h[0x408 + 4 * idx]
                after[0x2C] = mem_h[0x2C]
                after[0x2A] = camp
                mem_a, _ = _run_6502_sub(
                    prg, deps, bank6=28, bank7=29, entry=0x8B22,
                    ram_init={i: after[i] for i in range(2048)},
                )
                for slot in range(11, 22):
                    at = 0x300 + 12 * slot
                    after[at:at + 3] = [mem_a[at], mem_a[at + 1], mem_a[at + 2]]
                after[0x2E], after[0x2F] = mem_a[0x2E], mem_a[0x2F]
                if old_mode != 5:
                    after[0x446] = 2 if after[0x300 + 12 * 11] == 38 else 0
                reqs.append({
                    "version": "CMJCRFP1", "op": "setup_fixture_roster",
                    "ram_hex": bytes(ram).hex(), "reserves_known": reserves_known,
                    "actual_highestE4": e4_val,
                })
                wants.append({"ok": True, **read_roster_json(after, reserves_known), "changed_types": []})
                setup_count += 1

    # 3b) apply_classic_original_fixture_levels
    level_count = 0
    for stage in (0, 6, 12, 15, 16, 24, 33):
        camp = int(camp_tbl[stage])
        ram = build_base_ram(stage, camp)
        reserves_known = stage >= 16
        mem_l, _ = _run_6502_sub(
            prg, deps, bank6=0, bank7=1, entry=0xA580,
            ram_init={i: ram[i] for i in range(2048)},
            ignore_jsrs=(0x98A0,), stop_pcs=(0x0200, 0xA59D),
        )
        after = bytearray(ram)
        for slot in range(11):
            after[0x300 + 12 * slot + 3] = mem_l[0x300 + 12 * slot + 3]
        if reserves_known:
            for idx in range(10):
                after[0x408 + 4 * idx + 3] = mem_l[0x408 + 4 * idx + 3]
        chg_cnt = int(mem_l[0xEC])
        changed = [int(mem_l[0x0656 + k]) for k in range(chg_cnt)]
        reqs.append({
            "version": "CMJCRFP1", "op": "apply_fixture_levels",
            "ram_hex": bytes(ram).hex(), "reserves_known": reserves_known,
        })
        wants.append({"ok": True, **read_roster_json(after, reserves_known), "changed_types": changed})
        level_count += 1

    # 3c) restore_classic_original_fixture_stamina
    stamina_count = 0
    for stage, misugi_44d, has_misugi in (
        (0, 0, False), (8, 1, False), (12, 0, False),
        (16, 0, True), (16, 1, True), (33, 1, True),
    ):
        camp = int(camp_tbl[stage])
        ram = build_base_ram(stage, camp, misugi_44d=misugi_44d)
        reserves_known = stage >= 16
        if has_misugi:
            ram[0x300 + 12 * 5] = 32
            ram[0x408 + 4 * 9] = 32
        after = bytearray(ram)
        for slot in range(11):
            at = 0x300 + 12 * slot
            mem_s, _ = _run_6502_sub(
                prg, deps, bank6=28, bank7=29, entry=0x8000,
                ram_init={i: ram[i] for i in range(2048)}, a=slot, x=0,
            )
            st = int(mem_s[0x32]) | (int(mem_s[0x33]) << 8)
            if camp == 2 and ram[at] == 32 and misugi_44d != 0:
                st = 0
            after[at + 1], after[at + 2] = st & 0xFF, st >> 8
        if camp == 2:
            for idx in range(10):
                at = 0x408 + 4 * idx
                tmp_ram = bytearray(ram)
                tmp_ram[0x300 + 12 * 1:0x300 + 12 * 1 + 4] = ram[at:at + 4]
                mem_r, _ = _run_6502_sub(
                    prg, deps, bank6=28, bank7=29, entry=0x8000,
                    ram_init={i: tmp_ram[i] for i in range(2048)}, a=1, x=0,
                )
                st = int(mem_r[0x32]) | (int(mem_r[0x33]) << 8)
                if ram[at] == 32 and misugi_44d != 0:
                    st = 0
                after[at + 1], after[at + 2] = st & 0xFF, st >> 8
        reqs.append({
            "version": "CMJCRFP1", "op": "restore_fixture_stamina",
            "ram_hex": bytes(ram).hex(), "reserves_known": reserves_known,
            "observed44d": misugi_44d,
        })
        wants.append({"ok": True, **read_roster_json(after, reserves_known), "changed_types": []})
        stamina_count += 1

    # Negative rejections: missing E4, missing observed44d for consumed type 32, campaign mismatch
    ram_m32 = build_base_ram(0, 0)
    ram_m32[0x300 + 12 * 5] = 32
    ram_camp_bad = build_base_ram(6, 0)  # stage 6 expects campaign 1
    neg_reqs = [
        {"version": "CMJCRFP1", "op": "setup_fixture_roster", "ram_hex": bytes(ram_m32).hex(), "reserves_known": False},
        {"version": "CMJCRFP1", "op": "restore_fixture_stamina", "ram_hex": bytes(ram_m32).hex(), "reserves_known": False},
        {"version": "CMJCRFP1", "op": "apply_fixture_levels", "ram_hex": bytes(ram_camp_bad).hex(), "reserves_known": False},
    ]

    resps = _run_batch(phase_exe, pack_path, reqs + neg_reqs)
    for idx, (want, got) in enumerate(zip(wants, resps[:len(wants)])):
        if got != want:
            raise RuntimeError(f"fixture_roster case {idx} ({reqs[idx]['op']}) mismatch:\nROM={want}\nC++={got}")
    for idx, nr in enumerate(resps[len(wants):]):
        if nr.get("ok"):
            raise RuntimeError(f"fixture_roster negative {idx} accepted: {nr}")

    return {
        "setup_cases": setup_count,
        "level_cases": level_count,
        "stamina_cases": stamina_count,
        "negative_rejections": len(neg_reqs),
    }


def _run_cxx_suites(build_dir: pathlib.Path) -> List[str]:
    ran: List[str] = []
    for stem in CPP_SUITES:
        exe = resolve_binary(build_dir, stem)
        proc = subprocess.run([str(exe)], cwd=str(ROOT), capture_output=True, text=True, timeout=60)
        if proc.returncode != 0:
            raise RuntimeError(f"{exe.name} failed ({proc.returncode}): {proc.stdout}\n{proc.stderr}")
        ran.append(exe.name)
    return ran


def run_suite(
    *,
    build_dir: Optional[pathlib.Path] = None,
    analysis_dir: Optional[pathlib.Path] = None,
    rom_path: Optional[pathlib.Path] = None,
    pack_path: Optional[pathlib.Path] = None,
    offline: bool = False,
) -> Dict[str, Any]:
    t0 = time.monotonic()

    def skipped(reason: str) -> Dict[str, Any]:
        return {
            "schema": "captain.classic.parity_suite.v1",
            "suite": SUITE_NUMBER,
            "name": SUITE_NAME,
            "status": "skipped",
            "ok": True,
            "skipped": True,
            "reason": reason,
            "summary": reason,
            "elapsed_sec": round(time.monotonic() - t0, 3),
            "checks": [],
        }

    resolved_build = build_dir.resolve() if build_dir else resolve_default_build_dir(ROOT)
    resolved_rom, resolved_pack = _resolve_rom_and_pack(analysis_dir, rom_path, pack_path)
    if offline:
        return skipped("SKIPPED: --offline requested")
    if resolved_rom is None or resolved_pack is None or not resolved_build.is_dir():
        return skipped("SKIPPED: Private ../Captain-Majid-analysis ROM/pack or build dir not present")

    try:
        deps = _import_py65_deps()
    except ImportError as exc:
        return skipped(f"SKIPPED: py65 dependency unavailable ({exc})")

    prg = _load_rom_prg(resolved_rom)
    phase_exe = resolve_binary(resolved_build, "captain-phase-session")

    s1 = _verify_campaign_progression_6502(prg, deps, phase_exe, resolved_pack)
    s2 = _verify_roster_progression_6502(prg, deps, phase_exe, resolved_pack)
    s3 = _verify_fixture_roster_6502(prg, deps, phase_exe, resolved_pack)
    cxx = _run_cxx_suites(resolved_build)

    elapsed = round(time.monotonic() - t0, 3)
    checks = [
        {"section": "1/4", "name": "classic_original_campaign_progression", **s1},
        {"section": "2/4", "name": "classic_original_roster_progression", **s2},
        {"section": "3/4", "name": "classic_fixture_roster", **s3},
        {"section": "4/4", "name": "cxx_suites", "suites": cxx, "count": len(cxx)},
    ]
    summary = (
        f"PASS: Suite {SUITE_NUMBER} campaign XP ({s1['award_cases']}+{s1['remap_cases']}), "
        f"21-slot roster ({s2['roster_cases']}), "
        f"fixture roster ({s3['setup_cases']}+{s3['level_cases']}+{s3['stamina_cases']}), "
        f"& {len(cxx)}/{len(cxx)} C++ suites ({elapsed:.2f}s)"
    )
    return {
        "schema": "captain.classic.parity_suite.v1",
        "suite": SUITE_NUMBER,
        "name": SUITE_NAME,
        "status": "pass",
        "ok": True,
        "skipped": False,
        "build_dir": str(resolved_build),
        "rom": str(resolved_rom),
        "pack": str(resolved_pack),
        "summary": summary,
        "elapsed_sec": elapsed,
        "checks": checks,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=None)
    parser.add_argument("--analysis-dir", type=pathlib.Path, default=None)
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    result = run_suite(
        build_dir=args.build_dir,
        analysis_dir=args.analysis_dir,
        rom_path=args.rom,
        pack_path=args.pack,
        offline=args.offline,
    )
    if args.json:
        print(json.dumps(result, indent=2, sort_keys=True))
    else:
        print(result["summary"])
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
