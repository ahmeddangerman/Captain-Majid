"""Verify portable Classic window startup with generated, redistributable data."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from check_match_window_checkpoint import synthetic_pack


def main():
    window, lab, fixture_generator, presentation_checks = (Path(arg).resolve() for arg in sys.argv[1:])
    env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)

        def run(*args, expected_error=None):
            result = subprocess.run(args, cwd=work, capture_output=True, text=True, env=env, timeout=15)
            if expected_error is None:
                assert result.returncode == 0, (result.returncode, result.stderr)
            else:
                assert result.returncode != 0 and expected_error in result.stderr, result.stderr

        pack = work / "fixture.cmjpack"
        pack.write_bytes(synthetic_pack())
        run(fixture_generator, "--write-synthetic-session", "start.cmjsession")
        run(lab, pack, "start.cmjsession", "--demo", "4", "1", "--save", "resume.cmjmatch")
        saved = (work / "resume.cmjmatch").read_bytes()
        run(presentation_checks, pack, work / "resume.cmjmatch")
        for aspect in ("4:3", "16:9"):
            number = aspect.split(":")[0]
            frame = work / f"view-{number}.bmp"
            run(window, pack, "--resume", "resume.cmjmatch", "--aspect", aspect, "--render-check", frame)
            bitmap = frame.read_bytes()
            assert bitmap.startswith(b"BM")
            width = int.from_bytes(bitmap[18:22], "little")
            height = abs(int.from_bytes(bitmap[22:26], "little", signed=True))
            aspect_width, aspect_height = map(int, aspect.split(":"))
            assert width * aspect_height == height * aspect_width, (width, height, aspect)
            frame.write_bytes(b"Existing player screenshot")
            run(window, pack, "--resume", "resume.cmjmatch", "--aspect", aspect, "--render-check", frame,
                expected_error="new file")
            assert frame.read_bytes() == b"Existing player screenshot"
        run(window, pack, "--resume", "resume.cmjmatch", "--seed", "1", expected_error="seed")
        run(window, pack, "--resume", "resume.cmjmatch", "--aspect", "2:1", expected_error="4:3 or 16:9")
        run(window, pack, "--resume", "resume.cmjmatch", "--camera", "ortho", expected_error="fit or follow")

        ar_frame = work / "view-ar.bmp"
        ja_frame = work / "view-ja.bmp"
        follow_frame = work / "view-follow.bmp"
        run(window, pack, "--resume", "resume.cmjmatch", "--lang", "ar", "--render-check", ar_frame)
        run(window, pack, "--resume", "resume.cmjmatch", "--lang", "ja", "--render-check", ja_frame)
        run(window, pack, "--resume", "resume.cmjmatch", "--camera", "follow", "--socd", "--no-audio", "--render-check", follow_frame)
        ar_bytes = ar_frame.read_bytes()
        ja_bytes = ja_frame.read_bytes()
        assert ar_bytes.startswith(b"BM") and ja_bytes.startswith(b"BM")
        assert follow_frame.read_bytes().startswith(b"BM")
        assert ar_bytes != (work / "view-4.bmp").read_bytes()
        assert ja_bytes != (work / "view-4.bmp").read_bytes()

        replay = work / "recording"
        replay.mkdir()
        run(fixture_generator, "--write-synthetic-pass-target", "replay.cmjsession")
        run(lab, pack, "replay.cmjsession", "--demo", "4", "1", "--save", replay / "start.cmjmatch")
        replay_start = (replay / "start.cmjmatch").read_bytes()
        inputs = replay / "inputs.tsv"
        header = "sequence\theld\tpressed\tphase\tclock\towner\n"
        inputs.write_text(header, encoding="ascii")
        run(window, pack, "--watch", replay, "--at-sequence", "1", "--render-check", "replay.bmp")
        assert (work / "replay.bmp").read_bytes().startswith(b"BM")
        assert inputs.read_text(encoding="ascii") == header
        assert (replay / "start.cmjmatch").read_bytes() == replay_start
        run(window, pack, "--watch", replay, "--at-sequence", "0", expected_error="outside the Classic recording")
        inputs.write_text(header + "3\t0\t0\t331\t175\t9\n", encoding="ascii")
        run(window, pack, "--watch", replay, expected_error="Nonconsecutive Classic recording sequence 3")

        pack.write_bytes(synthetic_pack() + b"x")
        run(window, pack, "--resume", "resume.cmjmatch", "--render-check", "wrong.bmp",
            expected_error="identity mismatch")
        assert not (work / "wrong.bmp").exists()
        assert (work / "resume.cmjmatch").read_bytes() == saved


if __name__ == "__main__":
    main()
