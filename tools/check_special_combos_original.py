#!/usr/bin/env python3
"""Controlled 6502-vs-native differential verifier for combination specials,
partner/twin-pair predicates, One-Two partner eligibility/cost, and aerial
special moves (`ball_variant 0/1/2`).

Verifies directly against the approved Japanese NES ROM in ../Captain-Majid-analysis:
  [1/4] Bank 28 $8009/$800C Combination Shots, Partner/Twin-Pair (`home28-and-type`),
        Mode/Flag449/Story Predicates & Low/High Aerial (`ball_variant 0/1/2`)
        Catalog vs C++ `select_special_move_options` (`--special-selection-batch`)
        including strict `keeper` vs `field_shot_list` namespace rejections.
  [2/4] Bank 28 $8012/$8015 + Bank 30 $D717/$D746/$D76B/$D792 Special & Combo
        Menu Affordability, Shot/One-Two vs Dribble/Pass/Defense Exemptions,
        Shot Normalization vs C++ `--special-menu-batch` + 26:$8FF3/$8FFB Stamina.
  [3/4] Bank 30 One-Two & Aerial Special B-Cancellations (`30:D9DC->D9E1->D5E5`,
        `30:CFA9->D6BC->D5E5`), 26:$89DA aerial duels (v=1,2), and late opponent
        One-Two (`31:$E19B`) when optional private RAM captures are present.
  [4/4] Comprehensive C++ Special Combo, Flight, Story, AI & Execution Suites
        (`special-move-content-tests --private-suffix` + 13 C++ suites).

Exits 0 cleanly with SKIPPED when private ../Captain-Majid-analysis ROM/pack,
binaries, or py65 are absent.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import os
import pathlib
import subprocess
import sys
import tempfile
import time
from typing import List, Optional, Sequence, Tuple


ROOT = pathlib.Path(__file__).resolve().parents[1]
if str(ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(ROOT / "tools"))


def resolve_analysis_dir(repo_root: pathlib.Path) -> pathlib.Path:
    sibling = repo_root.parent / "Captain-Majid-analysis"
    if (sibling / "Japanese-base-md5-77012436.nes").is_file():
        return sibling
    if os.name == "nt":
        win_default = pathlib.Path("F:/Captain-Majid-analysis")
        if (win_default / "Japanese-base-md5-77012436.nes").is_file():
            return win_default
    return sibling


def resolve_binary(build_dir: pathlib.Path, stem: str) -> pathlib.Path:
    suffix = ".exe" if os.name == "nt" else ""
    candidate = build_dir / f"{stem}{suffix}"
    if candidate.is_file():
        return candidate
    plain = build_dir / stem
    if plain.is_file():
        return plain
    raise FileNotFoundError(f"Missing binary in {build_dir}: {stem}{suffix}")


def run_checked(
    args: Sequence[object],
    *,
    cwd: pathlib.Path,
    stdin_text: Optional[str] = None,
    timeout: int = 180,
) -> subprocess.CompletedProcess[str]:
    cmd = [str(a) for a in args]
    proc = subprocess.run(
        cmd,
        cwd=str(cwd),
        input=stdin_text,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"Command failed (exit {proc.returncode}): {' '.join(cmd)}\n"
            f"stdout: {proc.stdout.strip()}\nstderr: {proc.stderr.strip()}"
        )
    return proc


def verify_combo_selection_6502(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    work: pathlib.Path,
) -> Tuple[str, pathlib.Path]:
    """[1/4] Execute live 6502 Bank 28 $8009/$800C special & partner combo selection
    across all predicated types, aerial variants, and twin-pair / partner availability
    matrices, comparing directly against `--special-selection-batch`."""
    orig = rom_deps["observe_special_moves_original"]
    ReferenceCartridge = rom_deps["ReferenceCartridge"]
    read_special_move_content = rom_deps["read_special_move_content"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    stats = ReferenceCartridge(prg)
    stats.registers[6:8] = [28, 29]
    menu = ReferenceCartridge(prg)
    suffix = read_special_move_content(stats, menu)
    suffix_file = work / "special_move_suffix.bin"
    suffix_file.write_bytes(suffix)

    base = bytes(2048)
    tables = orig.decode_tables(prg, base, 4000)

    # Select all player types that carry partner/twin-pair/mode/flag449/story predicates,
    # non-ground aerial specials (variant 1 or 2), or keeper scalar groups, plus representative ordinary types.
    pred_kinds = set()
    aerial_kinds = set()
    keeper_kinds = set()
    for t in tables:
        if t["scalar_keeper_group"]:
            keeper_kinds.add(t["type"])
        for rule in t["rules"]:
            if rule["predicate"] != "always":
                pred_kinds.add(t["type"])
            if rule["variant"] in (1, 2):
                aerial_kinds.add(t["type"])
    probe_kinds = sorted(pred_kinds | aerial_kinds | {0, 1, 2, 17, 23, 24, 32, 33, 34, 82})

    contexts = (
        (0, 0, 3, 0, 0),
        (5, 0, 3, 0, 0),
        (0, 4, 33, 0, 128),
        (5, 0, 33, 1, 128),
        (0, 0, 32, 0, 128),
    )

    queries: List[str] = []
    expected: List[str] = []
    pred_count = 0
    aerial_count = 0
    reject_count = 0

    for kind in probe_kinds:
        table = tables[kind]
        required = {
            r["argument"]
            for r in table["rules"]
            if r["argument"] not in (None, 255)
        }
        has_pair = any(r["predicate"] == "home28-and-type" for r in table["rules"])
        if has_pair:
            required.add(28)

        partner_sets: List[Tuple[Tuple[int, int, int], ...]] = [()]
        req_sorted = sorted(required)
        for ptype in req_sorted:
            # Partner on home bench/field slots (slot 1, slot 10) vs away slots (slot 12 - unavailable!)
            partner_sets.append(((1, ptype, 0),))
            partner_sets.append(((10, ptype, 128),))
            partner_sets.append(((12, ptype, 0),))
        if len(req_sorted) >= 2:
            partner_sets.append(tuple((1 + i, pt, 0) for i, pt in enumerate(req_sorted[:4])))

        for slot in range(7):
            rules_slot = [r for r in table["rules"] if r["slot"] == slot]
            if not rules_slot and not (slot == 0 and table["scalar_keeper_group"]):
                continue
            ns_name = "attack" if slot < 4 else "defense"
            action = slot if slot < 4 else (slot - 4)
            variants = (0, 1, 2) if (slot == 0 or kind in aerial_kinds) else (0, 2)
            # Limit non-predicated ordinary combos cleanly
            use_contexts = contexts if any(r["predicate"] != "always" for r in rules_slot) else (contexts[0],)
            use_partners = partner_sets if any("type" in r["predicate"] for r in rules_slot) else ((),)

            for side, variant, ctx, partners in itertools.product((0, 11), variants, use_contexts, use_partners):
                mode, route, story, f448, f449 = ctx
                raw = orig.raw_fixture(
                    base,
                    side,
                    kind,
                    variant,
                    mode=mode,
                    route=route,
                    story=story,
                    flag448=f448,
                    flag449=f449,
                    partners=partners,
                )
                home10 = [raw[0x300 + 12 * ident] for ident in range(1, 11)]
                ns_code = 0 if ns_name == "attack" else 1
                query_fields = [ns_code, action, kind, variant, mode, route, story, f448, f449, *home10]

                if slot == 0 and table["scalar_keeper_group"]:
                    # Check strict C++ namespace rejection on attack slot 0
                    queries.append(" ".join(map(str, query_fields)))
                    expected.append("reject")
                    reject_count += 1
                    # And execute actual keeper scalar call in 6502 (actor = side, A = side, X = 0)
                    raw_kp = bytearray(raw)
                    raw_kp[0x300 + 12 * side] = kind
                    tr = orig.Trace(prg, raw_kp, 4000)
                    tr.call(0x800C, a=side, x=0)
                    sel = tr.selected()
                    kp_fields = [2, 0, kind, variant, mode, route, story, f448, f449, *home10]
                    queries.append(" ".join(map(str, kp_fields)))
                    expected.append(" ".join(map(str, [len(sel), *sel])))
                else:
                    tr = orig.Trace(prg, raw, 4000)
                    tr.call(0x8009 if ns_name == "attack" else 0x800C, a=side + 1, x=action)
                    sel = tr.selected()
                    queries.append(" ".join(map(str, query_fields)))
                    expected.append(" ".join(map(str, [len(sel), *sel])))
                    if variant in (1, 2):
                        aerial_count += 1
                    if use_partners != ((),):
                        pred_count += 1
                    if slot == 0 and ns_name == "attack":
                        # Also verify strict C++ keeper namespace rejection on field_shot_list
                        kp_rej_fields = [2, 0, kind, variant, mode, route, story, f448, f449, *home10]
                        queries.append(" ".join(map(str, kp_rej_fields)))
                        expected.append("reject")
                        reject_count += 1

    proc = run_checked(
        [proto_exe, "--special-selection-batch", suffix_file],
        cwd=work,
        stdin_text="\n".join(queries) + "\n",
    )
    actual = proc.stdout.splitlines()
    if len(actual) != len(expected):
        raise RuntimeError(f"--special-selection-batch count mismatch: {len(actual)} != {len(expected)}")
    for idx, (exp, act) in enumerate(zip(expected, actual)):
        if exp != act:
            raise RuntimeError(
                f"Special selection 6502/C++ mismatch at case {idx}: query={queries[idx]}\n"
                f"6502={exp}\nC++={act}"
            )

    return (
        f"28:$8009/$800C ({len(queries)} traces across {len(probe_kinds)} types: "
        f"partner/pair_cases={pred_count}, aerial_cases={aerial_count}, ns_rejects={reject_count}) == C++",
        suffix_file,
    )


def verify_combo_menu_affordability_and_drain(
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
) -> str:
    """[2/4] Trace Bank 28 $8012/$8015 + Bank 30 $D717/$D746/$D76B/$D792 menu
    affordability & shot normalization against `--special-menu-batch`, plus 26:$8FF3/$8FFB."""
    orig = rom_deps["observe_special_moves_original"]
    verify_shot_state = rom_deps["verify_shot_state"]
    proto_exe = resolve_binary(build_dir, "captain-prototype")

    # Read attack (5) and defense (5) Bank 28 move tables via ReferenceCartridge
    stats = rom_deps["ReferenceCartridge"](prg)
    stats.registers[6:8] = [28, 29]
    word = rom_deps["word"]
    atk_ptrs = [word(stats, 0x9460 + 2 * i) for i in range(6)]
    dfn_ptrs = [word(stats, 0x9554 + 2 * i) for i in range(5)] + [0x959E]

    def read_rows(p0: int, p1: int) -> List[Tuple[int, int, int, int]]:
        raw_bytes = bytes(stats[p0:p1])
        return [tuple(raw_bytes[i : i + 4]) for i in range(0, len(raw_bytes), 4)]

    atk_rows = [read_rows(atk_ptrs[i], atk_ptrs[i + 1]) for i in range(4)]
    dfn_rows = [read_rows(dfn_ptrs[i], dfn_ptrs[i + 1]) for i in range(3)]

    base = bytes(2048)
    menu_inputs: List[Tuple[int, ...]] = []
    menu_expected: List[Tuple[int, ...]] = []

    for is_atk, table_list in ((1, atk_rows), (0, dfn_rows)):
        for action, rows in enumerate(table_list):
            # Sample ordinary 0 plus representative high-cost / combo / special subtypes
            sample_subs = sorted({i for i in (0, 1, 2, len(rows) - 1, 3, 4, 8, 17, 24, 34) if 0 <= i < len(rows)})
            for sub in sample_subs:
                eff, _smod, cost_lo, cost_hi_flags = rows[sub]
                cost = cost_lo | ((cost_hi_flags & 3) << 8)
                flags = cost_hi_flags >> 3
                stamina_probes = sorted({0, max(0, cost - 1), cost, min(65535, cost + 1), 999})
                variants = (0, 1, 2) if (is_atk and action == 0) else (0,)
                for stam, variant in itertools.product(stamina_probes, variants):
                    raw = orig.raw_fixture(base, 0, 1, variant)
                    raw[0x442] = 1
                    raw[0x43B if is_atk else 0x43D] = action
                    raw[0x43C if is_atk else 0x43E] = sub
                    off = 0x300 + 12 * 1
                    raw[off + 1], raw[off + 2] = stam & 255, stam >> 8
                    tr = orig.Trace(prg, raw, 2000)
                    tr.memory[0x34], tr.memory[0x35] = off & 255, off >> 8
                    if is_atk:
                        tr.entry(0xD717, a=sub)
                        tr.memory[0x1FC], tr.memory[0x1FD] = 0xFF, 0x02  # outer denial return $0300
                        tr.memory[0x1FA], tr.memory[0x1FB] = 0xFF, 0x01  # inner accept return $0200
                        tr.cpu.sp = 0xF9
                        stop = tr.advance({0x0200, 0x0300, 0xD73E}, cooperative=True)
                        affordable = 1 if stop == 0x0200 else 0
                        got_cost = tr.memory[0x43F] | ((tr.memory[0x440] & 3) << 8)
                        got_eff = tr.memory[0x444]
                        got_flags = tr.memory[0x443]
                        normalized = 255
                        if action == 0 and affordable:
                            # Trace 30:$D792..$D79F shot normalization
                            tr.memory[0x43C] = sub
                            tr.memory[0x44E] = variant
                            tr.cpu.pc = 0xD792
                            tr.advance({0xD79F}, move=True)
                            normalized = tr.memory[0x43C]
                    else:
                        tr.entry(0xD746, a=sub)
                        stop = tr.advance({0x0200, 0xD762, 0xD767, 0xD769}, cooperative=True)
                        if stop in (0xD762, 0xD767):
                            affordable = 0
                        elif stop == 0xD769:
                            affordable = 1
                        else:
                            affordable = 1 if (tr.cpu.p & tr.cpu.CARRY) else 0
                        got_cost = tr.memory[0x43F] | ((tr.memory[0x440] & 3) << 8)
                        got_eff = tr.memory[0x445]
                        got_flags = flags
                        normalized = 255

                    menu_inputs.append((is_atk, action, sub, cost_lo, cost_hi_flags, eff, stam, variant))
                    menu_expected.append((affordable, got_cost, got_eff, got_flags, normalized))

    verify_shot_state.compare(proto_exe, "--special-menu-batch", menu_inputs, menu_expected)

    # Full 26:$8FF3/$8FFB stamina drain & Misugi 1.5x surcharge check
    cpu26 = verify_shot_state.cpu_for(prg)
    import random
    verify_shot_state.verify_energy(cpu26, proto_exe, random.Random(0xC03B0))

    return f"30:$D717/$D746/$D76B/$D792 ({len(menu_inputs)} cases) + 26:$8FF3/$8FFB drain (9728 cases) == C++"


def verify_cancellations_and_aerial_duels(
    rom_path: pathlib.Path,
    prg: bytes,
    rom_deps: dict,
    build_dir: pathlib.Path,
    pack_path: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[3/4] Verify 6502 One-Two & Aerial Special B-cancellations + 26:$89DA aerial duels (v=1,2),
    plus optional private RAM late-opponent one-two routing when available."""
    cac = rom_deps["check_aerial_and_cancellations_original"]
    analysis_dir = rom_path.parent
    ram_orig = analysis_dir / "equalizer5-pass-choice-entry-original.ram"
    if not ram_orig.is_file():
        # Still run aerial & cancellation C++ suites cleanly if optional private RAM file absent
        for stem in (
            "one-two-cancel-tests",
            "special-aerial-move-cancel-tests",
            "ai-action-candidate-tests",
        ):
            run_checked([resolve_binary(build_dir, stem)], cwd=work)
        return "3/3 C++ aerial/one-two cancellation suites PASS (optional boundary RAM absent)"

    base_ram = ram_orig.read_bytes()
    aerial_msg = cac.verify_aerial_duels_6502(prg, pack_path, base_ram, build_dir, work)
    cancel_msg = cac.verify_one_two_and_special_cancellations_6502(prg, base_ram, build_dir, work)

    late_ram = analysis_dir / "late-opponent12-onetwo-original.ram"
    late_msg = ""
    if late_ram.is_file():
        trace_late = rom_deps["trace_one_two"]
        snaps = trace_late(prg, late_ram.read_bytes(), 0, 0)
        if not {"choice", "prepared", "flight", "return", "area"} <= set(snaps):
            raise RuntimeError("Late opponent12 one-two 6502 trace missed expected checkpoints")
        late_msg = " + 31:$E19B opponent12 one-two flight/area PASS"

    return f"{aerial_msg} | {cancel_msg}{late_msg}"


