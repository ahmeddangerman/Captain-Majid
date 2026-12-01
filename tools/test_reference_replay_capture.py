"""Exercise replay comparison failure capture using synthetic frame states."""
import contextlib
import hashlib
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
from unittest import mock


CHECKER = Path(__file__).with_name('test_reference_replay.py')
spec = importlib.util.spec_from_file_location('reference_replay_checker', CHECKER)
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


class FakeProcess:
    def __init__(self, command, frames, **_kwargs):
        self.stdout = io.BytesIO(b''.join(frames))
        self.returncode = None
        result = Path(command[command.index('--result-state') + 1])
        result.write_bytes(frames[-1])

    def poll(self):
        return self.returncode

    def kill(self):
        self.returncode = -9

    def wait(self):
        if self.returncode is None:
            self.returncode = 0
        return self.returncode


class ReplayCaptureTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='reference-replay-capture-')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.private = self.root / 'private-analysis'
        self.private.mkdir()
        self.start = b'start'
        self.frames = [b'one!!', b'two!!', b'three']
        self.state = self.root / 'initial.state'
        self.state.write_bytes(self.start)
        self.inputs = self.root / 'inputs.txt'
        self.inputs.write_text('0\n0\n0\n')
        self.expected = self.root / 'hashes.bin'
        self.expected.write_bytes(b''.join(hashlib.sha256(x).digest() for x in self.frames))
        self.dest = self.private / 'capture'

    def run_checker(self, frames, destination=None):
        args = ['checker', '--exe', 'fake-host', '--core', 'fake-core', '--rom', 'fake-rom',
                '--state', str(self.state), '--inputs', str(self.inputs),
                '--expected-hashes', str(self.expected)]
        if destination is not None:
            args.extend(['--capture-mismatch', str(destination)])
        with mock.patch.object(checker, 'PRIVATE_ROOT', self.private, create=True), \
             mock.patch.object(checker.subprocess, 'Popen', side_effect=lambda cmd, **kw: FakeProcess(cmd, frames, **kw)), \
             mock.patch('sys.argv', args), contextlib.redirect_stdout(io.StringIO()):
            checker.main()

    def test_success_leaves_capture_absent(self):
        self.run_checker(self.frames, self.dest)
        self.assertFalse(self.dest.exists())

    def test_mismatch_without_capture_still_fails(self):
        with self.assertRaisesRegex(AssertionError, 'State differs at frame 2'):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]])
        self.assertEqual(list(self.private.iterdir()), [])

    def test_later_mismatch_captures_both_states_and_frame(self):
        with self.assertRaisesRegex(AssertionError, 'State differs at frame 2'):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]], self.dest)
        self.assertEqual((self.dest / 'previous.state').read_bytes(), self.frames[0])
        self.assertEqual((self.dest / 'mismatch.state').read_bytes(), b'wrong')
        self.assertEqual((self.dest / 'frame.txt').read_text().strip(), '2')

    def test_first_frame_uses_initial_state(self):
        with self.assertRaisesRegex(AssertionError, 'State differs at frame 1'):
            self.run_checker([b'wrong', self.frames[1], self.frames[2]], self.dest)
        self.assertEqual((self.dest / 'previous.state').read_bytes(), self.start)

    def test_existing_destination_is_preserved(self):
        self.dest.mkdir()
        marker = self.dest / 'existing.txt'
        marker.write_text('preserve')
        with self.assertRaisesRegex(AssertionError, 'State differs at frame 2'):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]], self.dest)
        self.assertEqual(marker.read_text(), 'preserve')
        self.assertEqual([x.name for x in self.dest.iterdir()], ['existing.txt'])

    def test_destination_outside_private_analysis_is_rejected(self):
        outside = self.root / 'outside'
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]], outside)
        self.assertFalse(outside.exists())

    def test_private_root_itself_is_not_a_capture_directory(self):
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]], self.private)
        self.assertEqual(list(self.private.iterdir()), [])

    def test_missing_capture_parent_reports_mismatch(self):
        destination = self.private / 'missing-parent' / 'capture'
        with self.assertRaisesRegex(AssertionError, 'State differs at frame 2; evidence capture failed'):
            self.run_checker([self.frames[0], b'wrong', self.frames[2]], destination)
        self.assertFalse(destination.exists())


if __name__ == '__main__':
    unittest.main()
