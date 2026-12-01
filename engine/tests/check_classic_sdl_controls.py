"""Play a synthetic pass-target checkpoint in real SDL windows on a private X11 display."""

from contextlib import contextmanager
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from check_match_window_checkpoint import synthetic_pack


def wait_for(check, process):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise AssertionError(f"Classic window exited with {process.returncode}: {process.stderr.read()}")
        result = check()
        if result:
            return result
        time.sleep(0.002)
    raise AssertionError("Timed out waiting for the Classic window")


def input_rows(folder):
    path = folder / "inputs.tsv"
    if not path.exists():
        return []
    complete = path.read_text(encoding="ascii").split("\n")[1:-1]
    return [tuple(map(int, line.split())) for line in complete]


def main():
    window, lab, fixtures, xdotool = map(Path, sys.argv[1:])

    def x(*args):
        return subprocess.check_output([xdotool, *args], text=True, timeout=5).strip()

    with tempfile.TemporaryDirectory() as directory:
        base = Path(directory)
        pack, initial = base / "fixture.cmjpack", base / "start.cmjmatch"
        pack.write_bytes(synthetic_pack())
        session = base / "pass.cmjsession"
        subprocess.run([fixtures, "--write-synthetic-pass-target", session], check=True, timeout=5)
        subprocess.run([lab, pack, session, "--demo", "17", "1", "--save", initial], check=True, timeout=5)

        @contextmanager
        def play(save, aspect, folder):
            args = [window, pack, "--resume", save, "--aspect", aspect, "--record", folder]
            with subprocess.Popen(args, stderr=subprocess.PIPE, text=True) as client:
                try:
                    wait_for(lambda: (folder / "start.cmjmatch").exists(), client)
                    handle = x("search", "--onlyvisible", "--pid", str(client.pid), "--name", "^Classic development match$")
                    x("windowfocus", "--sync", handle)
                    geometry = dict(line.split("=") for line in x("getwindowgeometry", "--shell", handle).splitlines())
                    columns, lines = map(int, aspect.split(":"))
                    width, height = int(geometry["WIDTH"]), int(geometry["HEIGHT"])
                    display_width, display_height = map(int, x("getdisplaygeometry").split())
                    assert width * lines == height * columns
                    assert width <= display_width and height <= display_height, (width, height, display_width, display_height)
                    yield client
                    x("key", "--delay", "0", "Escape")
                    assert client.wait(timeout=5) == 0, client.stderr.read()
                    assert (folder / "start.cmjmatch").read_bytes() == save.read_bytes()
                finally:
                    if client.poll() is None:
                        client.terminate()

        def step(client, folder, sequence, button=None):
            if button:
                x("keydown", button)
            def accepted():
                rows = input_rows(folder)
                return rows and rows[-1][0] >= sequence
            wait_for(accepted, client)
            if button:
                x("keyup", button)

        def checkpoint(client, folder, sequence):
            x("key", "--delay", "0", "F5")
            path = folder / f"checkpoint-{sequence}.cmjmatch"
            wait_for(path.exists, client)
            time.sleep(0.12)  # At least two ticks would pass if F5 failed to pause.
            assert input_rows(folder)[-1][0] == sequence

        def finish(client, folder):
            x("key", "--delay", "0", "space")
            step(client, folder, 7, "Left")
            step(client, folder, 8)
            step(client, folder, 9, "z")
            checkpoint(client, folder, 9)

        expected = [(1, 1), (0, 0), (4, 4), (0, 0), (8, 8), (2, 2), (0, 0), (128, 128)]
        for name, aspect in (("standard", "4:3"), ("wide", "16:9")):
            folder = base / name
            with play(initial, aspect, folder) as client:
                x("key", "--delay", "0", "space")
                for sequence, button in enumerate(("Right", None, "Down", None, "Up"), start=2):
                    step(client, folder, sequence, button)
                checkpoint(client, folder, 6)
                finish(client, folder)
            rows = input_rows(folder)
            assert [row[1:3] for row in rows] == expected, rows
            assert [row[3] for row in rows] == [331] * 7 + [332], rows

        for name in ("inputs.tsv", "checkpoint-6.cmjmatch", "end.cmjmatch"):
            assert (base / "standard" / name).read_bytes() == (base / "wide" / name).read_bytes(), name
        for name, opposite in (("standard", "16:9"), ("wide", "4:3")):
            original, reopened = base / name, base / f"{name}-resumed"
            with play(original / "checkpoint-6.cmjmatch", opposite, reopened) as client:
                finish(client, reopened)
            assert input_rows(reopened) == input_rows(original)[-3:]
            assert (reopened / "end.cmjmatch").read_bytes() == (original / "end.cmjmatch").read_bytes()

        collision = base / "staging-collision"
        with play(initial, "4:3", collision):
            temporary = collision / "checkpoint-1.cmjmatch.tmp"
            temporary.write_bytes(b"Existing checkpoint staging file")
            x("key", "--delay", "0", "F5")
        assert temporary.read_bytes() == b"Existing checkpoint staging file"
        assert not (collision / "checkpoint-1.cmjmatch").exists()
        assert (collision / "end.cmjmatch").read_bytes() == initial.read_bytes()

        before = {path.name: path.read_bytes() for path in reopened.iterdir()}
        existing = subprocess.run([window, pack, "--resume", initial, "--record", reopened],
                                  capture_output=True, timeout=5)
        assert existing.returncode != 0 and b"new recording directory" in existing.stderr, existing.stderr
        assert {path.name: path.read_bytes() for path in reopened.iterdir()} == before


if __name__ == "__main__":
    main()
