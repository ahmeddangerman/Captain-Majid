#!/usr/bin/env python3
"""Verify classic direct goalkeeper result continuations against controlled 6502 packets.

Covers the v178/v160 (1A:8774 result0..3 tails), v181 (1E:C633..DE38 catch outlet),
v184 (result1 penalty arithmetic), v185..v189 (script12 callback/guard matrix),
and v190 (16:8308..832A 35-byte provider) original CPU packets, plus downstream
1A:861C -> 1A:8BDF verification against Japanese-base-md5-77012436.nes.

Default/original-only mode re-executes the original 6502 CPU trajectories directly
with py65 and cross-checks them against classic_direct_keeper_result contracts
(explicitly flagging known C++ parity gaps). Use --describe-abi to inspect the
exact C++ driver batch CLI contract needed for --exe <binary> --pack <pack>.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from py65.devices.mpu6502 import MPU

from check_boundary_restart_original import MenuInputTrace
from check_general_pass_original import cell
from export_direct_keeper_flow import read_direct_keeper_shot_script
from reference_identity import PAYLOAD_SHA256

EXPECTED_ROM_LEN = 393_232
EXPECTED_RAM_LEN = 2_048

PACKETS = {
    "v160": "qa-task010-20261203-direct-keeper-selected-result-tails-v160",
    "v178": "qa-task010-20261203-direct-result-ownership-memo-v178",
    "v181": "qa-task010-20261203-direct-catch-outlet-original-v181",
    "v184": "qa-task010-20261203-direct-result1-penalty-original-v184",
    "v185": "qa-task010-20261203-direct-shot12-nonzero-original-v185",
    "v186": "qa-task010-20261203-direct-shot12-special-guard-original-v186",
    "v187": "qa-task010-20261203-direct-shot12-special-zero-guard-original-v187",
    "v188": "qa-task010-20261203-direct-shot12-E3-generated2-original-v188",
    "v189": "qa-task010-20261203-direct-shot12-callbacks-original-v189",
    "v190": "qa-task010-20261203-script12-provider-guard-analysis-v190",
}
OPTIONAL_DOWNSTREAM_V2 = "qa-task010-agy-6502-downstream-v2"


def default_analysis_dir() -> Path:
    return Path(__file__).resolve().parents[2] / "Captain-Majid-analysis"


def default_rom_path() -> Path:
    return default_analysis_dir() / "Japanese-base-md5-77012436.nes"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    return sha256_bytes(path.read_bytes())


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def load_verified_rom(rom_path: Path) -> bytes:
    rom = rom_path.read_bytes()
    require(len(rom) == EXPECTED_ROM_LEN, f"Unexpected ROM length {len(rom)} at {rom_path}")
    require(sha256_bytes(rom[16:]) == PAYLOAD_SHA256, f"ROM payload SHA-256 mismatch at {rom_path}")
    return rom[16:262160]


def load_packet_observations(packet_dir: Path) -> dict:
    obs_path = packet_dir / "observations.json"
    ver_path = packet_dir / "verification.json"
    obs = json.loads(obs_path.read_text(encoding="utf-8"))
    if ver_path.is_file():
        ver = json.loads(ver_path.read_text(encoding="utf-8"))
        require(bool(ver.get("completed", False)), f"Packet not completed: {packet_dir.name}")
        obs_sha = ver.get("files", {}).get("observations.json")
        if obs_sha is not None:
            require(sha256_file(obs_path) == obs_sha, f"observations.json SHA mismatch in {packet_dir.name}")
    return obs


def word(ram: bytes | bytearray, addr: int) -> int:
    return ram[addr] | (ram[addr + 1] << 8)


def run_cut_until(
    prg: bytes,
    cut: dict,
    stop_targets: set[tuple[int, int]],
    *,
    max_steps: int = 800_000,
    track_read_pcs: set[tuple[int, int]] = frozenset(),
    track_write_addrs: set[int] = frozenset(),
) -> dict:
    """Re-execute original 6502 instructions from a retained cut with neutral CAAE ACKs."""
    raw = bytes.fromhex(cut["ram_hex"])
    require(len(raw) == EXPECTED_RAM_LEN, "Expected 2048-byte RAM snapshot")

    trace = MenuInputTrace(prg, raw)
    mem = trace.memory
    mem.instruction = None
    mem.ram[:2048] = raw
    mem.registers[:] = cut["mapper_registers"]
    mem.select = raw[0x23]
    mem.watched = set()
    mem.writes.clear()

    trace.cpu.pc = cut["pc"][1]
    trace.cpu.a, trace.cpu.x, trace.cpu.y, trace.cpu.p, trace.cpu.sp = (
        cut["A"],
        cut["X"],
        cut["Y"],
        cut["P"],
        cut["SP"],
    )

    scripts: list[dict] = []
    tracked_reads: list[dict] = []
    tracked_writes: list[dict] = []
    base_cls = type(mem)

    class SpyMemory(base_cls):
        def __getitem__(self, addr):
            if isinstance(addr, int) and self.instruction is not None:
                bank, pc = self.instruction
                if addr == pc and bank == 0x1E and pc == 0xCBB0:
                    scripts.append({"instructions": trace.instructions, "script": trace.cpu.a})
                elif track_read_pcs and (bank, pc) in track_read_pcs and addr < 0x8000:
                    tracked_reads.append(
                        {"pc": [bank, pc], "address": addr, "value": self.ram[addr], "instructions": trace.instructions}
                    )
            return super().__getitem__(addr)

        def __setitem__(self, addr, value):
            if isinstance(addr, int) and self.instruction is not None and addr in track_write_addrs:
                bank, pc = self.instruction
                tracked_writes.append(
                    {
                        "pc": f"{bank:02X}:{pc:04X}",
                        "address": addr,
                        "before": self.ram[addr],
                        "after": value & 0xFF,
                        "instructions": trace.instructions,
                    }
                )
            return super().__setitem__(addr, value)

    mem.__class__ = SpyMemory

    hit = None
    for step in range(max_steps):
        here = trace.at()
        if step > 0 and here in stop_targets:
            hit = here
            break
        if step == 0 and here in stop_targets and not cut.get("_allow_step0", False):
            # All packet trajectories start outside their target stop PCs.
            pass
        if trace.cpu.pc == 0xCAAE:
            mem.instruction = None
            mem[0x1B] |= 0x80
            mem[0x515] = 0
            mem[0x1C] = 0
            mem[0x1E] = 0
            if mem[0x498]:
                mem[0x498] -= 1
            trace.acknowledgements += 1
        require(trace.cpu.pc >= 0x8000, f"Execution left ROM PRG at {here}")
        mem.instruction = here
        trace.cpu.step()
        trace.instructions += 1
    else:
        raise RuntimeError(f"Exceeded {max_steps} instructions starting from {cut['pc']} without hitting {stop_targets}")

    mem.instruction = None
    require(not mem.writes, "Unexpected MenuInputTrace buffered writes")
    return {
        "stop_pc": list(hit),
        "ram": bytes(mem.ram[:2048]),
        "instructions": trace.instructions,
        "acknowledgements": trace.acknowledgements,
        "scripts": scripts,
        "tracked_reads": tracked_reads,
        "tracked_writes": tracked_writes,
        "registers": list(mem.registers),
        "A": trace.cpu.a,
        "X": trace.cpu.x,
        "Y": trace.cpu.y,
        "P": trace.cpu.p,
        "SP": trace.cpu.sp,
    }


def verify_v178(analysis_dir: Path) -> dict:
    v178_dir = analysis_dir / PACKETS["v178"]
    retained_path = v178_dir / "retained-cut-summary.json"
    static_path = v178_dir / "static-owners.json"
    normal736_path = v178_dir / "normal736-distance-owner-derivation.json"
    for p in (retained_path, static_path, normal736_path):
        require(p.is_file(), f"Missing v178 file: {p}")

    retained = json.loads(retained_path.read_text(encoding="utf-8"))
    static_owners = json.loads(static_path.read_text(encoding="utf-8"))
    normal736 = json.loads(normal736_path.read_text(encoding="utf-8"))

    require(isinstance(retained, list) and len(retained) == 10, f"Expected 10 retained cuts in v178, got {len(retained)}")
    require(static_owners.get("static_only") is True and static_owners.get("new_CPU") == 0, "Invalid v178 static-owners metadata")
    require("segments" in static_owners and "inline_dispatch_tables" in static_owners, "Missing v178 static segment tables")
    require(normal736.get("last_represented_numeric_writer", {}).get("provider_distance") == 3, "Expected normal736 provider_distance==3")
    return {
        "retained_profiles": [row["profile"] for row in retained],
        "normal736_band": normal736["last_represented_numeric_writer"]["band"],
        "normal736_provider_distance": normal736["last_represented_numeric_writer"]["provider_distance"],
    }


def verify_v190_provider(prg: bytes, analysis_dir: Path) -> tuple[bytes, dict]:
    scene_window = prg[0x10 * 0x2000 : 0x12 * 0x2000]
    table_bytes = read_direct_keeper_shot_script(scene_window)
    require(len(table_bytes) == 35, "Expected 35-byte direct_keeper_shot_script")

    rows = [list(table_bytes[i * 5 : (i + 1) * 5]) for i in range(7)]
    for idx, row in enumerate(rows):
        require(row[4] == 0, f"script12 table row {idx} must terminate with 0, got {row[4]}")

    v190_dir = analysis_dir / PACKETS["v190"]
    v190 = json.loads((v190_dir / "provider-and-guards.json").read_text(encoding="utf-8"))
    require(v190.get("rows") == rows, f"ROM 16:8308..832A mismatch against v190 rows: {rows} vs {v190.get('rows')}")
    raw_bin = v190_dir / "script12-8308-35.bin"
    if raw_bin.is_file():
        require(raw_bin.read_bytes() == table_bytes, "ROM 16:8308..832A bytes differ from v190/script12-8308-35.bin")
    return table_bytes, {
        "rows": rows,
        "sha256": sha256_bytes(table_bytes),
        "v190_callback_dispatch": v190["callback_dispatch"],
    }


def verify_v160_tails(prg: bytes, analysis_dir: Path, retained_profiles: list[str]) -> list[dict]:
    obs = load_packet_observations(analysis_dir / PACKETS["v160"])
    cases = obs["cases"]
    require(len(cases) == 10, f"Expected 10 v160 cases, got {len(cases)}")
    require([c["profile"] for c in cases] == retained_profiles, "v160 profile order differs from v178 retained-cut-summary.json")

    stop_targets = {
        (26, 0x85B7),
        (26, 0x8BDF),
        (30, 0xDDFD),
    }
    summaries: list[dict] = []
    for case in cases:
        entry = case["cuts"][0]
        final_cut = case["cuts"][-1]
        entry_ram = bytes.fromhex(entry["ram_hex"])
        expected_ram = bytes.fromhex(final_cut["ram_hex"])

        result_code = entry_ram[0x612]
        attack_action = entry_ram[0x43B]
        attack_side = entry_ram[0x5FB]
        actor = entry_ram[0x441]
        keeper = entry_ram[0x442]

        res = run_cut_until(prg, entry, stop_targets)
        require(res["instructions"] == case["instructions"], f"{case['profile']}: ins {res['instructions']} != {case['instructions']}")
        require(res["acknowledgements"] == case["cooperative_ACKs"], f"{case['profile']}: ACKs mismatch")
        require(res["stop_pc"] == final_cut["pc"], f"{case['profile']}: stop {res['stop_pc']} != {final_cut['pc']}")
        require(res["ram"] == expected_ram, f"{case['profile']}: final RAM diverged from v160 cut")

        script_ids = [item["script"] for item in res["scripts"]]
        expected_scripts = [item["valueA"] for item in case["actual_CBB0_requests"]]
        require(script_ids == expected_scripts, f"{case['profile']}: script requests {script_ids} != {expected_scripts}")

        # Verify classic_direct_keeper_result contract invariants for acknowledge_classic_direct_keeper_result:
        keeper_stun_addr = 0x30A if keeper == 0 else 0x38E
        if result_code < 3:
            require(res["ram"][keeper_stun_addr] == 6, f"{case['profile']}: expected keeper stun == 6")
        if result_code == 0:
            if attack_action == 0:
                require(script_ids == [10, 12], f"{case['profile']}: shot result0 expected scripts [10,12]")
            else:
                require(script_ids == [10, 13], f"{case['profile']}: dribble result0 expected scripts [10,13]")
                # Shot finish stops before script12 at 85B7 with score incremented; dribble moves into 85B7 too.
                expected_goal_side = 0x28 if attack_side == 0 else 0x29
                require(res["ram"][expected_goal_side] == entry_ram[expected_goal_side] + 1, f"{case['profile']}: score mismatch")
        elif result_code in (1, 2):
            require(script_ids == [10], f"{case['profile']}: expected script10 only before 8BDF")
            require(res["stop_pc"] == [26, 0x8BDF], f"{case['profile']}: expected 1A:8BDF stop")
            require(res["ram"][0x5FB] == attack_side and res["ram"][0x441] == actor, f"{case['profile']}: unexpected possession change before 8BDF")
        elif result_code == 3:
            require(script_ids == [10], f"{case['profile']}: expected script10 before DDFD")
            require(res["stop_pc"] == [30, 0xDDFD], f"{case['profile']}: expected 1E:DDFD stop")
            require(res["ram"][0x5FB] == keeper and res["ram"][0x441] == keeper, f"{case['profile']}: catch did not assign keeper possession")

        summaries.append(
            {
                "profile": case["profile"],
                "entry_result": result_code,
                "attack_action": attack_action,
                "scripts": script_ids,
                "stop_pc": res["stop_pc"],
                "instructions": res["instructions"],
                "acks": res["acknowledgements"],
            }
        )
    return summaries


def verify_v181_outlet(prg: bytes, analysis_dir: Path) -> list[dict]:
    obs = load_packet_observations(analysis_dir / PACKETS["v181"])
    cases = obs["cases"]
    require(len(cases) == 2, f"Expected 2 v181 outlet cases, got {len(cases)}")
    summaries: list[dict] = []
    for case in cases:
        entry = case["cuts"][0]
        final_cut = case["cuts"][-1]
        expected_ram = bytes.fromhex(final_cut["ram_hex"])
        res = run_cut_until(prg, entry, {(30, 0xDE38)})
        require(res["instructions"] == case["instructions"], f"v181 {case['profile']}: ins mismatch")
        require(res["acknowledgements"] == case["cooperative_ACKs"], f"v181 {case['profile']}: ACKs mismatch")
        require(res["ram"] == expected_ram, f"v181 {case['profile']}: final RAM diverged from actual 1E:DE38")

        r = res["ram"]
        side = r[0x5FB]
        keeper_dur = r[0x306] if side == 0 else r[0x38A]
        keeper_stun = r[0x30A] if side == 0 else r[0x38E]
        e2 = r[0xE2]
        roll = e2 & 7
        expected_rcpt = side + 5 + (roll - 6 if roll >= 6 else roll)
        expected_variant = (e2 & 1) + 1
        require(r[0x441] == side and keeper_stun == 0, f"v181 {case['profile']}: keeper possession/stun invariant failed")
        require(r[0x635] == keeper_dur and r[0x637] == 124, f"v181 {case['profile']}: ball position mismatch")
        require(r[0x5FE] == cell(r[0x635], r[0x637]), f"v181 {case['profile']}: ball_cell != field_cell_at(ball_x, ball_y)")
        require(r[0x43B] == 1 and r[0x43C] == 0 and r[0x43E] == 0, f"v181 {case['profile']}: action/subtype/aux mismatch")
        require(r[0x44E] == expected_variant and r[0x5FC] == expected_rcpt, f"v181 {case['profile']}: variant/recipient mismatch")

        summaries.append(
            {
                "profile": case["profile"],
                "side": side,
                "ball": [r[0x635], r[0x637]],
                "ball_cell": r[0x5FE],
                "recipient": r[0x5FC],
                "ball_variant": r[0x44E],
                "instructions": res["instructions"],
            }
        )
    return summaries


def verify_v184_penalty(prg: bytes, analysis_dir: Path) -> list[dict]:
    obs = load_packet_observations(analysis_dir / PACKETS["v184"])
    cases = obs["cases"]
    require(len(cases) == 8, f"Expected 8 v184 penalty cases, got {len(cases)}")
    summaries: list[dict] = []
    for case in cases:
        entry = case["cuts"][0]
        final_cut = case["cuts"][-1]
        expected_ram = bytes.fromhex(final_cut["ram_hex"])
        res = run_cut_until(prg, entry, {(26, 0x8BDF)})
        require(res["instructions"] == case["instructions"], f"v184 case {case['id']}: ins mismatch")
        require(res["acknowledgements"] == case["cooperative_ACKs"], f"v184 case {case['id']}: ACKs mismatch")
        require(res["ram"] == expected_ram, f"v184 case {case['id']}: final RAM diverged from v184")

        addr = case["penalty_address"]
        old_p = case["old_penalty"]
        wrapped = (old_p + 36) & 0xFF
        expected_p = 127 if (wrapped & 0x80) else wrapped
        actual_p = res["ram"][addr]
        require(actual_p == case["actual_final_penalty"] == expected_p, f"v184 case {case['id']}: penalty {actual_p} != {expected_p}")

        summaries.append(
            {
                "id": case["id"],
                "source_profile": case["source_v160_profile"],
                "keeper_id": case["keeper_id"],
                "old_penalty": old_p,
                "actual_penalty": actual_p,
                "instructions": res["instructions"],
            }
        )
    return summaries


def cpp_shot_callback_update_flags(direction62c: int, move_flags: int) -> int:
    """Exact mirror of update_shot_callback_flags in engine/src/classic_direct_keeper_result.cpp."""
    if move_flags == 6:
        return move_flags
    distance = direction62c & 0xFF
    if distance & 0x80:
        distance = ((distance ^ 0xFF) + 1) & 0xFF
    if distance >= 64:
        distance = (distance ^ 0xFF) & 63
    if distance >= 32:
        return move_flags + 1
    return move_flags


def lookup_shot_script_op(rows: list[list[int]], move_flags: int, e3_sample: int) -> int:
    row = rows[move_flags]
    op = 0
    while e3_sample < row[op]:
        op += 1
    return op


def verify_v185_to_v189(
    prg: bytes, analysis_dir: Path, shot_script_rows: list[list[int]]
) -> tuple[list[dict], list[dict], list[dict]]:
    stop_targets = {(26, 0x85B7), (30, 0xDDFD), (26, 0x861C)}
    shot12_summaries: list[dict] = []
    downstream_summaries: list[dict] = []
    known_gaps: list[dict] = []

    for packet_tag in ("v185", "v186", "v187", "v188", "v189"):
        obs = load_packet_observations(analysis_dir / PACKETS[packet_tag])
        for case in obs["cases"]:
            entry = case["cuts"][0]
            post_script_cut = next((c for c in case["cuts"] if c["pc"] == [26, 0x891C]), None)
            require(post_script_cut is not None, f"{packet_tag} case {case['id']} missing 1A:891C cut")
            final_cut = case["cuts"][-1]
            expected_ram = bytes.fromhex(final_cut["ram_hex"])

            res = run_cut_until(prg, entry, stop_targets, track_read_pcs={(16, 0x82E5)})
            require(res["instructions"] == case["instructions"], f"{packet_tag} case {case['id']}: ins mismatch")
            require(res["acknowledgements"] == case["cooperative_ACKs"], f"{packet_tag} case {case['id']}: ACKs mismatch")
            require(res["stop_pc"] == case["stop"], f"{packet_tag} case {case['id']}: stop {res['stop_pc']} != {case['stop']}")
            require(res["ram"] == expected_ram, f"{packet_tag} case {case['id']}: final RAM diverged")

            entry_ram = bytes.fromhex(entry["ram_hex"])
            post_ram = bytes.fromhex(post_script_cut["ram_hex"])
            u_result = post_ram[0x612]
            runs_callback = (u_result == 0) or ((entry_ram[0x43C] & 0x7F) < 3)
            e3_reads = [r for r in res["tracked_reads"] if r["address"] == 0xE3]
            cut_8917 = next((c for c in case["cuts"] if c["pc"] == [26, 0x8917]), None)
            if cut_8917 is not None:
                require(bytes.fromhex(cut_8917["ram_hex"])[0x616] == 0, f"{packet_tag} case {case['id']}: 1A:890F->8917 did not zero cursor616")
            if runs_callback:
                require(len(e3_reads) == 1, f"{packet_tag} case {case['id']}: expected 1 read of E3 at 10:82E5, got {len(e3_reads)}")
                e3_sample = e3_reads[0]["value"]
                expected_flags = cpp_shot_callback_update_flags(entry_ram[0x62C], entry_ram[0x443])
                require(post_ram[0x443] == expected_flags, f"{packet_tag} case {case['id']}: move_flags443 mismatch")
                op = lookup_shot_script_op(shot_script_rows, expected_flags, e3_sample)
                if op == 1:
                    require(post_ram[0x612] == 2 and post_ram[0x616] == 1, "op1 mismatch")
                elif op == 2:
                    require(post_ram[0x612] == 2 and post_ram[0x616] == 0, "op2 mismatch")
                elif op == 3:
                    require(post_ram[0x43C] == 2 and post_ram[0x616] == 0, "op3 subtype mismatch")
                else:
                    require(post_ram[0x616] == 0, f"{packet_tag} case {case['id']}: unexpected nonzero cursor616")
            else:
                require(len(e3_reads) == 0 and post_ram[0x616] == 0, f"{packet_tag} case {case['id']}: unexpected 10:82E5 E3 read or nonzero cursor616 on bypassed branch")

            shot12_summaries.append(
                {
                    "packet": packet_tag,
                    "id": case["id"],
                    "source_profile": case["source_v160_profile"],
                    "u_result": u_result,
                    "runs_callback": runs_callback,
                    "post_result": res["ram"][0x612],
                    "cursor616": res["ram"][0x616],
                    "attack_subtype": res["ram"][0x43C],
                    "stop_pc": res["stop_pc"],
                    "instructions": res["instructions"],
                }
            )

            # For v189 (result==2 stops at 1A:861C), also verify the 1A:861C -> 1A:8BDF ball reset
            # (implemented in C++ in engine/src/classic_direct_keeper_result.cpp).
            if packet_tag == "v189":
                down = run_cut_until(
                    prg,
                    final_cut,
                    {(26, 0x8BDF)},
                    track_write_addrs={0x305, 0x306, 0x307, 0x389, 0x38A, 0x38B, 0x600, 0x635, 0x637, 0x5FE},
                )
                r861c = bytes.fromhex(final_cut["ram_hex"])
                r8bdf = down["ram"]
                side = r861c[0x5FB]
                cur616 = r861c[0x616]
                expected_ball_x = (80 if side else 176) if cur616 != 0 else r861c[0x635]
                expected_ball_y = 128 if cur616 != 0 else r861c[0x637]
                require(r8bdf[0x635] == expected_ball_x and r8bdf[0x637] == expected_ball_y, f"v189 {case['id']}: 1A:862A ball reset mismatch")
                require(r8bdf[0x5FE] == r861c[0x5FE], f"v189 {case['id']}: expected 5FE unchanged across 1A:861C..8BDF")

                downstream_summaries.append(
                    {
                        "v189_case": case["id"],
                        "side": side,
                        "cursor616": cur616,
                        "ball_before": [r861c[0x635], r861c[0x637]],
                        "ball_after": [r8bdf[0x635], r8bdf[0x637]],
                        "ball_cell": r8bdf[0x5FE],
                        "instructions_861C_to_8BDF": down["instructions"],
                    }
                )

    v2_dir = analysis_dir / OPTIONAL_DOWNSTREAM_V2
    if (v2_dir / "observations.json").is_file():
        v2_obs = load_packet_observations(v2_dir)
        by_id = {c["case_id"]: c for c in v2_obs["script12_result2_past_861C"]}
        for item in downstream_summaries:
            tag_prefix = f"v189_case{item['v189_case']}_"
            match = next(c for cid, c in by_id.items() if cid.startswith(tag_prefix) and cid.endswith("_unmodified"))
            seg0 = match["segments"][0]
            cut8bdf = match["cuts"][1]
            require(seg0["label"] == "861C_to_8BDF" and seg0["instructions"] == item["instructions_861C_to_8BDF"], f"{tag_prefix}: downstream-v2 ins mismatch")
            snap = cut8bdf["snapshot"]
            require([snap["ball_x635"], snap["ball_y637"]] == item["ball_after"], f"{tag_prefix}: downstream-v2 ball mismatch")

    return shot12_summaries, downstream_summaries, known_gaps


def build_abi_spec() -> dict:
    """Exact C++ driver ABI specification needed for Lane 1 / Coordinator native parity."""
    return {
        "abi_version": "CMJDIRECTRES1",
        "status": "READY",
        "missing_prerequisites": [],
        "recommended_cli": {
            "binary": "captain-phase-session (or dedicated test driver)",
            "flag": "--direct-result <pack_path>",
            "io_protocol": "stdin/stdout one compact JSON object per line (JSONL), matching batch parity pattern",
            "pack_requirement": "pack extends ShotContent binary format past 'z' to encode direct_keeper_shot_script (7x5 bytes)",
        },
        "request_schema": {
            "version": "CMJDIRECTRES1",
            "op": "one of ['result', 'shot_finish', 'dribble_finish', 'outlet_prepare']",
            "ram_hex_or_session_hex": "2048-byte hex RAM checkpoint (+ entry side/phase context) OR serialized CMJSESSION hex",
            "entry_phase": "one of ['direct_keeper_result_pending', 'stunned_keeper_decided', 'direct_keeper_dribble_result_pending', 'keeper_possession', 'keeper_outlet_entry']",
            "observation": {
                "presentation": {
                    "facing": "0 or 64",
                    "motion": "byte",
                    "stamina": "uint16",
                    "effect_random_first": "optional uint8 (required on result iff (effect & 0xfc) != 0)",
                },
                "post_script_random": "[E2, E3] post-script bytes",
                "shot_script": "optional {direction62c, random_second} (required on shot_finish iff result==0 or (attack_subtype & 0x7f) < 3)",
                "captured_keeper_y": "optional uint8 (required on outlet_prepare for 1E:DDFD)",
            },
        },
        "response_schema": {
            "ok": "bool (if false, state must remain byte-for-byte unchanged and 'error' explains rejection)",
            "session_hex": "CMJSESSION round-tripped output hex (optional or paired with projected fields)",
            "phase": "resulting FieldSessionPhase string",
            "side": "0 or 11",
            "ball_owner": "0..21",
            "ball_x": "uint8",
            "ball_y": "uint8",
            "ball_cell": "uint8",
            "area_sequence_result": "uint8",
            "area_defender_cursor": "uint8",
            "opposing_player": "uint8",
            "attack_subtype": "uint8",
            "move_flags": "uint8",
            "ball_variant": "uint8",
            "selected_defenders": "uint8",
            "keepers": "[{timer, penalty, penalty_duration, stun}, {timer, penalty, penalty_duration, stun}]",
            "left_goals": "uint8",
            "right_goals": "uint8",
            "xp_words": "11 x uint16",
            "presentation_scripts": "list of uint8 script IDs requested",
            "side_music_requested": "bool",
        },
        "target_cpp_apis": [
            "captain::acknowledge_classic_direct_keeper_result",
            "captain::acknowledge_classic_direct_keeper_shot_finish",
            "captain::acknowledge_classic_direct_keeper_dribble_finish",
            "captain::prepare_session_keeper_outlet",
            "captain::read_shot_content / tools/export_shot_content.py (direct_keeper_shot_script binding)",
        ],
    }


def run_native_batch(exe: Path, pack: Path, requests: list[dict], expected: list[dict]) -> dict:
    """Invoke a C++ binary supporting --direct-result <pack> and compare projected results."""
    stdin_payload = "".join(json.dumps(req, separators=(",", ":")) + "\n" for req in requests)
    proc = subprocess.run(
        [str(exe.resolve()), "--direct-result", str(pack.resolve())],
        input=stdin_payload,
        text=True,
        capture_output=True,
        check=True,
        timeout=60,
    )
    lines = [line for line in proc.stdout.splitlines() if line.strip()]
    require(len(lines) == len(expected), f"Native batch returned {len(lines)} lines, expected {len(expected)}")
    for idx, (raw_line, want) in enumerate(zip(lines, expected)):
        got = json.loads(raw_line)
        require(got.get("ok") is True, f"Native batch line {idx} rejected: {got}")
        for key, want_val in want.items():
            require(got.get(key) == want_val, f"Native batch case {idx} key '{key}': got {got.get(key)} != want {want_val}")
    return {"checked_cases": len(expected), "exe": str(exe), "pack": str(pack)}


def build_native_batch_cases(
    analysis_dir: Path, prg: bytes | None = None
) -> tuple[list[dict], list[dict]]:
    """Build CMJDIRECTRES1 differential requests for v181 and v185..v189."""
    requests: list[dict] = []
    expected: list[dict] = []

    v181_obs = load_packet_observations(analysis_dir / PACKETS["v181"])
    for case in v181_obs["cases"]:
        entry_cut = case["cuts"][0]
        final_cut = case["cuts"][-1]
        r_final = bytes.fromhex(final_cut["ram_hex"])
        requests.append(
            {
                "version": "CMJDIRECTRES1",
                "op": "outlet_prepare",
                "ram_hex": entry_cut["ram_hex"],
                "entry_phase": "keeper_possession",
                "observation": {"captured_keeper_y": r_final[0x637]},
            }
        )
        expected.append(
            {
                "phase": "keeper_outlet_pending",
                "side": r_final[0x5FB],
                "ball_owner": r_final[0x441],
                "ball_x": r_final[0x635],
                "ball_y": r_final[0x637],
                "ball_cell": r_final[0x5FE],
                "ball_variant": r_final[0x44E],
            }
        )

    for tag in ("v185", "v186", "v187", "v188", "v189"):
        obs = load_packet_observations(analysis_dir / PACKETS[tag])
        for case in obs["cases"]:
            first_cut = case["cuts"][0]
            # Phase stunned_keeper_decided begins at 1A:8917 (after 1A:890F..8914 sets $0612 and zeroes $0616).
            cut_8917 = next((c for c in case["cuts"] if c["pc"] == [26, 0x8917]), None)
            if cut_8917 is not None:
                entry_ram_hex = cut_8917["ram_hex"]
                r_entry = bytes.fromhex(entry_ram_hex)
            elif first_cut["pc"][0] == 26 and 0x8900 <= first_cut["pc"][1] < 0x8917:
                if prg is None:
                    rom_path = default_rom_path()
                    if not rom_path.is_file():
                        raise RuntimeError(
                            f"{tag} case {case['id']} starts at {first_cut['pc']} without a 1A:8917 cut; supply prg to build_native_batch_cases"
                        )
                    prg = load_verified_rom(rom_path)
                r_entry = run_cut_until(prg, first_cut, {(26, 0x8917)})["ram"]
                entry_ram_hex = r_entry.hex()
            else:
                entry_ram_hex = first_cut["ram_hex"]
                r_entry = bytes.fromhex(entry_ram_hex)

            post_script_cut = next(c for c in case["cuts"] if c["pc"] == [26, 0x891C])
            final_cut = case["cuts"][-1]
            r_post = bytes.fromhex(post_script_cut["ram_hex"])
            r_final = bytes.fromhex(final_cut["ram_hex"])
            u_result = r_entry[0x612]
            runs_callback = (u_result == 0) or ((r_entry[0x43C] & 0x7F) < 3)
            shot_obs: dict = {
                "presentation": {
                    "facing": r_post[0x517],
                    "motion": r_post[0x532],
                    "stamina": word(r_post, 0x300 + 12 * r_entry[0x441] + 1),
                },
                "post_script_random": [r_post[0xE2], r_post[0xE3]],
            }
            if runs_callback:
                shot_obs["shot_script"] = {"direction62c": r_entry[0x62C], "random_second": r_entry[0xE3]}
            requests.append(
                {
                    "version": "CMJDIRECTRES1",
                    "op": "shot_finish",
                    "ram_hex": entry_ram_hex,
                    "entry_phase": "stunned_keeper_decided",
                    "observation": shot_obs,
                }
            )
            post_res = r_final[0x612]
            if post_res == 0 or (post_res == 1 and (r_final[0x43C] & 63) < 3):
                expected.append(
                    {
                        "phase": "goal_celebration_pending",
                        "side": r_final[0x5FB],
                        "ball_owner": r_final[0x441],
                        "left_goals": r_final[0x28],
                        "right_goals": r_final[0x29],
                    }
                )
            elif post_res == 1:
                expected.append(
                    {
                        "phase": "keeper_outlet_entry",
                        "side": r_final[0x5FB],
                        "attack_subtype": r_final[0x43C],
                        "side_music_requested": True,
                    }
                )
            else:
                side = r_entry[0x5FB]
                cur616 = r_final[0x616]
                expected_x = (80 if side else 176) if cur616 != 0 else r_final[0x635]
                expected_y = 128 if cur616 != 0 else r_final[0x637]
                expected.append(
                    {
                        "phase": "direct_keeper_recovery_pending",
                        "side": side,
                        "ball_x": expected_x,
                        "ball_y": expected_y,
                        "ball_cell": r_final[0x5FE],
                        "area_sequence_result": 2,
                        "area_defender_cursor": cur616,
                        "selected_defenders": 0,
                    }
                )
    return requests, expected


def run_test_exes(test_exes: list[Path]) -> list[dict]:
    results = []
    for exe in test_exes:
        proc = subprocess.run([str(exe.resolve())], text=True, capture_output=True, check=True, timeout=60)
        results.append(
            {
                "exe": str(exe),
                "returncode": proc.returncode,
                "stdout": proc.stdout.strip(),
            }
        )
    return results


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom", type=Path, default=default_rom_path(), help="Path to Japanese-base-md5-77012436.nes")
    parser.add_argument("--analysis-dir", type=Path, default=default_analysis_dir(), help="Private Captain-Majid-analysis directory")
    parser.add_argument("--original-only", action="store_true", help="Verify original 6502 packets only (default when --exe is omitted)")
    parser.add_argument("--describe-abi", action="store_true", help="Print the C++ driver CLI/JSONL ABI specification and exit")
    parser.add_argument("--exe", type=Path, default=None, help="Optional C++ driver executable implementing --direct-result <pack>")
    parser.add_argument("--pack", type=Path, default=None, help="Optional extended .cmjpack (required when --exe is passed)")
    parser.add_argument("--test-exe", type=Path, action="append", default=[], help="Optional standalone C++ unit test executable to run alongside original checks")
    parser.add_argument("--fail-on-known-gap", action="store_true", help="Exit non-zero if documented C++ gaps exist even without --exe")
    parser.add_argument("--json", action="store_true", help="Emit full machine-readable JSON verification output")
    return parser.parse_args()


def main() -> None:
    args = parse_args()

    if args.describe_abi:
        print(json.dumps(build_abi_spec(), indent=2))
        return

    if args.exe is not None and args.pack is None:
        raise SystemExit("--pack is required whenever --exe is supplied")

    prg = load_verified_rom(args.rom)
    analysis_dir = args.analysis_dir
    require(analysis_dir.is_dir(), f"Missing analysis directory: {analysis_dir}")

    v178_info = verify_v178(analysis_dir)
    _, v190_info = verify_v190_provider(prg, analysis_dir)
    v160_info = verify_v160_tails(prg, analysis_dir, v178_info["retained_profiles"])
    v181_info = verify_v181_outlet(prg, analysis_dir)
    v184_info = verify_v184_penalty(prg, analysis_dir)
    shot12_info, downstream_info, known_gaps = verify_v185_to_v189(prg, analysis_dir, v190_info["rows"])

    native_info = None
    if args.exe is not None and not args.original_only:
        requests, expected = build_native_batch_cases(analysis_dir, prg)
        native_info = run_native_batch(args.exe, args.pack, requests, expected)

    test_runs = run_test_exes(args.test_exe) if args.test_exe else []

    report = {
        "completed": True,
        "original_only": args.exe is None or args.original_only,
        "packet_counts": {
            "v178_retained": len(v178_info["retained_profiles"]),
            "v160_result_tails": len(v160_info),
            "v181_catch_outlet": len(v181_info),
            "v184_result1_penalty": len(v184_info),
            "v185_to_v189_script12": len(shot12_info),
            "v189_861C_to_8BDF": len(downstream_info),
            "v190_provider_rows": len(v190_info["rows"]),
        },
        "v178": v178_info,
        "v190": v190_info,
        "v160": v160_info,
        "v181": v181_info,
        "v184": v184_info,
        "v185_to_v189": shot12_info,
        "v189_downstream_861C_to_8BDF": downstream_info,
        "known_cpp_gaps": known_gaps,
        "native_batch": native_info,
        "test_exes": test_runs,
    }

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        total_orig = len(v160_info) + len(v181_info) + len(v184_info) + len(shot12_info) + len(downstream_info)
        print(
            f"Verified {total_orig} original 6502 direct-keeper result traces "
            f"(v178/v160={len(v160_info)}, v181={len(v181_info)}, v184={len(v184_info)}, "
            f"v185..v189={len(shot12_info)}, 861C->8BDF={len(downstream_info)}, v190_rows={len(v190_info['rows'])})."
        )
        for gap in known_gaps:
            print(f"KNOWN CPP GAP [{gap['case']} @ {gap['rom_pc']}]: {gap['summary']}")
        for run in test_runs:
            print(f"C++ test [{run['exe']}]: rc={run['returncode']} ({run['stdout']})")
        if native_info:
            print(f"Native --direct-result batch matched {native_info['checked_cases']} cases.")

    if args.fail_on_known_gap and known_gaps:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
