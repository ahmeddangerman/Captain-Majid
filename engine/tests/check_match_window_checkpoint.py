"""Verify the Win32 window can reopen a match-lab save using synthetic content."""

from contextlib import contextmanager
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time


def synthetic_pack():
    one_profile = b'\x01\x00'
    empty_vector = b'\x00\x00'
    field_actions = bytes(5 * 3 + 5 + 192)
    keeper_actions = bytes(4 + 4 + 192)
    return b''.join((
        b'CMJSHOT1', bytes(32),
        bytes(35), empty_vector, bytes(11), empty_vector,
        one_profile, bytes(31), one_profile, bytes(8),
        field_actions, field_actions, keeper_actions,
        bytes(10), one_profile, bytes(1), one_profile, bytes(2),
        bytes(4), bytes(2), bytes(4), bytes(8),
    ))


def bitmap_rows(frame):
    offset = struct.unpack_from('<I', frame, 10)[0]
    width, height = struct.unpack_from('<ii', frame, 18)
    assert struct.unpack_from('<H', frame, 28)[0] == 32
    stride = 4 * width
    rows = [frame[offset + y * stride:offset + (y + 1) * stride] for y in range(abs(height))]
    return width, rows if height < 0 else rows[::-1]


def check_framing(original, framed, aspect):
    base_width, base_rows = bitmap_rows(original)
    width, rows = bitmap_rows(framed)
    columns, lines = map(int, aspect.split(':'))
    assert width * lines == len(rows) * columns, f'Unexpected size for {aspect}'
    assert width >= base_width and len(rows) >= len(base_rows)
    left = (width - base_width) // 2
    top = (len(rows) - len(base_rows)) // 2
    black_row = bytes(4 * width)
    assert all(row == black_row for row in rows[:top] + rows[top + len(base_rows):])
    for y, row in enumerate(base_rows):
        expected = bytes(4 * left) + row + bytes(4 * (width - base_width - left))
        assert rows[top + y] == expected, f'{aspect} differs on canvas row {y}'


def check_localized_frames(render, arguments, english):
    frames = {language: render(f'classic-{language}', [*arguments, '--language', language])
              for language in ('en', 'ar', 'ja')}
    assert frames['en'] == english, 'Omitting the language should render the explicit English view'
    rows = {language: bitmap_rows(frame)[1] for language, frame in frames.items()}

    def region(language, left, top, right, bottom):
        return tuple(row[4 * left:4 * right] for row in rows[language][top:bottom])

    # At y=151 all 800 pitch pixels are the outline, above any markers or text.
    paper = bytes((235, 247, 245))
    background = bytes((226, 238, 232))
    for language in ('en', 'ja', 'ar'):
        left = 360 if language == 'ar' else 40
        panel = 40 if language == 'ar' else 880
        line = rows[language][151]
        assert all(line[x * 4:x * 4 + 3] == paper for x in range(left, left + 800)), language
        assert line[4 * panel:4 * panel + 3] == background, language
        assert len(set(region(language, panel, 153, panel + 285, 198))) > 1, language

    assert region('ja', 40, 150, 840, 630) == region('en', 40, 150, 840, 630)
    assert region('ja', 40, 20, 480, 64) != region('en', 40, 20, 480, 64)
    assert region('ja', 880, 153, 1165, 198) != region('en', 880, 153, 1165, 198)
    assert region('ar', 720, 20, 1160, 64) != region('ar', 40, 20, 480, 64)
    render('unsupported-language', [*arguments, '--language', 'fr'],
           failure='Classic language must be en, ar or ja')
    render('repeated-language', [*arguments, '--language', 'en', '--language', 'ja'],
           failure='Invalid, incomplete or repeated option')


