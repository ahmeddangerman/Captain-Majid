import contextlib
import ctypes
import hashlib
import os
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path


BINARY = Path(sys.argv[1]).resolve()
PREFIX = sys.argv[2:]
KICKOFF = (
    b"CMJPRACTICE1 5 2\n"
    b"128 128 1 0 1 100 0 0 0 0 0 1 0 0 80 48 108 19 36 68 109 55 124 22 130 76 0\n"
)
FIXTURE = b"CAPTAIN_FIXTURE1\nLighthouse\nOrchard\n61 48 37 21 116 65 118 38 131 18 140 81\n"


@contextlib.contextmanager
def background_client(*arguments, **options):
    options["env"] = dict(os.environ, SDL_VIDEODRIVER="dummy")
    if sys.platform == "win32":
        options["startupinfo"] = subprocess.STARTUPINFO(
            dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0,
        )
    with subprocess.Popen([BINARY, *PREFIX, *arguments], **options) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=10)


def wait_for_recording(process, path, expected_lines):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise AssertionError(f"Practice window exited with status {process.returncode}")
        if path.exists():
            contents = path.read_bytes()
            if contents.count(b"\n") >= expected_lines:
                return contents
        time.sleep(0.025)
    raise AssertionError(f"Practice window did not write {expected_lines} recording lines")


def bitmap_rgb(bitmap, x, y):
    offset = struct.unpack_from("<I", bitmap, 10)[0]
    width, height = struct.unpack_from("<ii", bitmap, 18)
    if struct.unpack_from("<H", bitmap, 28)[0] != 32:
        raise AssertionError("Expected a 32-bit BMP")
    row = height - y - 1 if height > 0 else y
    blue, green, red, _ = bitmap[offset + (width * row + x) * 4:offset + (width * row + x) * 4 + 4]
    return red, green, blue


