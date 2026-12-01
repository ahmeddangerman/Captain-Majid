import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


BINARY = Path(sys.argv.pop()).resolve()


class PracticeReplayCommand(unittest.TestCase):
    def test_unicode_recording_path_and_timeline(self):
        with tempfile.TemporaryDirectory() as directory:
            recording = Path(directory) / "مباراة 試合.txt"
            recording.write_bytes(b"CMJPRACTICE1 5 2\r\n")
            completed = subprocess.run(
                [BINARY, "--practice-replay", recording, "--timeline", "--at-tick", "0"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr)
            self.assertIn("Tick 0 | half 1, 100 ticks left | 0-0 | Home kickoff", completed.stdout)
            self.assertIn("Replayed 0 ticks.", completed.stdout)

    def test_rejects_signed_header_without_reporting_a_state(self):
        with tempfile.TemporaryDirectory() as directory:
            recording = Path(directory) / "invalid.txt"
            recording.write_bytes(b"CMJPRACTICE1 -4294967291 2\n")
            completed = subprocess.run(
                [BINARY, "--practice-replay", recording, "--timeline"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(completed.returncode, 1)
            self.assertIn("Invalid practice replay header", completed.stderr)
            self.assertEqual(completed.stdout, "")


if __name__ == "__main__":
    unittest.main()
