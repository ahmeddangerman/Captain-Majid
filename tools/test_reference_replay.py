#!/usr/bin/env python3
"""Compare a local reference-window replay with an existing emulator trace."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import threading

WORKSPACE_ROOT = Path(__file__).resolve().parent.parent
PRIVATE_ROOT = WORKSPACE_ROOT.parent / 'Captain-Majid-analysis'


def capture_mismatch(directory, frame, previous, current):
    """Write a new private evidence directory without replacing existing files."""
    directory.mkdir()
    for name, content in (('previous.state', previous), ('mismatch.state', current),
                          ('frame.txt', f'{frame}\n'.encode('ascii'))):
        with (directory / name).open('xb') as output:
            output.write(content)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'core', 'rom', 'state', 'inputs', 'expected-hashes'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--timeout', type=float, help='Maximum replay time in seconds')
    parser.add_argument('--capture-mismatch', type=Path,
                        help='New evidence directory inside the private Captain-Majid-analysis folder')
    args = parser.parse_args()
    if args.capture_mismatch is not None:
        capture = args.capture_mismatch.resolve()
        private = PRIVATE_ROOT.resolve()
        try:
            relative = capture.relative_to(private)
        except ValueError:
            parser.error('--capture-mismatch must be inside the private analysis folder')
        if not relative.parts:
            parser.error('--capture-mismatch must name a new directory inside the private analysis folder')
        try:
            capture.relative_to(WORKSPACE_ROOT.resolve())
        except ValueError:
            pass
        else:
            parser.error('--capture-mismatch must be outside the project checkout')
        args.capture_mismatch = capture
    frames = len(args.inputs.read_text().splitlines())
    hashes = args.expected_hashes.read_bytes()
    assert frames > 0 and len(hashes) == 32 * frames, 'Expected one SHA-256 per input frame'
    previous = args.state.read_bytes()
    state_size = len(previous)
    assert state_size > 0, 'Expected a nonempty starting state'
    timeout = args.timeout if args.timeout is not None else max(60, frames / 100)
    if timeout <= 0:
        parser.error('--timeout must be positive')
    with tempfile.TemporaryDirectory(prefix='captain-reference-replay-') as directory:
        result_state = Path(directory) / 'end.state'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        with tempfile.TemporaryFile() as diagnostics:
            process = subprocess.Popen([str(args.exe), '--core', str(args.core), '--rom', str(args.rom),
                                        '--save-dir', directory, '--state', str(args.state),
                                        '--replay-input', str(args.inputs), '--result-state', str(result_state),
                                        '--state-trace', '-', '--smoke', str(frames)],
                                       env=env, stdout=subprocess.PIPE, stderr=diagnostics)
            def stop_on_timeout():
                try:
                    process.kill()
                except ProcessLookupError:
                    pass
            timer = threading.Timer(timeout, stop_on_timeout)
            timer.start()
            try:
                assert process.stdout is not None
                stream = process.stdout
                for frame in range(frames):
                    state = stream.read(state_size)
                    if len(state) != state_size:
                        diagnostics.seek(0)
                        raise AssertionError(f'Missing state for frame {frame + 1}: '
                                             + diagnostics.read().decode(errors='replace'))
                    if hashlib.sha256(state).digest() != hashes[frame * 32:frame * 32 + 32]:
                        message = f'State differs at frame {frame + 1}'
                        if args.capture_mismatch is not None:
                            try:
                                capture_mismatch(args.capture_mismatch, frame + 1, previous, state)
                            except OSError as error:
                                raise AssertionError(f'{message}; evidence capture failed: {error}') from error
                        raise AssertionError(message)
                    previous = state
                assert stream.read(1) == b'', 'State trace has unexpected trailing data'
                process.wait()
                diagnostics.seek(0)
                assert process.returncode == 0, (process.returncode, diagnostics.read().decode(errors='replace'))
            finally:
                timer.cancel()
                if process.poll() is None:
                    process.kill()
                process.wait()
                if process.stdout is not None:
                    process.stdout.close()
        final = result_state.read_bytes()
        assert hashlib.sha256(final).digest() == hashes[-32:], 'Final state differs from reference'
    print(f'Reference window matched all {frames} recorded original emulator states.')


if __name__ == '__main__':
    main()