def win32_practice_window(process):
    from ctypes import wintypes

    user = ctypes.WinDLL("user32", use_last_error=True)
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user.EnumWindows.argtypes = (callback_type, wintypes.LPARAM)
    user.GetWindowThreadProcessId.argtypes = (wintypes.HWND, ctypes.POINTER(wintypes.DWORD))
    user.GetClassNameW.argtypes = (wintypes.HWND, wintypes.LPWSTR, ctypes.c_int)
    user.PostMessageW.argtypes = (wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
    user.GetWindowTextW.argtypes = (wintypes.HWND, wintypes.LPWSTR, ctypes.c_int)
    found = []

    @callback_type
    def check(window, _):
        owner = wintypes.DWORD()
        user.GetWindowThreadProcessId(window, ctypes.byref(owner))
        title = ctypes.create_unicode_buffer(128)
        user.GetClassNameW(window, title, len(title))
        if owner.value == process.pid and title.value == "CaptainMajidMatchWindow":
            found.append(window)
        return True

    deadline = time.monotonic() + 5
    while not found and process.poll() is None and time.monotonic() < deadline:
        user.EnumWindows(check, 0)
        if not found:
            time.sleep(0.025)
    if len(found) != 1:
        raise AssertionError(f"Expected one hidden Win32 practice window for PID {process.pid}")
    return user, found[0]


class PracticeWindow(unittest.TestCase):
    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_pass_confirmation_appears_only_after_receipt(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for suffix, options in (("kickoff", ()), ("received", ("--render-stage", "receive-first"))):
                image = folder / f"{suffix}.bmp"
                with background_client("--lineup", "1", "--render-check", image, *options) as process:
                    self.assertEqual(process.wait(timeout=10), 0)
                banner = bitmap_rgb(image.read_bytes(), 428, 727)
                self.assertEqual(banner == (250, 206, 95), suffix == "received")

    def test_rebirth_with_custom_fixture_records_self_contained_match(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixture = folder / "teams.txt"
            fixture.write_bytes(FIXTURE)
            scenario = folder / "match.rebirth"
            scenario.write_text(
                "rebirth 1\nhalf_seconds=60\ntrigger=passes\ntarget=1\nreward=3\n"
                "text_en=Complete a pass\ntext_ar=مرر الكرة\ntext_ja=パスしよう\n",
                encoding="utf-8",
            )
            recording = folder / "match.log"
            with background_client("--rebirth", scenario, "--fixture", fixture,
                                   "--input-log", recording) as process:
                capture = wait_for_recording(process, recording, 14)
            self.assertIn(FIXTURE, capture)
            self.assertIn(b"reward=3\n", capture)
            scenario.unlink()
            fixture.unlink()
            image = folder / "reopened.bmp"
            with background_client("--watch", recording, "--render-check", image) as process:
                self.assertEqual(process.wait(timeout=10), 0)
            self.assertEqual(image.read_bytes()[:2], b"BM")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_scene_match_reports_completion_after_confirming_full_time(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            scenario = folder / "short.rebirth"
            scenario.write_text(
                "rebirth 1\nhalf_seconds=5\ntrigger=passes\ntarget=1\nreward=1\n"
                "text_en=Pass once\ntext_ar=مرر الكرة\ntext_ja=パスしよう\n",
                encoding="utf-8",
            )
            for flag in ("--report-completion", "--report-result"):
                with self.subTest(flag=flag):
                    recording = folder / f"{flag[2:]}.cmjpractice"
                    with background_client("--rebirth", scenario, flag, "--input-log", recording) as process:
                        user, window = win32_practice_window(process)
                        wait_for_recording(process, recording, 10)
                        deadline = time.monotonic() + 20
                        next_press = 0
                        phase = None
                        fields = []
                        while process.poll() is None and time.monotonic() < deadline:
                            lines = recording.read_bytes().split(b"\n")
                            fields = lines[-2].split()
                            phase = int(fields[2])
                            if phase == 6:
                                break
                            if phase in (0, 5, 8, 9, 10, 11, 12) and time.monotonic() >= next_press:
                                self.assertTrue(user.PostMessageW(window, 0x100, ord("Z"), 0))
                                self.assertTrue(user.PostMessageW(window, 0x101, ord("Z"), 0))
                                next_press = time.monotonic() + 0.25
                            time.sleep(0.02)
                        self.assertEqual(phase, 6)
                        self.assertIsNone(process.poll(), "The result screen must wait for confirmation")
                        home, away = map(int, fields[6:8])
                        expected = 10 if flag == "--report-completion" else (11 if home > away else 13 if away > home else 12)
                        self.assertTrue(user.PostMessageW(window, 0x100, ord("Z"), 0))
                        self.assertTrue(user.PostMessageW(window, 0x101, ord("Z"), 0))
                        self.assertEqual(process.wait(timeout=5), expected)
                    self.assertEqual(recording.read_bytes().splitlines()[-1].split()[2], b"6")

            with background_client("--rebirth", scenario, "--report-completion") as process:
                user, window = win32_practice_window(process)
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)

    def test_last_letter_of_a_full_length_objective_remains_visible(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            frames = []
            for end in ("A", "B"):
                scenario = folder / f"{end}.rebirth"
                scenario.write_text(
                    "rebirth 1\nhalf_seconds=12\ntrigger=passes\ntarget=5\nreward=150\n"
                    f"text_en={'W' * 119}{end}\ntext_ar=مرر\ntext_ja=パス\n", encoding="utf-8",
                )
                frame = folder / f"{end}.bmp"
                with background_client("--rebirth", scenario, "--render-check", frame) as process:
                    self.assertEqual(process.wait(timeout=10), 0)
                frames.append(frame.read_bytes())
            self.assertFalse(frames[0] == frames[1], "The last objective letter was clipped")

    def test_rebirth_scenario_reopens_with_its_original_rules_and_text(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            scenario = folder / "مشهد.rebirth"
            scenario.write_text(
                "rebirth 1\nhalf_seconds=9\ntrigger=recoveries\ntarget=5\nreward=205\n"
                "text_en=Win back the ball\ntext_ar=استعد الكرة\ntext_ja=ボールを奪おう\n",
                encoding="utf-8-sig",
            )
            recording = folder / "preview.txt"
            with background_client("--rebirth", scenario, "--input-log", recording) as process:
                capture = wait_for_recording(process, recording, 10)
            self.assertEqual(capture.splitlines()[0], b"CMJPRACTICE13")
            self.assertIn("text_ar=استعد الكرة".encode(), capture)
            self.assertEqual(capture.splitlines()[9].split()[5], b"180")
            scenario.unlink()
            image = folder / "preview.bmp"
            with background_client("--watch", recording, "--render-check", image) as process:
                self.assertEqual(process.wait(timeout=10), 0)
            self.assertEqual(image.read_bytes()[:2], b"BM")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_rebirth_difficulty_and_dribble_speed(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for name, interval, speed in (("story", 6, 1), ("original", 3, 2), ("hard", 2, 4)):
                with self.subTest(difficulty=name):
                    log, scenario = folder / (name + ".log"), folder / (name + ".rebirth")
                    scenario.write_text(
                        "rebirth 1\nhalf_seconds=30\ntrigger=passes\ntarget=5\nreward=125\n"
                        f"difficulty={name}\ndribble_speed={speed}\n"
                        "text_en=Keep possession\ntext_ar=احتفظ بالكرة\ntext_ja=ボールをキープ\n", encoding="utf-8",
                    )
                    with background_client("--rebirth", scenario, "--input-log", log) as process:
                        user, window = win32_practice_window(process)

                        def wait_row(predicate):
                            deadline = time.monotonic() + 5
                            while time.monotonic() < deadline:
                                if log.exists():
                                    for line in log.read_bytes().split(b"\n")[:-1]:
                                        if line[:1].isdigit():
                                            row = list(map(int, line.split()))
                                            if predicate(row):
                                                return row
                                time.sleep(0.01)
                            self.fail("Timed out waiting for the Rebirth match recording")

                        def tap(button):
                            self.assertTrue(user.PostMessageW(window, 0x100, button, 0))
                            self.assertTrue(user.PostMessageW(window, 0x101, button, 0))

                        kickoff = wait_row(lambda row: row[2] == 0)
                        tap(ord("Z"))
                        sixth = wait_row(lambda row: row[2] == 1 and row[13] == 6)
                        self.assertEqual(sixth[20], kickoff[20] - 6 // interval)
                        self.assertEqual(sixth[14], kickoff[14])
                        tap(0x27)
                        moved = wait_row(lambda row: row[1] == 1)
                        self.assertEqual(moved[14], kickoff[14] + speed)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_rebirth_awards_points_once_with_normal_match_controls(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            scenario = folder / "preview.rebirth"
            scenario.write_text(
                "rebirth 1\nhalf_seconds=30\ntrigger=passes\ntarget=1\nreward=125\n"
                "text_en=Pass now\ntext_ar=مرر الكرة\ntext_ja=パスしよう\n", encoding="utf-8",
            )
            log = folder / "match.txt"
            with background_client("--rebirth", scenario, "--language", "ar", "--input-log", log) as process:
                user, window = win32_practice_window(process)
                wait_for_recording(process, log, 10)
                start = 9

                def wait_row(predicate):
                    nonlocal start
                    deadline = time.monotonic() + 5
                    while time.monotonic() < deadline:
                        for line in log.read_bytes().split(b"\n")[start:-1]:
                            row = list(map(int, line.split()))
                            start += 1
                            if predicate(row):
                                return row
                        time.sleep(0.01)
                    self.fail("Expected the recorded Rebirth match to advance")

                for key, phase in (("Z", 1), ("X", 2), ("Z", 3), ("Z", 4)):
                    self.assertTrue(user.PostMessageW(window, 0x100, ord(key), 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, ord(key), 0))
                    wait_row(lambda row: row[2] == phase)
                self.assertEqual(wait_row(lambda row: row[2] == 1)[-3:], [1, 1, 125])
                self.assertEqual(wait_row(lambda row: row[2] == 1)[-3:], [1, 1, 125])
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)
            scenario.unlink()
            continued = folder / "continued.txt"
            with background_client("--resume", log, "--input-log", continued, "--language", "ja") as process:
                user, window = win32_practice_window(process)
                prefix = log.read_bytes()
                self.assertEqual(continued.read_bytes(), prefix)
                self.assertTrue(user.PostMessageW(window, 0x100, 0x20, 0))
                self.assertTrue(user.PostMessageW(window, 0x101, 0x20, 0))
                resumed = wait_for_recording(process, continued, prefix.count(b"\n") + 2)
                self.assertEqual(resumed.splitlines()[-1].split()[-3:], [b"1", b"1", b"125"])

    def test_goalkeeping_rules_are_carried_by_recordings(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            for option, header in (("--keepers", b"CMJPRACTICE12 5 3 0 0 1 0 0"),
                                   ("--restarts", b"CMJPRACTICE12 5 3 0 0 2 0 0"),
                                   ("--team-play", b"CMJPRACTICE12 5 3 0 0 7 0 0")):
                with self.subTest(option=option):
                    log = folder / f"{option[2:]}.txt"
                    with background_client(option, "--lineup", "3", "--half-seconds", "5",
                                           "--input-log", log) as process:
                        contents = wait_for_recording(process, log, 2)
                        actual_header, row, *_ = contents.splitlines()
                        self.assertEqual(actual_header, header)
                        players = list(map(int, row.split()[14:26]))
                        self.assertEqual(players[4:6], [4, 48])
                        self.assertEqual(players[10:12], [156, 48])
                    frame = log.with_suffix(".bmp")
                    completed = subprocess.run(
                        [BINARY, *PREFIX, "--watch", log, "--at-tick", "1", "--render-check", frame],
                        capture_output=True, timeout=15,
                    )
                    self.assertEqual(completed.returncode, 0, completed.stderr)
                    self.assertEqual(frame.read_bytes()[:2], b"BM")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_local_versus_records_both_players(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "versus.txt"
            with background_client("--setup", "--team-play", "--half-seconds", "5", "--input-log", log) as process:
                user, window = win32_practice_window(process)
                header = b"CMJPRACTICE12 5 1 0 0 7 0 1"

                def key(kind, value):
                    self.assertTrue(user.PostMessageW(window, kind, value, 0))

                for value in (0x26, 0x25, 0x25, ord("Z")):  # Mode, Local Versus Series, Local Versus Match, start.
                    key(0x100, value)
                    key(0x101, value)
                self.assertEqual(wait_for_recording(process, log, 2).splitlines()[0], header)

                def wait_row(target):
                    deadline = time.monotonic() + 4
                    while time.monotonic() < deadline:
                        for line in log.read_bytes().split(b"\n")[1:-1]:
                            row = list(map(int, line.split()))
                            if target(row):
                                return row
                        time.sleep(0.02)
                    self.fail("Expected both local input streams in the recording")

                key(0x100, ord("G"))
                key(0x101, ord("G"))
                self.assertEqual(wait_row(lambda row: row[3] == 128)[4], 0)
                key(0x100, ord("Z"))
                key(0x101, ord("Z"))
                self.assertEqual(wait_row(lambda row: row[1] == 128)[4], 1)
                key(0x100, 0x25)
                key(0x100, ord("D"))
                wait_row(lambda row: row[0] == 2 and row[2] == 1 and row[4] == 1)
                key(0x101, 0x25)
                key(0x101, ord("D"))
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_reconnect_retries_a_closing_seat(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
        try:
            from check_practice_replica_sync import connect
            from check_replica_sync import exchange, receive_line
            from practice_loopback_host import PlayerConnection, PracticeRelay
        finally:
            sys.path.pop(0)

        joining = threading.Event()
        allow_join = threading.Event()
        dropped = threading.Event()
        occupied = threading.Event()
        release_seat = threading.Event()

        class ClosingSeat(PlayerConnection):
            def handle(self):
                if dropped.is_set() and not release_seat.is_set():
                    if receive_line(self.request).startswith(b"join home "):
                        self.request.sendall(b"error role-in-use\n")
                        occupied.set()
                    return
                super().handle()

        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            seed, log, errors = folder / "seed.txt", folder / "home.txt", folder / "home.stderr"
            seed.write_bytes(b"CMJPRACTICE12 5 1 0 0 0 0 1\n")
            with connect(BINARY.with_name("captain-match-lab.exe"), seed) as engine:
                def send(command):
                    if command == "full-state" and not joining.is_set():
                        joining.set()
                        if not allow_join.wait(timeout=3):
                            raise RuntimeError("The window input test did not release the initial join")
                    if command == "input-report 1 home 128 128" and not dropped.is_set():
                        dropped.set()
                        raise OSError("Test drop before the host receives the kickoff")
                    return exchange(engine, command)

                with PracticeRelay(send) as relay:
                    relay.RequestHandlerClass = ClosingSeat
                    worker = threading.Thread(target=relay.serve_forever, args=(0.05,), daemon=True)
                    worker.start()
                    try:
                        port = str(relay.server_address[1])
                        with errors.open("wb") as stderr, \
                             background_client("--resume", seed, "--loopback-home", port,
                                               "--input-log", log, stderr=stderr) as home:
                            user, window = win32_practice_window(home)

                            def tap(code):
                                self.assertTrue(user.PostMessageW(window, 0x100, code, 0))
                                self.assertTrue(user.PostMessageW(window, 0x101, code, 0))

                            self.assertTrue(joining.wait(timeout=3))
                            tap(ord("Z"))
                            time.sleep(0.1)
                            allow_join.set()
                            self.assertTrue(dropped.wait(timeout=4))
                            self.assertIn(b"disconnected", wait_for_recording(home, errors, 1))
                            tap(0x20)
                            self.assertTrue(occupied.wait(timeout=3))
                            release_seat.set()
                            with background_client("--resume", seed, "--loopback-away", port,
                                                   stderr=subprocess.PIPE):
                                recorded = wait_for_recording(home, log, 2).splitlines()
                                self.assertEqual(recorded[1].split()[:5], [b"128", b"128", b"0", b"0", b"1"])
                    finally:
                        allow_join.set()
                        release_seat.set()
                        relay.shutdown()
                        worker.join(timeout=5)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_reconnect_preserves_buffered_kickoff(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
        try:
            from check_practice_replica_sync import connect, exchange
            from practice_loopback_host import PlayerConnection, PracticeRelay
        finally:
            sys.path.pop(0)

        for disconnect in ("before submission", "after confirmation"):
            with self.subTest(disconnect=disconnect), tempfile.TemporaryDirectory() as directory:
                folder = Path(directory)
                seed, home_log = folder / "seed.txt", folder / "home.txt"
                away_log, errors = folder / "away.txt", folder / "home.stderr"
                seed.write_bytes(b"CMJPRACTICE12 5 1 0 0 0 0 1\n")
                dropped = threading.Event()
                pipelined = threading.Event()
                ran_ahead = threading.Event()

                class DroppingRelay(PracticeRelay):
                    def submit_sample(self, side, message):
                        if side == "home" and message[1] == "2":
                            pipelined.set()
                        if side == "home" and message[1] == "3":
                            ran_ahead.set()
                        if (side == "home" and not dropped.is_set() and
                                disconnect == "before submission" and message[3] == "128"):
                            dropped.set()
                            raise OSError("Test drop before staging the kickoff inputs")
                        return super().submit_sample(side, message)

                class DroppingConnection(PlayerConnection):
                    def reply(self, response):
                        if (disconnect == "after confirmation" and not dropped.is_set() and
                                response.startswith("confirmed ") and response.split()[3] == "128" and
                                self.server.players.get("home") is self):
                            dropped.set()
                            raise OSError("Test drop after committing the kickoff inputs")
                        super().reply(response)

                with connect(BINARY.with_name("captain-match-lab.exe"), seed) as engine, \
                     DroppingRelay(lambda command: exchange(engine, command), buffered=True) as relay:
                    relay.RequestHandlerClass = DroppingConnection
                    worker = threading.Thread(target=relay.serve_forever, args=(0.05,), daemon=True)
                    worker.start()
                    try:
                        port = str(relay.server_address[1])
                        with errors.open("wb") as stderr, \
                             background_client("--resume", seed, "--loopback-home", port, "--buffered-match",
                                               "--input-log", home_log, stderr=stderr) as home, \
                             contextlib.ExitStack() as windows:
                            # The home window can sample while no peer is connected to confirm.
                            self.assertTrue(pipelined.wait(timeout=4))
                            # Waiting at kickoff should not leave the first player several turns behind.
                            self.assertFalse(ran_ahead.wait(timeout=0.25))
                            away = windows.enter_context(
                                background_client("--resume", seed, "--loopback-away", port, "--buffered-match",
                                                  "--input-log", away_log)
                            )
                            user, window = win32_practice_window(home)

                            def tap(code):
                                self.assertTrue(user.PostMessageW(window, 0x100, code, 0))
                                self.assertTrue(user.PostMessageW(window, 0x101, code, 0))

                            initial = wait_for_recording(home, home_log, 4).splitlines()
                            tap(ord("Z"))
                            self.assertTrue(dropped.wait(timeout=5))
                            self.assertIn(b"disconnected", wait_for_recording(home, errors, 1))
                            tap(0x20)
                            count = len(initial) + 9
                            actual = wait_for_recording(home, home_log, count).splitlines()[1:count]
                            other = wait_for_recording(away, away_log, count).splitlines()[1:count]
                            self.assertEqual(actual, other)
                            kickoff = [row.split()[:5] for row in actual if row.split()[1] == b"128"]
                            self.assertEqual(kickoff, [[b"128", b"128", b"0", b"0", b"1"]])
                    finally:
                        relay.shutdown()
                        worker.join(timeout=5)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_retries_an_unreachable_explicit_match_host(self):
        import socket
        sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
        try:
            from check_practice_replica_sync import connect
            from check_replica_sync import exchange
            from practice_loopback_host import PracticeRelay
        finally:
            sys.path.pop(0)
        address = "127.0.0.2"
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            seed = folder / "seed.txt"
            log = folder / "home.txt"
            errors = folder / "home.stderr"
            seed.write_bytes(b"CMJPRACTICE12 5 1 0 0 0 0 1\n")
            with socket.socket() as unopened:
                unopened.bind((address, 0))
                port = str(unopened.getsockname()[1])
                with errors.open("wb") as stderr, background_client(
                    "--resume", seed, "--loopback-home", port, "--match-host", address,
                    "--input-log", log, stderr=stderr,
                ) as home:
                    user, window = win32_practice_window(home)
                    self.assertIn(b"Cannot connect", wait_for_recording(home, errors, 1))
                    unopened.close()
                    with connect(BINARY.with_name("captain-match-lab.exe"), seed) as engine:
                        with PracticeRelay(lambda command: exchange(engine, command), int(port), address) as relay:
                            worker = threading.Thread(target=relay.serve_forever, args=(0.05,), daemon=True)
                            worker.start()
                            try:
                                with background_client("--resume", seed, "--loopback-away", port,
                                                       "--match-host", address) as away:
                                    win32_practice_window(away)
                                    for code in (0x20, ord("Z")):
                                        self.assertTrue(user.PostMessageW(window, 0x100, code, 0))
                                        self.assertTrue(user.PostMessageW(window, 0x101, code, 0))
                                    rows = wait_for_recording(home, log, 2).splitlines()
                                    self.assertEqual(rows[1].split()[:5], [b"128", b"128", b"0", b"0", b"1"])
                            finally:
                                try:
                                    # This window predates the relay: stop its polling before the
                                    # relay and replica adapter leave their inner contexts.
                                    if home.poll() is None:
                                        self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                                    self.assertEqual(home.wait(timeout=5), 0)
                                finally:
                                    relay.shutdown()
                                    worker.join(timeout=5)

    @unittest.skipUnless(sys.platform == "linux", "Requires Linux network namespaces")
    def test_sdl_keeps_the_window_open_if_the_host_has_no_network_route(self):
        import shutil
        unshare = shutil.which("unshare")
        if not unshare or subprocess.run(
            [unshare, "--net", "true"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=3
        ).returncode:
            self.skipTest("Cannot create a private network namespace")
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            seed, errors = folder / "seed.txt", folder / "stderr"
            seed.write_bytes(b"CMJPRACTICE12 5 1 0 0 0 0 1\n")
            with errors.open("wb") as stderr, subprocess.Popen(
                [unshare, "--net", BINARY, *PREFIX, "--resume", seed,
                 "--loopback-home", "17777", "--match-host", "10.11.12.13"],
                stderr=stderr, env=dict(os.environ, SDL_VIDEODRIVER="dummy"),
            ) as client:
                try:
                    self.assertIn(b"Cannot connect", wait_for_recording(client, errors, 1))
                    self.assertIsNone(client.poll())
                finally:
                    if client.poll() is None:
                        client.terminate()

    def test_shared_match_host_requires_private_ipv4_and_a_seat(self):
        startup = None
        if sys.platform == "win32":
            startup = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0)
        with tempfile.TemporaryDirectory() as directory:
            seed = Path(directory) / "seed.txt"
            seed.write_bytes(b"CMJPRACTICE12 5 1 0 0 0 0 1\n")
            for address in ("invalid", "192.168.001.1", "0.0.0.0", "203.0.113.1"):
                with self.subTest(address=address):
                    result = subprocess.run(
                        [BINARY, *PREFIX, "--resume", seed, "--loopback-home", "17777", "--match-host", address],
                        startupinfo=startup, capture_output=True, timeout=5,
                    )
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(b"private IPv4 address", result.stderr)
            result = subprocess.run(
                [BINARY, *PREFIX, "--match-host", "127.0.0.2", "--render-check", Path(directory) / "unexpected.bmp"],
                startupinfo=startup, capture_output=True, timeout=5,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"--match-host requires a shared match seat", result.stderr)

    def test_series_launch_renders_a_distinct_hud(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            single = folder / "single.bmp"
            series = folder / "series.bmp"
            for frame, mode in ((single, []), (series, ["--series"])):
                completed = subprocess.run(
                    [BINARY, *PREFIX, *mode, "--half-seconds", "5", "--render-check", frame],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(completed.returncode, 0, completed.stderr)
                self.assertEqual(frame.read_bytes()[:2], b"BM")
            self.assertNotEqual(hashlib.sha256(single.read_bytes()).digest(),
                                hashlib.sha256(series.read_bytes()).digest())
            destination = folder / "session"
            for options in (("--resume", destination), ("--fixtures", destination), ("--lineup", "2")):
                with self.subTest(options=options):
                    with background_client("--series", *options, stderr=subprocess.PIPE) as process:
                        _, error = process.communicate(timeout=10)
                        self.assertEqual(process.returncode, 1)
                        self.assertIn(b"--series", error)
                        self.assertFalse(destination.exists())

    def test_series_recording_is_self_contained(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            log = folder / "series.txt"
            with background_client("--series", "--half-seconds", "5", "--input-log", log) as process:
                contents = wait_for_recording(process, log, 2)
                header, row, *_ = contents.splitlines()
                self.assertEqual(header, b"CMJPRACTICE12 5 1 0 3 0 0 0")
                self.assertEqual(row.split()[-4:], [b"1", b"0", b"0", b"0"])
            frame = folder / "series-replay.bmp"
            completed = subprocess.run(
                [BINARY, *PREFIX, "--watch", log, "--at-tick", "1", "--render-check", frame],
                capture_output=True, timeout=15,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr)
            self.assertEqual(frame.read_bytes()[:2], b"BM")

    def test_custom_series_recording_embeds_the_schedule(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixture = folder / "fixture 試合.txt"
            fixture.write_bytes(FIXTURE)
            schedule = folder / "schedule 試合.series"
            schedule.write_text(
                f"CAPTAIN_SERIES1\nfixture {fixture.name}\nbuiltin 3\n", encoding="utf-8",
            )
            log = folder / "series.txt"
            with background_client("--schedule", schedule, "--half-seconds", "5", "--input-log", log) as process:
                contents = wait_for_recording(process, log, 10)
                self.assertTrue(contents.startswith(b"CMJPRACTICE12 5 0 0 2 0 0 0\n" + FIXTURE))
                self.assertIn(b"CAPTAIN_FIXTURE1\nQuarry\nVale\n", contents)
            fixture.unlink()
            schedule.unlink()
            frame = folder / "custom-series-replay.bmp"
            completed = subprocess.run(
                [BINARY, *PREFIX, "--watch", log, "--at-tick", "1", "--render-check", frame],
                capture_output=True, timeout=15,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr)
            self.assertEqual(frame.read_bytes()[:2], b"BM")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_selects_a_prepared_series_in_setup(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            schedules = folder / "Schedules"
            schedules.mkdir()
            (schedules / "a-broken.series").write_text(
                "CAPTAIN_SERIES1\nfixture absent.txt\nbuiltin 2\n", encoding="utf-8",
            )
            (schedules / "b-試合.series").write_text(
                "CAPTAIN_SERIES1\nbuiltin 3\nbuiltin 1\n", encoding="utf-8",
            )
            log = folder / "chosen.txt"
            with background_client("--schedules", schedules, "--half-seconds", "5", "--input-log", log) as process:
                user, window = win32_practice_window(process)

                def key(value):
                    self.assertTrue(user.PostMessageW(window, 0x100, value, 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, value, 0))

                key(0x27)
                key(ord("Z"))
                time.sleep(0.2)
                self.assertIsNone(process.poll())
                self.assertFalse(log.exists())
                key(0x27)
                key(ord("Z"))
                captured = wait_for_recording(process, log, 10)
                self.assertTrue(captured.startswith(b"CMJPRACTICE12 5 0 0 2 0 0 0\nCAPTAIN_FIXTURE1\nQuarry\nVale\n"))
                self.assertEqual(captured.splitlines()[9].split()[2], b"0")
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)

    def test_series_setup_finds_only_series_saves(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            saves = folder / "saves"
            saves.mkdir()
            (saves / "practice-single.cmjpractice").write_bytes(KICKOFF)
            before = folder / "no-series.bmp"
            after = folder / "with-series.bmp"
            for frame in (before, after):
                completed = subprocess.run(
                    [BINARY, *PREFIX, "--series", "--save-directory", saves, "--render-check", frame],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(completed.returncode, 0, completed.stderr)
                if frame == before:
                    self.assertFalse((saves / "series").exists())
                    (saves / "series").mkdir()
                    (saves / "series" / "practice-series.cmjpractice").write_bytes(b"CMJPRACTICE4 5 0\n")
            self.assertNotEqual(hashlib.sha256(before.read_bytes()).digest(),
                                hashlib.sha256(after.read_bytes()).digest())

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_switches_to_series_and_continues_its_save(self):
        with tempfile.TemporaryDirectory() as directory:
            saves = Path(directory)
            series = saves / "series"
            series.mkdir()
            single_save = saves / "practice-single.cmjpractice"
            series_save = series / "practice-series.cmjpractice"
            single_save.write_bytes(KICKOFF)
            original = b"CMJPRACTICE4 5 0\n"
            series_save.write_bytes(original)
            with background_client("--setup", "--save-directory", saves) as process:
                user, window = win32_practice_window(process)
                for value in (0x26, 0x26, 0x27, 0x28, ord("Z")):
                    self.assertTrue(user.PostMessageW(window, 0x100, value, 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, value, 0))
                deadline = time.monotonic() + 5
                continued = None
                while time.monotonic() < deadline:
                    continued = next((path for path in series.glob("practice-*.cmjpractice")
                                      if path != series_save), None)
                    if continued is not None:
                        break
                    time.sleep(0.025)
                self.assertIsNotNone(continued)
                self.assertEqual(wait_for_recording(process, continued, 1), original)
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)
            self.assertEqual(list(saves.glob("practice-*.cmjpractice")), [single_save])
            self.assertEqual(series_save.read_bytes(), original)

    def test_setup_offers_to_continue_a_saved_match(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            saves = folder / "saved"
            before = folder / "before.bmp"
            after = folder / "after.bmp"
            for frame in (before, after):
                completed = subprocess.run(
                    [BINARY, *PREFIX, "--save-directory", saves, "--render-check", frame],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(completed.returncode, 0, completed.stderr)
                if frame == before:
                    self.assertFalse(saves.exists())
                    saves.mkdir()
                    (saves / "practice-sample.cmjpractice").write_bytes(KICKOFF)
            self.assertNotEqual(hashlib.sha256(before.read_bytes()).digest(),
                                hashlib.sha256(after.read_bytes()).digest())
            self.assertEqual(len(list(saves.iterdir())), 1)

    @unittest.skipIf(PREFIX, "Requires the SDL window")
    def test_touch_controls_fit_the_rendered_canvas(self):
        with tempfile.TemporaryDirectory() as directory:
            frame = Path(directory) / "touch.bmp"
            completed = subprocess.run(
                [BINARY, "--setup", "--touch-controls", "--render-check", frame],
                capture_output=True, timeout=15,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr)
            image = frame.read_bytes()
            self.assertEqual(struct.unpack_from("<ii", image, 18), (1152, 764))
            self.assertEqual(bitmap_rgb(image, 50, 680), (245, 247, 235))
            self.assertEqual(bitmap_rgb(image, 8, 730), (17, 36, 48))

    @unittest.skipUnless(os.environ.get("CAPTAIN_TEST_SDL_UNICODE") and not PREFIX, "Requires SDL Unicode")
    def test_localized_sdl_mirrors_the_arabic_hud(self):
        with tempfile.TemporaryDirectory() as directory:
            frames = {}
            for language in ("en", "ar", "ja"):
                path = Path(directory) / f"locale-{language}.bmp"
                result = subprocess.run(
                    [BINARY, "--language", language, "--pass-challenge", "2", "--render-check", path],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                frames[language] = path.read_bytes()
            grass = (39, 113, 77)
            self.assertEqual(bitmap_rgb(frames["en"], 50, 310), grass)
            self.assertEqual(bitmap_rgb(frames["ja"], 50, 310), grass)
            self.assertNotEqual(bitmap_rgb(frames["ar"], 50, 310), grass)
            self.assertEqual(bitmap_rgb(frames["ar"], 373, 310), grass)
            self.assertNotEqual(hashlib.sha256(frames["ja"]).digest(), hashlib.sha256(frames["en"]).digest())

    @unittest.skipUnless(os.environ.get("CAPTAIN_TEST_SDL_UNICODE") and sys.platform.startswith("linux"),
                         "Requires Linux SDL Unicode and Fontconfig")
    def test_localized_sdl_reports_missing_system_fonts(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fonts = folder / "fonts"
            fonts.mkdir()
            config = folder / "fonts.conf"
            config.write_text(f'<?xml version="1.0"?>\n<fontconfig><dir>{fonts}</dir></fontconfig>\n',
                              encoding="utf-8")
            path = folder / "missing.bmp"
            result = subprocess.run(
                [BINARY, "--language", "ar", "--render-check", path],
                env=dict(os.environ, FONTCONFIG_FILE=str(config)), capture_output=True, timeout=15,
            )
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"Arabic system font", result.stderr)
            self.assertFalse(path.exists())

    def test_aspect_preserves_pass_defense_clock_and_result(self):
        root = Path(__file__).resolve().parents[2]
        sys.path.insert(0, str(root / "tools"))
        try:
            from check_practice_replica_sync import connect, relay_session
        finally:
            sys.path.pop(0)

        lab = BINARY.with_name("captain-match-lab" + BINARY.suffix)
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            seed, host = folder / "kickoff.txt", folder / "host.txt"
            fixture = (root / "examples/practice-fixtures/bay-grove.txt").read_text(encoding="ascii")
            seed.write_bytes(b"CMJPRACTICE12 5 0 0 0 7 0 1\n" + fixture.encode("ascii"))
            # Pass, lose possession, tackle, advance, then shoot into the top lane.
            confirm, menu, right, up = 128, 64, 1, 8
            home_keys = {1: confirm, 2: menu, 3: confirm, 4: confirm, 10: menu,
                         **dict.fromkeys(range(11, 17), right),
                         17: menu, 18: right, 19: confirm, 20: up, 21: confirm}
            restarts = {29, 111, 112}
            commands = []
            for tick in range(1, 213):
                away = confirm if tick in restarts else 0
                home = home_keys.get(tick, away)
                commands.append(f"step {tick} {home} {home} {away} {away}\n")
            subprocess.run([lab, "--practice-replica", seed, "--input-log", host],
                           input="".join(commands).encode("ascii"), capture_output=True, check=True, timeout=10)

            reference = host.read_bytes().splitlines()
            header_lines = len(seed.read_bytes().splitlines())
            rows = [list(map(int, row.split())) for row in reference[header_lines:]]
            self.assertEqual(len(rows), 212)
            self.assertEqual(rows[3][4], 4)                 # Ball in flight.
            self.assertEqual(rows[8][4:6], [1, 1])         # Away intercepts.
            self.assertEqual(rows[9][4:6], [1, 2])         # Home tackles.
            self.assertEqual(rows[27][8:10], [1, 0])       # Home scores.
            self.assertEqual(rows[109][4:8], [5, 0, 1, 0]) # Halftime.
            self.assertEqual(rows[211][4:10], [6, 0, 2, 0, 1, 0])

            # Each window joins at kickoff and replays the host's confirmed inputs.
            # Comparing every row also checks player coordinates, ball flight and possession.
            with connect(lab, host, tick="latest") as engine, relay_session(engine) as address:
                for aspect, seat in (("4:3", "home"), ("16:9", "away")):
                    with self.subTest(aspect=aspect):
                        log, image = folder / f"{seat}.txt", folder / f"{seat}.bmp"
                        with background_client("--resume", seed, f"--loopback-{seat}", str(address[1]),
                                               "--aspect", aspect, "--input-log", log) as client:
                            contents = wait_for_recording(client, log, len(reference))
                            self.assertEqual(contents.splitlines()[:len(reference)], reference)
                        result = subprocess.run(
                            [BINARY, *PREFIX, "--watch", log, "--at-tick", "212",
                             "--aspect", aspect, "--render-check", image],
                            env=dict(os.environ, SDL_VIDEODRIVER="dummy"), capture_output=True, timeout=10)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        width, height = struct.unpack_from("<ii", image.read_bytes(), 18)
                        columns, lines = map(int, aspect.split(":"))
                        self.assertEqual(width * lines, abs(height) * columns)

    def test_renders_two_recorded_ticks(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            recording = folder / "replay 試合.txt"
            recording.write_bytes(KICKOFF)
            frames = []
            for tick in range(2):
                frame = folder / f"tick-試合-{tick}.bmp"
                completed = subprocess.run(
                    [BINARY, *PREFIX, "--watch", recording, "--at-tick", str(tick),
                     "--render-check", frame],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(completed.returncode, 0, completed.stderr)
                bitmap = frame.read_bytes()
                self.assertEqual(bitmap[:2], b"BM")
                dimensions = struct.unpack_from("<ii", bitmap, 18)
                self.assertGreaterEqual(dimensions[0], 640)
                self.assertGreaterEqual(abs(dimensions[1]), 400)
                frames.append(hashlib.sha256(bitmap).hexdigest())
            self.assertNotEqual(*frames)

    def test_recording_starts_with_new_ticks(self):
        with tempfile.TemporaryDirectory() as directory:
            recording = Path(directory) / "new-試合.txt"
            with background_client("--half-seconds", "5", "--lineup", "3", "--input-log", recording) as process:
                contents = wait_for_recording(process, recording, 3)
                header, first, second, *_ = contents.splitlines()
                self.assertEqual(header, b"CMJPRACTICE12 5 3 0 0 0 0 0")
                self.assertEqual(first, second)
                self.assertEqual(first.split()[:8], [b"0", b"0", b"0", b"0", b"1", b"100", b"0", b"0"])

    def test_custom_fixture_is_saved_inside_the_recording(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixture = folder / "fixture 試合.txt"
            fixture.write_bytes(FIXTURE)
            recording = folder / "custom.txt"
            with background_client("--fixture", fixture, "--half-seconds", "5", "--input-log", recording) as process:
                received = wait_for_recording(process, recording, 6)
                header = b"CMJPRACTICE12 5 0 0 0 0 0 0\n" + FIXTURE
                self.assertTrue(received.startswith(header))
                row = received[len(header):].splitlines()[0].split()
                self.assertEqual(list(map(int, row[14:26])), [80, 48, 37, 21, 116, 65, 118, 38, 131, 18, 140, 81])

            fixture.unlink()
            frame = folder / "imported.bmp"
            process = subprocess.run(
                [BINARY, *PREFIX, "--watch", recording, "--at-tick", "1", "--render-check", frame],
                capture_output=True, timeout=15,
            )
            self.assertEqual(process.returncode, 0, process.stderr)
            self.assertEqual(frame.read_bytes()[:2], b"BM")

    def test_custom_matchup_shows_the_end_of_long_names(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            formation = FIXTURE.splitlines()[-1]
            languages = ((), ("--language", "ar")) if PREFIX else ((),)
            for language in languages:
                frames = []
                for ending in (b"A", b"B"):
                    fixture = folder / "long.txt"
                    fixture.write_bytes(b"CAPTAIN_FIXTURE1\n" + b"W"*24 + b"\n" + b"W"*23 + ending
                                        + b"\n" + formation + b"\n")
                    frame = folder / f"long-{len(language)}-{ending.decode()}.bmp"
                    result = subprocess.run(
                        [BINARY, *PREFIX, "--fixture", fixture, *language, "--render-check", frame],
                        capture_output=True, timeout=15,
                    )
                    self.assertEqual(result.returncode, 0, result.stderr)
                    frames.append(hashlib.sha256(frame.read_bytes()).hexdigest())
                self.assertNotEqual(*frames)

    def test_fixture_challenge_records_its_goal_and_initial_progress(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixture = folder / "fixture.txt"
            fixture.write_bytes(FIXTURE)
            recording = folder / "challenge.txt"
            with background_client(
                "--fixture", fixture, "--half-seconds", "5", "--pass-challenge", "2", "--input-log", recording,
            ) as process:
                received = wait_for_recording(process, recording, 7)
                header = b"CMJPRACTICE12 5 0 2 0 0 0 0\n" + FIXTURE
                self.assertTrue(received.startswith(header))
                first = received[len(header):].splitlines()[0].split()
                self.assertEqual(first[-2:], [b"0", b"0"])
            watch_frame = folder / "challenge.bmp"
            result = subprocess.run(
                [BINARY, *PREFIX, "--watch", recording, "--at-tick", "0", "--render-check", watch_frame],
                capture_output=True, timeout=15,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(watch_frame.read_bytes()[:2], b"BM")

    def test_signed_challenge_value_is_rejected_without_rendering(self):
        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory) / "invalid.bmp"
            options = {}
            if PREFIX:
                options["startupinfo"] = subprocess.STARTUPINFO(
                    dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0,
                )
            result = subprocess.run(
                [BINARY, *PREFIX, "--pass-challenge", " -18446744073709551615", "--render-check", target],
                capture_output=True, timeout=10, **options,
            )
            self.assertEqual(result.returncode, 1)
            self.assertFalse(target.exists())

    def test_invalid_catalog_leaves_the_recording_path_available(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            invalid = folder / "broken-試合.txt"
            invalid.write_bytes(b"CAPTAIN_FIXTURE1\nMissing the opponent and positions\n")
            target = folder / "future-recording.txt"
            options = {}
            if PREFIX:
                options["startupinfo"] = subprocess.STARTUPINFO(
                    dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0,
                )
            result = subprocess.run(
                [BINARY, *PREFIX, "--fixtures", folder, "--input-log", target],
                capture_output=True, timeout=10, **options,
            )
            self.assertEqual(result.returncode, 1)
            self.assertIn("broken-試合.txt".encode(), result.stderr)
            self.assertFalse(target.exists())

    def test_custom_matchup_draws_name_punctuation(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            frames = []
            for index, name in enumerate((b"A+B", b"A B")):
                fixture = folder / "punctuation.txt"
                fixture.write_bytes(FIXTURE.replace(b"Lighthouse", name))
                frame = folder / f"punctuation-{index}.bmp"
                result = subprocess.run(
                    [BINARY, *PREFIX, "--fixture", fixture, "--render-check", frame],
                    capture_output=True, timeout=15,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                frames.append(hashlib.sha256(frame.read_bytes()).hexdigest())
            self.assertNotEqual(*frames)

    def test_continuation_copies_only_the_validated_prefix(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            source = folder / "recording.txt"
            new_log = folder / "continuation.txt"
            wanted = KICKOFF.replace(b"\n", b"\r\n")
            original = wanted + b"128 "
            source.write_bytes(original)
            with background_client("--resume", source, "--at-tick", "1", "--input-log", new_log) as process:
                self.assertEqual(wait_for_recording(process, new_log, 2), wanted)
            self.assertEqual(source.read_bytes(), original)

    @unittest.skipIf(PREFIX, "The SDL backend selects its video driver at startup")
    def test_failed_sdl_start_leaves_log_destination_available(self):
        with tempfile.TemporaryDirectory() as directory:
            destination = Path(directory) / "new.txt"
            result = subprocess.run(
                [BINARY, "--input-log", destination],
                env=dict(os.environ, SDL_VIDEODRIVER="invalid-practice-test-driver"),
                capture_output=True, timeout=10,
            )
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"Cannot start SDL", result.stderr)
            self.assertFalse(destination.exists())

    def test_setup_does_not_start_recording_before_confirmation(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            destination = folder / "match.txt"
            with background_client("--setup", "--input-log", destination) as process:
                time.sleep(0.25)
                self.assertIsNone(process.poll())
                self.assertFalse(destination.exists())
            frame = folder / "setup.bmp"
            result = subprocess.run(
                [BINARY, *PREFIX, "--setup", "--lineup", "3", "--half-seconds", "10", "--render-check", frame],
                capture_output=True, timeout=10,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(frame.read_bytes()[:2], b"BM")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_continues_the_last_saved_match_in_setup(self):
        with tempfile.TemporaryDirectory() as directory:
            saves = Path(directory) / "saved 試合"
            with background_client("--save-directory", saves, "--half-seconds", "5", "--lineup", "3") as process:
                user, window = win32_practice_window(process)

                def key(value):
                    self.assertTrue(user.PostMessageW(window, 0x100, value, 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, value, 0))

                def new_save(other=None):
                    deadline = time.monotonic() + 5
                    while time.monotonic() < deadline:
                        files = [path for path in saves.glob("practice-*.cmjpractice") if path != other]
                        if files:
                            return files[0]
                        time.sleep(0.02)
                    self.fail("Practice save did not appear")

                key(ord("Z"))
                original = new_save()
                first = wait_for_recording(process, original, 1)
                self.assertEqual(first, b"CMJPRACTICE12 5 3 0 0 0 0 0\n")
                time.sleep(0.25)
                self.assertEqual(original.read_bytes(), first)
                key(ord("Z"))
                wait_for_recording(process, original, 2)
                key(ord("X"))
                for _ in range(60):
                    if original.read_bytes().splitlines()[-1].split()[2] == b"2":
                        break
                    time.sleep(0.035)
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)

            prior = original.read_bytes()
            self.assertEqual(prior.splitlines()[-1].split()[2], b"2")
            original.write_bytes(prior + b"128 ")
            with background_client("--save-directory", saves) as process:
                user, window = win32_practice_window(process)
                key(0x26)  # Up from the first setting selects the saved match.
                key(ord("Z"))
                continued = new_save(original)
                self.assertEqual(wait_for_recording(process, continued, prior.count(b"\n")), prior)
                key(ord("Z"))
                time.sleep(0.25)
                self.assertEqual(continued.read_bytes(), prior)
                key(0x20)
                key(ord("Z"))
                resumed = wait_for_recording(process, continued, prior.count(b"\n") + 1)
                self.assertEqual(resumed.splitlines()[-1].split()[2], b"3")
                self.assertTrue(user.PostMessageW(window, 0x10, 0, 0))
                self.assertEqual(process.wait(timeout=5), 0)
            self.assertEqual(original.read_bytes(), prior + b"128 ")

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_setup_applies_settings_and_requires_a_new_kickoff_press(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "selected.txt"
            with background_client("--setup", "--input-log", log) as process:
                user, window = win32_practice_window(process)

                def message(kind, key, flags=0):
                    self.assertTrue(user.PostMessageW(window, kind, key, flags))

                # Select lineup 3, 20-second halves, Arabic, and the restart rules.
                for arrow in (0x25, 0x28, 0x25, 0x28, 0x27, 0x28, 0x28, 0x25, 0x25):
                    message(0x100, arrow)
                    message(0x101, arrow)

                title = ctypes.create_unicode_buffer(128)
                deadline = time.monotonic() + 2
                while time.monotonic() < deadline:
                    user.GetWindowTextW(window, title, len(title))
                    if title.value == "مباراة تدريبية":
                        break
                    time.sleep(0.025)
                self.assertEqual(title.value, "مباراة تدريبية")
                self.assertFalse(log.exists())

                message(0x100, ord("Z"))
                initial = wait_for_recording(process, log, 2)
                self.assertEqual(initial.splitlines()[0], b"CMJPRACTICE12 20 3 0 0 2 0 0")
                message(0x100, ord("Z"), 1 << 30)  # Repeat while the start key is held.
                rows = wait_for_recording(process, log, 4).splitlines()
                self.assertEqual([row.split()[2] for row in rows[1:]], [b"0"] * (len(rows) - 1))

                message(0x101, ord("Z"))
                message(0x100, ord("Z"))
                message(0x101, ord("Z"))
                start = wait_for_recording(process, log, len(rows) + 3)
                self.assertEqual(start.splitlines()[-1].split()[2], b"1")
                message(0x100, 0x1B)
                self.assertEqual(process.wait(timeout=5), 0)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_challenge_counts_a_confirmed_pass(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixture = folder / "fixture.txt"
            fixture.write_bytes(FIXTURE)
            log = folder / "challenge.txt"
            with background_client(
                "--fixture", fixture, "--half-seconds", "5", "--pass-challenge", "1", "--input-log", log,
            ) as process:
                user, window = win32_practice_window(process)
                wait_for_recording(process, log, 6)
                for key in (ord("Z"), ord("X"), ord("Z"), 0x27, ord("Z")):
                    self.assertTrue(user.PostMessageW(window, 0x100, key, 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, key, 0))
                    time.sleep(0.11)
                contents = wait_for_recording(process, log, 28).splitlines()
                rows = [list(map(int, line.split())) for line in contents[5:]]
                self.assertIn([1, 1], [row[-2:] for row in rows])
                first_completion = next(row for row in rows if row[-2:] == [1, 1])
                self.assertEqual(first_completion[8], 2)
                self.assertTrue(user.PostMessageW(window, 0x100, 0x1B, 0))
                self.assertEqual(process.wait(timeout=5), 0)

    @unittest.skipUnless(sys.platform == "win32" and PREFIX, "Requires the Win32 practice window")
    def test_win32_selects_imported_matchup_and_challenge_from_the_menu(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            fixtures = folder / "試合"
            fixtures.mkdir()
            (fixtures / "z-light.txt").write_bytes(FIXTURE)
            foundry = FIXTURE.replace(b"Lighthouse", b"Foundry").replace(b"Orchard", b"Meadow")
            (fixtures / "a-foundry.txt").write_bytes(foundry)
            log = folder / "catalog-choice.txt"
            with background_client("--fixtures", fixtures, "--lineup", "3", "--half-seconds", "5",
                                   "--input-log", log) as process:
                user, window = win32_practice_window(process)
                self.assertFalse(log.exists())
                # Right chooses first imported fixture. Three Downs select the challenge row.
                for key in (0x27, 0x28, 0x28, 0x28, 0x27, 0x27, ord("Z")):
                    self.assertTrue(user.PostMessageW(window, 0x100, key, 0))
                    self.assertTrue(user.PostMessageW(window, 0x101, key, 0))
                captured = wait_for_recording(process, log, 6)
                self.assertTrue(captured.startswith(b"CMJPRACTICE12 5 0 2 0 0 0 0\n" + foundry))
                self.assertTrue(user.PostMessageW(window, 0x100, 0x1B, 0))
                self.assertEqual(process.wait(timeout=5), 0)

    @unittest.skipUnless(sys.platform.startswith("linux"), "Requires Linux file size limits")
    def test_linux_short_write_keeps_the_committed_recording(self):
        import resource
        import signal

        header, *rows = KICKOFF.splitlines(keepends=True)
        self.assertEqual(header, b"CMJPRACTICE1 5 2\n")
        lines = [b"CMJPRACTICE12 5 2 0 0 0 0 0\n", *rows]
        neutral_tick = b"0 0 " + lines[1].split(b" ", 2)[2].replace(b"1 0 1", b"0 0 1", 1)
        valid = lines[0] + neutral_tick
        limit = len(valid) + 12

        def restrict_child():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))

        with tempfile.TemporaryDirectory() as directory:
            destination = Path(directory) / "limited.txt"
            with background_client(
                "--half-seconds", "5", "--lineup", "2", "--input-log", destination,
                preexec_fn=restrict_child,
            ) as process:
                wait_for_recording(process, destination, 2)
                time.sleep(0.25)
                self.assertIsNone(process.poll())
                self.assertEqual(destination.read_bytes(), valid)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
