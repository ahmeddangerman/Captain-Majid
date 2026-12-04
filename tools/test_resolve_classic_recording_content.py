"""Content selection tests use synthetic bytes, never private game data."""
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).with_name('resolve_classic_recording_content.ps1')
POWERSHELL = shutil.which('powershell.exe')


def identity(*parts):
    data = b'CMJCONTENT1'
    for part in parts:
        data += b'\1' + struct.pack('<Q', len(part)) + part
    return hashlib.sha256(data).digest()


@unittest.skipUnless(POWERSHELL, 'Windows PowerShell is required')
class RecordingContent(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='Classic content [test] ')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.content = self.root / 'content [packs]'
        self.content.mkdir()
        self.recording = self.root / 'recording [one]'
        self.recording.mkdir()
        self.old = b'CMJSHOTl synthetic original content'
        self.new = b'CMJSHOTm synthetic additional content'
        self.old_path = self.content / 'field-ai-l-20261121.cmjpack'
        self.new_path = self.content / 'field-ai-m-test.cmjpack'
        self.old_path.write_bytes(self.old)
        self.new_path.write_bytes(self.new)
        self.distance = self.root / 'distance.bin'
        self.velocity = self.root / 'velocity.bin'
        self.distance.write_bytes(b'synthetic distance')
        self.velocity.write_bytes(b'synthetic velocity')

    def save(self, pack, version=20):
        payload = identity(pack, self.distance.read_bytes(), self.velocity.read_bytes()) + b'synthetic state'
        # The native reader owns CRC and complete state validation. This helper
        # only reads a structurally bounded declared identity to select content.
        header = b'CMJMATCH' + bytes([version]) + struct.pack('<II', len(payload), 0)
        (self.recording / 'start.cmjmatch').write_bytes(header + payload)

    def run_resolver(self):
        return subprocess.run([POWERSHELL, '-NoProfile', '-NonInteractive', '-File', str(SCRIPT),
            '-Recording', str(self.recording), '-Content', str(self.content),
            '-Distance', str(self.distance), '-Velocity', str(self.velocity)],
            capture_output=True, text=True, timeout=20)

    def test_selects_new_pack_by_identity(self):
        self.save(self.new)
        result = self.run_resolver()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(Path(result.stdout.strip()).samefile(self.new_path))

    def test_keeps_original_pack_for_old_recording(self):
        self.save(self.old, version=19)
        result = self.run_resolver()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(Path(result.stdout.strip()).samefile(self.old_path))

    def test_rejects_missing_content(self):
        self.save(b'content not available')
        result = self.run_resolver()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('No available content pack matches', result.stderr)

    def test_rejects_short_header(self):
        (self.recording / 'start.cmjmatch').write_bytes(b'CMJMATCH')
        result = self.run_resolver()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Invalid recording header', result.stderr)

    def test_rejects_truncated_payload(self):
        self.save(self.new)
        path = self.recording / 'start.cmjmatch'
        path.write_bytes(path.read_bytes()[:-1])
        result = self.run_resolver()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Invalid recording header', result.stderr)

    def test_accepts_version_21(self):
        self.save(self.new, version=21)
        result = self.run_resolver()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(Path(result.stdout.strip()).samefile(self.new_path))

    def test_rejects_unsupported_version(self):
        for version in (22, 255):
            self.save(self.new, version=version)
            result = self.run_resolver()
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('Invalid recording header', result.stderr)


if __name__ == '__main__':
    unittest.main()