def check_recording(window, pack, playable, blocked, folder, startup):
    from check_practice_window import win32_practice_window

    def wait_for(check, child):
        deadline = time.monotonic() + 6
        while time.monotonic() < deadline:
            if child.poll() is not None:
                raise AssertionError(f'Recorder exited with {child.returncode}: {child.stderr.read()}')
            result = check()
            if result:
                return result
            time.sleep(0.01)
        raise AssertionError('Timed out waiting for the Classic recording')

    header = 'sequence\theld\tpressed\tphase\tclock\towner'

    def rows(directory):
        lines = (directory / 'inputs.tsv').read_bytes().split(b'\n')[:-1]
        assert lines[0].decode('ascii') == header
        return [tuple(map(int, line.split(b'\t'))) for line in lines[1:]]

    @contextmanager
    def record(seed, directory):
        args = [window, pack, '--resume', seed, '--record', directory, '--aspect', '16:9']
        with subprocess.Popen(args, cwd=folder, startupinfo=startup, stderr=subprocess.PIPE) as child:
            try:
                wait_for((directory / 'start.cmjmatch').is_file, child)
                user, hwnd = win32_practice_window(child)
                assert (directory / 'start.cmjmatch').read_bytes() == seed.read_bytes()
                assert rows(directory) == []

                def press(key):
                    assert user.PostMessageW(hwnd, 0x100, key, 0)
                    assert user.PostMessageW(hwnd, 0x101, key, 0)

                yield child, press
                assert user.PostMessageW(hwnd, 0x10, 0, 0)
                assert child.wait(timeout=6) == 0, child.stderr.read()
            finally:
                if child.poll() is None:
                    child.kill()

    normal = folder / 'تسجيل 前半'
    with record(playable, normal) as (child, press):
        press(0x20)  # Space starts the normal match timer.
        press(0x27)  # Right moves the pass target.
        wait_for(lambda: any(row[1:3] == (1, 1) for row in rows(normal)), child)
        press(0x74)  # F5 pauses at the last accepted sequence and saves it.
        checkpoint = wait_for(lambda: next(normal.glob('checkpoint-*.cmjmatch'), None), child)
        os.utime(checkpoint, (1_000_000_000, 1_000_000_000))
        saved_at = checkpoint.stat().st_mtime_ns
        press(0x74)  # A second F5 at the same sequence must preserve this file.
    accepted = rows(normal)
    assert [r[0] for r in accepted] == list(range(2, 2 + len(accepted)))
    assert all(len(r) == 6 and r[3] == 331 for r in accepted), accepted
    assert checkpoint.name == f'checkpoint-{accepted[-1][0]}.cmjmatch'
    assert checkpoint.stat().st_mtime_ns == saved_at
    assert checkpoint.read_bytes() == (normal / 'end.cmjmatch').read_bytes()
    assert checkpoint.read_bytes() != playable.read_bytes()
    assert not (normal / 'stop.txt').exists()

    original = {path.name: path.read_bytes() for path in normal.iterdir()}

    def watch(directory, sequence, failure=None, language=None):
        image = folder / 'classic-replay.bmp'
        options = [] if language is None else ['--language', language]
        call = subprocess.run([window, pack, '--watch', directory, '--at-sequence', str(sequence),
                               *options, '--render-check', image], cwd=folder, startupinfo=startup,
                              capture_output=True, timeout=6)
        if failure:
            assert call.returncode == 1 and failure.encode() in call.stderr, call.stderr
            assert not image.exists()
            return None
        assert call.returncode == 0, call.stderr
        data = image.read_bytes()
        assert data.startswith(b'BM')
        image.unlink()
        return data

    initial_frame = watch(normal, 1)
    assert watch(normal, accepted[-1][0]) != initial_frame
    assert watch(normal, 1, language='en') == initial_frame
    ar_frame = watch(normal, 1, language='ar')
    ja_frame = watch(normal, 1, language='ja')
    assert len({initial_frame, ar_frame, ja_frame}) == 3
    assert watch(normal, accepted[-1][0], language='ar') != ar_frame
    assert watch(normal, accepted[-1][0], language='ja') != ja_frame
    watch(normal, 0, 'outside the Classic recording')
    assert {path.name: path.read_bytes() for path in normal.iterdir()} == original

    edited = folder / 'edited-replay'
    shutil.copytree(normal, edited)
    input_log = edited / 'inputs.tsv'
    lines = input_log.read_text(encoding='ascii').splitlines()
    first_input = lines[1].split('\t')
    first_input[-1] = '99'
    lines[1] = '\t'.join(first_input)
    input_log.write_text('\n'.join(lines) + '\n', encoding='ascii')
    watch(edited, 1, 'Classic recording differs at sequence 2')

    prefix = folder / 'replay-without-end'
    prefix.mkdir()
    for name in ('start.cmjmatch', 'inputs.tsv'):
        (prefix / name).write_bytes(original[name])
    assert watch(prefix, 1) == initial_frame

    reopened = folder / 'reopened'
    with record(checkpoint, reopened) as (_, press):
        temporary = reopened / (checkpoint.name + '.tmp')
        temporary.write_bytes(b'Existing checkpoint staging file')
        press(0x74)
    assert temporary.read_bytes() == b'Existing checkpoint staging file'
    assert not (reopened / checkpoint.name).exists()
    assert (reopened / 'end.cmjmatch').read_bytes() == checkpoint.read_bytes()

    stopped = folder / 'stopped'
    with record(blocked, stopped) as (child, press):
        press(0x20)
        wait_for((stopped / 'stop.cmjmatch').is_file, child)
        reason = (stopped / 'stop.txt').read_bytes()
        press(0x20)
        press(0x27)  # Retry with a different rejected input.
        time.sleep(0.2)  # Allow the 50 ms match timer to sample the retry.
    assert rows(stopped) == []
    detail = (stopped / 'stop.txt').read_text(encoding='utf-8')
    assert (stopped / 'stop.txt').read_bytes() == reason
    assert 'Last accepted sequence 0' in detail and 'Held 0 pressed 0' in detail, detail
    assert 'match initialization' in detail, detail
    assert (stopped / 'stop.cmjmatch').read_bytes() == blocked.read_bytes()
    assert (stopped / 'end.cmjmatch').read_bytes() == blocked.read_bytes()
    image = (stopped / 'stop.bmp').read_bytes()
    assert image.startswith(b'BM')
    width, pixels = bitmap_rows(image)
    assert width * 9 == len(pixels) * 16 and len(set(pixels)) > 1

    interrupted = folder / 'interrupted-stop'
    with record(blocked, interrupted) as (child, press):
        diagnostic = interrupted / 'stop.txt'
        screenshot = interrupted / 'stop.bmp'
        stop_save = interrupted / 'stop.cmjmatch'
        diagnostic.write_bytes(b'Existing diagnostic')
        screenshot.mkdir()
        press(0x20)
        wait_for(stop_save.is_file, child)
        assert diagnostic.read_bytes() == b'Existing diagnostic'
        os.utime(stop_save, (1_000_000_000, 1_000_000_000))
        saved_at = stop_save.stat().st_mtime_ns
        diagnostic.unlink()
        screenshot.rmdir()
        press(0x20)
        press(0x27)
        wait_for(screenshot.is_file, child)
    assert diagnostic.read_bytes() == reason  # Recover the first rejected input.
    assert screenshot.read_bytes() == image
    assert stop_save.stat().st_mtime_ns == saved_at and stop_save.read_bytes() == blocked.read_bytes()

    unchanged = {path.name: path.read_bytes() for path in stopped.iterdir()}
    rejected = subprocess.run([window, pack, '--resume', blocked, '--record', stopped],
                              cwd=folder, startupinfo=startup, capture_output=True, timeout=6)
    assert rejected.returncode == 1 and b'new recording directory' in rejected.stderr, rejected.stderr
    assert {path.name: path.read_bytes() for path in stopped.iterdir()} == unchanged