def verify_special_combo_cpp_matrix(
    build_dir: pathlib.Path,
    suffix_file: pathlib.Path,
    work: pathlib.Path,
) -> str:
    """[4/4] Execute C++ combination special, story, flight, field AI & opponent execution matrix."""
    sm_content = resolve_binary(build_dir, "special-move-content-tests")
    run_checked([sm_content], cwd=work)
    run_checked([sm_content, "--private-suffix", suffix_file], cwd=work)

    suites = (
        "classic-special-moves-tests",
        "special-move-selection-tests",
        "special-move-session-tests",
        "special-move-phase-tests",
        "special-move-execution-tests",
        "special-move-runtime-tests",
        "special-move-runtime_edge-tests",
        "special-flight-session-tests",
        "special-shot-story-tests",
        "special-field-ai-tests",
        "special-opponent-runtime-tests",
        "special-keeper-execution-tests",
        "special-keeper-runtime-tests",
    )
    for stem in suites:
        run_checked([resolve_binary(build_dir, stem)], cwd=work)
    return f"special-move-content-tests (--private-suffix) + {len(suites)}/{len(suites)} C++ combo/special suites PASS"


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, default=ROOT / "build")
    parser.add_argument("--rom", type=pathlib.Path, default=None)
    parser.add_argument("--pack", type=pathlib.Path, default=None)
    args = parser.parse_args(argv)

    analysis_dir = resolve_analysis_dir(ROOT)
    rom_path = args.rom if args.rom is not None else (analysis_dir / "Japanese-base-md5-77012436.nes")
    pack_path = args.pack if args.pack is not None else (analysis_dir / "field-ai-pipe-20261204.cmjpack")

    if not rom_path.is_file() or not pack_path.is_file():
        print(
            f"SKIPPED: Private ROM/pack not present ({rom_path} / {pack_path}); "
            "combination specials, one-two & aerial 6502 parity skipped cleanly."
        )
        return 0

    try:
        resolve_binary(args.build_dir, "captain-prototype")
        resolve_binary(args.build_dir, "special-move-content-tests")
        resolve_binary(args.build_dir, "special-move-selection-tests")
        resolve_binary(args.build_dir, "special-move-execution-tests")
    except FileNotFoundError as exc:
        print(f"SKIPPED: Required build artifact missing ({exc}); skipping 6502 special combos parity cleanly.")
        return 0

    try:
        import check_aerial_and_cancellations_original
        import observe_special_moves_original
        import verify_shot_state
        from export_shot_content import read_special_move_content, word
        from reference_cartridge import ReferenceCartridge
        from trace_late_opponent12_one_two_original import trace_one_two
        from verify_action_strength import PAYLOAD_SHA256
    except Exception as exc:
        print(f"SKIPPED: py65/ROM research imports unavailable ({exc}); skipping cleanly.")
        return 0

    rom = rom_path.read_bytes()
    if rom[:4] != b"NES\x1a" or len(rom) != 393232 or hashlib.sha256(rom[16:]).hexdigest() != PAYLOAD_SHA256:
        raise RuntimeError(f"ROM payload SHA256 mismatch for {rom_path}")
    prg = rom[16 : 16 + 262144]

    rom_deps = {
        "observe_special_moves_original": observe_special_moves_original,
        "check_aerial_and_cancellations_original": check_aerial_and_cancellations_original,
        "verify_shot_state": verify_shot_state,
        "ReferenceCartridge": ReferenceCartridge,
        "read_special_move_content": read_special_move_content,
        "word": word,
        "trace_one_two": trace_one_two,
    }

    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="vc2_special_combos_") as td:
        work = pathlib.Path(td)
        print("[1/4] Verifying 6502 Bank 28 $8009/$800C combo partners, twin pairs & aerial variants vs C++...")
        s1, suffix_file = verify_combo_selection_6502(prg, rom_deps, args.build_dir, work)
        print(f"  PASS: {s1}")

        print("[2/4] Verifying 6502 Bank 30 $D717/$D746/$D76B/$D792 menu affordability & 26:$8FF3 drain...")
        s2 = verify_combo_menu_affordability_and_drain(prg, rom_deps, args.build_dir)
        print(f"  PASS: {s2}")

        print("[3/4] Verifying 6502 One-Two, aerial special B-cancellations & aerial duels...")
        s3 = verify_cancellations_and_aerial_duels(rom_path, prg, rom_deps, args.build_dir, pack_path, work)
        print(f"  PASS: {s3}")

        print("[4/4] Verifying 14 C++ combo special, story, flight, AI & keeper suites...")
        s4 = verify_special_combo_cpp_matrix(args.build_dir, suffix_file, work)
        print(f"  PASS: {s4}")

    print(f"PASS: 6502 combination specials, one-two partners & aerial combos verified in {time.monotonic() - t0:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