def main():
    window, lab, fixture_generator = (Path(path).resolve() for path in sys.argv[1:])
    startup = subprocess.STARTUPINFO(
        dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0)

    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        pack = folder / 'synthetic.cmjpack'
        snapshot = folder / 'synthetic.cmjsession'
        distance = folder / 'synthetic.cmjpdist'
        velocity = folder / 'synthetic.cmjball'
        pack.write_bytes(synthetic_pack())
        distance.write_bytes(b'CMJPDST1' + bytes(20))
        velocity.write_text('CMJBALL1\n' + '0 ' * 63 + '0\n', encoding='ascii')
        distance_option = ['--distance', distance.name]
        velocity_option = ['--velocity', velocity.name]
        subprocess.run(
            [fixture_generator, '--write-synthetic-session', snapshot.name],
            capture_output=True, check=True, timeout=12, startupinfo=startup, cwd=folder)

        def run_lab(arguments, failure=None):
            result = subprocess.run(
                [lab, pack.name, *arguments], capture_output=True, timeout=12,
                startupinfo=startup, cwd=folder)
            if failure is None:
                assert result.returncode == 0, result.stderr
            else:
                assert result.returncode == 1 and failure.encode() in result.stderr, result.stderr

        def save(name, options, ticks=1):
            path = folder / name
            run_lab([snapshot.name, '--demo', '4', str(ticks), *options, '--save', path.name])
            assert path.read_bytes().startswith(b'CMJMATCH')
            return path

        def render(name, arguments, failure=None):
            image = folder / f'{name}.bmp'
            result = subprocess.run(
                [window, *arguments, '--render-check', image.name],
                capture_output=True, text=True, timeout=12, startupinfo=startup, cwd=folder)
            if failure is not None:
                assert result.returncode == 1 and failure in result.stderr, result.stderr
                assert not image.exists()
                return None
            assert result.returncode == 0, result.stderr
            frame = image.read_bytes()
            assert frame.startswith(b'BM')
            return frame

        expected_frame = render('snapshot', [
            pack.name, snapshot.name, *distance_option, *velocity_option])
        configurations = {
            'pack-only': [],
            'distance': distance_option,
            'velocity': velocity_option,
            'both': distance_option + velocity_option,
        }
        original_saves = {}
        for name, options in configurations.items():
            source = save(f'{name}.cmjmatch', options)
            original_saves[source] = source.read_bytes()
            frame = render(name, [pack.name, '--resume', source.name, *options])
            assert frame == expected_frame, f'{name} did not restore the saved match view'

        snapshot_args = [pack.name, snapshot.name, *distance_option, *velocity_option]
        resume_args = [pack.name, '--resume', 'both.cmjmatch', *distance_option, *velocity_option]
        check_localized_frames(render, resume_args, expected_frame)
        for aspect in ('4:3', '16:9'):
            tag = aspect.replace(':', '-')
            frame = render(f'snapshot-{tag}', [*snapshot_args, '--aspect', aspect])
            check_framing(expected_frame, frame, aspect)
            assert render(f'resume-{tag}', [*resume_args, '--aspect', aspect]) == frame
        render('unsupported-aspect', [*resume_args, '--aspect', '21:9'],
               failure='Aspect ratio must be 4:3 or 16:9')
        render('repeated-aspect', [*resume_args, '--aspect', '4:3', '--aspect', '16:9'],
               failure='Invalid, incomplete or repeated option')

        render('omitted-velocity', [pack.name, '--resume', 'both.cmjmatch', *distance_option],
               failure='Match save content identity mismatch')
        render('extra-distance', [pack.name, '--resume', 'velocity.cmjmatch',
                                  *distance_option, *velocity_option],
               failure='Match save content identity mismatch')

        changed_pack = folder / 'changed.cmjpack'
        data = synthetic_pack()
        changed_pack.write_bytes(data[:8] + b'\x01' + data[9:])
        render('wrong-content', [changed_pack.name, '--resume', 'pack-only.cmjmatch'],
               failure='Match save content identity mismatch')

        truncated = folder / 'truncated.cmjmatch'
        truncated.write_bytes(original_saves[folder / 'pack-only.cmjmatch'][:-1])
        render('truncated', [pack.name, '--resume', truncated.name],
               failure='Corrupt or truncated match save')
        render('seed-override', [pack.name, '--resume', 'pack-only.cmjmatch', '--seed', '1'],
               failure='Invalid, incomplete or repeated option')

        assert all(path.read_bytes() == original for path, original in original_saves.items())

        snapshot = folder / 'pass.cmjsession'
        subprocess.run([fixture_generator, '--write-synthetic-pass-target', snapshot.name],
                       startupinfo=startup, cwd=folder, check=True, timeout=6)
        playable = save('pass.cmjmatch', [])
        baseline = save('first-tick.cmjmatch', distance_option + velocity_option).read_bytes()
        expected = save('two-ticks.cmjmatch', distance_option + velocity_option, ticks=2).read_bytes()
        assert baseline != expected
        pack = pack.rename(folder / 'ملعب 東京.cmjpack')
        snapshot = snapshot.rename(folder / 'بداية 試合.cmjsession')
        distance = distance.rename(folder / 'مسافة 距離.cmjpdist')
        velocity = velocity.rename(folder / 'سرعة 速度.cmjball')
        tables = ['--distance', distance.name, '--velocity', velocity.name]
        first = save('الشوط 前半.cmjmatch', tables)
        assert first.read_bytes() == baseline
        continued = folder / 'متابعة 再開.cmjmatch'
        resume = ['--resume', first.name, '1', *tables, '--save', continued.name]
        run_lab(resume)
        assert continued.read_bytes() == expected
        sentinel = b'Existing player checkpoint'
        continued.write_bytes(sentinel)
        run_lab(resume, failure='already exists')
        assert continued.read_bytes() == sentinel
        continued.unlink()
        temporary = continued.with_suffix('.cmjmatch.tmp')
        temporary.write_bytes(sentinel)
        run_lab(resume, failure='already exists')
        assert temporary.read_bytes() == sentinel and not continued.exists()
        assert first.read_bytes() == baseline
        check_recording(window, pack, playable, folder / 'pack-only.cmjmatch', folder, startup)


if __name__ == '__main__':
    main()
