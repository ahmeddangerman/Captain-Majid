import csv
import os
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QProcess, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QFileDialog, QMessageBox

from rebirth_editor import Editor
from rebirth_scenario import Scenario, read_scenario, write_scenario


class ScenarioTests(unittest.TestCase):
    def test_goalkeeper_rule_round_trips_and_old_scenarios_keep_their_rules(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "match.rebirth"
            write_scenario(path, Scenario())
            old = path.read_bytes()
            self.assertFalse(read_scenario(path).goalkeepers)
            self.assertNotIn(b"goalkeepers=", old)
            write_scenario(path, Scenario(goalkeepers=True))
            self.assertIn(b"goalkeepers=on\n", path.read_bytes())
            self.assertTrue(read_scenario(path).goalkeepers)
            full = Scenario(goalkeepers=True, dribble_speed=4, difficulty="hard", fixture="quarry-vale",
                            deadline="full-time")
            write_scenario(path, full)
            self.assertEqual(read_scenario(path), full)
            path.write_bytes(old + b"goalkeepers=off\n")
            self.assertFalse(read_scenario(path).goalkeepers)
            for invalid in (b"goalkeepers=maybe\n", b"goalkeepers=on\ngoalkeepers=off\n"):
                path.write_bytes(old + invalid)
                with self.assertRaises(ValueError):
                    read_scenario(path)

    def test_deadline_omission_preserves_old_files_and_full_time_applies_to_every_objective(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "deadline.rebirth"
            write_scenario(path, Scenario())
            old = path.read_bytes()
            self.assertNotIn(b"deadline=", old)
            self.assertEqual(read_scenario(path).deadline, "half-time")
            path.write_bytes(old + b"deadline=half-time\n")
            write_scenario(path, read_scenario(path))
            self.assertEqual(path.read_bytes(), old)
            for trigger in ("passes", "recoveries", "goals"):
                scenario = Scenario(trigger=trigger, deadline="full-time", fixture="quarry-vale",
                                    text_ar="حتى نهاية المباراة")
                write_scenario(path, scenario)
                self.assertIn(b"deadline=full-time", path.read_bytes().splitlines())
                self.assertEqual(read_scenario(path), scenario)
            for suffix in (b"deadline=extra-time\n", b"deadline=half-time\ndeadline=full-time\n"):
                path.write_bytes(old + suffix)
                with self.assertRaises(ValueError):
                    read_scenario(path)

    def test_home_goal_objectives_and_earlier_triggers_round_trip(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "objective.rebirth"
            for trigger in ("passes", "recoveries", "goals"):
                with self.subTest(trigger=trigger):
                    scenario = Scenario(trigger=trigger, target=2)
                    write_scenario(path, scenario)
                    self.assertIn(f"trigger={trigger}", path.read_text(encoding="utf-8").splitlines())
                    self.assertEqual(read_scenario(path), scenario)
            with self.assertRaises(ValueError):
                write_scenario(path, Scenario(trigger="away_goals"))

    def test_legacy_and_selected_fixtures_round_trip(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.rebirth"
            write_scenario(path, Scenario())
            legacy = path.read_bytes()
            self.assertNotIn(b"fixture=", legacy)
            self.assertEqual(read_scenario(path).fixture, "harbor-summit")
            path.write_bytes(legacy + b"fixture=harbor-summit\n")
            write_scenario(path, read_scenario(path))
            self.assertEqual(path.read_bytes(), legacy)
            for fixture in ("slate-river", "quarry-vale"):
                with self.subTest(fixture=fixture):
                    scenario = Scenario(fixture=fixture)
                    write_scenario(path, scenario)
                    self.assertEqual(read_scenario(path), scenario)
            for extra in (b"fixture=other\n", b"fixture=slate-river\nfixture=quarry-vale\n"):
                path.write_bytes(legacy + extra)
                with self.assertRaises(ValueError):
                    read_scenario(path)

    def test_old_scenario_uses_standard_movement_and_a_rule_edit_round_trips(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "opening.rebirth"
            write_scenario(path, Scenario())
            self.assertNotIn(b"dribble_speed", path.read_bytes())
            self.assertNotIn(b"difficulty", path.read_bytes())
            self.assertEqual(read_scenario(path).dribble_speed, 2)
            self.assertEqual(read_scenario(path).difficulty, "original")
            write_scenario(path, Scenario(dribble_speed=4, difficulty="hard"))
            self.assertIn(b"dribble_speed=4", path.read_bytes())
            self.assertEqual((read_scenario(path).dribble_speed, read_scenario(path).difficulty), (4, "hard"))
            with self.assertRaises(ValueError):
                write_scenario(path, Scenario(dribble_speed=0))
            with self.assertRaises(ValueError):
                write_scenario(path, Scenario(difficulty="unknown"))

    def test_round_trip_unicode_crlf_and_bom(self):
        scenario = Scenario(target=5, reward=240, text_ar="تمريرة = ٥", text_ja="目標達成⚽")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "مباراة.rebirth"
            write_scenario(path, scenario)
            path.write_bytes(b"\xef\xbb\xbf" + path.read_bytes().replace(b"\n", b"\r\n"))
            self.assertEqual(read_scenario(path), scenario)

    def test_invalid_draft_preserves_file(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "match.rebirth"
            write_scenario(path, Scenario())
            original = path.read_bytes()
            for invalid in (Scenario(target=0), Scenario(text_ar="\u200d"), Scenario(text_en="a\u202eb")):
                with self.assertRaises(ValueError):
                    write_scenario(path, invalid)
                self.assertEqual(path.read_bytes(), original)

    def test_reader_honors_runtime_line_byte_limit_and_terminal_cr(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "match.rebirth"
            write_scenario(path, Scenario())
            valid = path.read_bytes().rstrip(b"\n")
            path.write_bytes(valid + b"\r")
            self.assertEqual(read_scenario(path), Scenario())
            for width, accepted in ((513, True), (514, False)):
                key = b"target="
                value = key + b"0" * (width - len(key) - 1) + b"3"
                path.write_bytes(valid.replace(b"target=3", value))
                if accepted:
                    self.assertEqual(read_scenario(path), Scenario())
                else:
                    with self.assertRaises(ValueError):
                        read_scenario(path)

    def test_rejects_missing_keys_duplicates_and_future_versions(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "match.rebirth"
            write_scenario(path, Scenario())
            valid = path.read_text(encoding="utf-8")
            for invalid in ("rebirth 1\n", valid.replace("rebirth 1", "rebirth 2"), valid + "target=2\n"):
                path.write_text(invalid, encoding="utf-8")
                with self.assertRaises(ValueError):
                    read_scenario(path)


class EditorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def test_command_line_can_choose_an_isolated_recording_folder(self):
        import contextlib
        import io
        import rebirth_editor

        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "game.exe"
            with patch.object(sys, "argv", ["rebirth_editor", "--game", str(game), "--recording-dir", str(folder)]), \
                 patch.object(rebirth_editor, "QApplication") as application, \
                 patch.object(rebirth_editor, "QStyleFactory") as styles, \
                 patch.object(rebirth_editor, "Editor") as editor, \
                 contextlib.redirect_stderr(io.StringIO()):
                styles.keys.return_value = []
                application.return_value.exec.return_value = 0
                try:
                    result = rebirth_editor.main()
                except SystemExit as error:
                    result = error.code
                self.assertEqual(result, 0)
                editor.assert_called_once_with(game, recording_dir=folder)

    def test_invalid_preview_draft_cleans_temporary_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "game.exe"
            game.touch()
            editor = Editor(game, recording_dir=folder)
            with self.assertRaises(ValueError):
                editor.launch_preview(Scenario(target=0), "en")
            self.assertEqual(list(folder.glob("rebirth-play-*")), [])
            self.assertIsNone(editor.preview_dir)
            editor.close()

    @unittest.skipUnless(sys.platform == "win32", "Requires Windows file sharing semantics")
    def test_locked_previous_playtest_preserves_new_recording_for_resume(self):
        import ctypes
        from ctypes import wintypes

        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "captain-match-window.exe"
            game.touch()
            editor = Editor(game, recording_dir=folder)
            previous = editor.last_playtest
            previous.write_bytes(b"previous recording")
            with patch.object(editor.process, "start"):
                editor.play_button.click()
            capture = Path(editor.preview_dir.name) / "playtest.cmjpractice"
            capture.write_bytes(b"new recording")
            kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            kernel.CreateFileW.argtypes = (wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                                           wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE)
            kernel.CreateFileW.restype = wintypes.HANDLE
            kernel.CloseHandle.argtypes = (wintypes.HANDLE,)
            handle = kernel.CreateFileW(str(previous), 0x80000000, 1, None, 3, 0x80, None)
            self.assertNotEqual(handle, wintypes.HANDLE(-1).value, ctypes.get_last_error())
            try:
                editor.preview_finished(0, QProcess.ExitStatus.NormalExit)
                self.assertEqual(previous.read_bytes(), b"previous recording")
                self.assertNotEqual(editor.last_playtest, previous)
                recovered = editor.last_playtest
                self.assertEqual(recovered.read_bytes(), b"new recording")
                self.assertTrue(editor.resume_button.isEnabled())
                self.assertTrue(editor.review_button.isEnabled())
                self.assertIn(str(recovered), editor.status.text())
                editor.close()
                self.assertEqual(recovered.read_bytes(), b"new recording")
                reopened = Editor(game, recording_dir=folder)
                self.assertEqual(reopened.last_playtest, recovered)
                self.assertTrue(reopened.resume_button.isEnabled())
                with patch.object(reopened.process, "start"):
                    reopened.play_button.click()
                second = Path(reopened.preview_dir.name) / "playtest.cmjpractice"
                second.write_bytes(b"newer recording")
                second_lock = kernel.CreateFileW(str(recovered), 0x80000000, 1, None, 3, 0x80, None)
                self.assertNotEqual(second_lock, wintypes.HANDLE(-1).value, ctypes.get_last_error())
                try:
                    reopened.preview_finished(0, QProcess.ExitStatus.NormalExit)
                    latest = reopened.last_playtest
                    self.assertNotEqual(latest, recovered)
                    self.assertEqual(latest.read_bytes(), b"newer recording")
                    self.assertEqual(recovered.read_bytes(), b"new recording")
                    reopened.close()
                    final = Editor(game, recording_dir=folder)
                    self.assertEqual(final.last_playtest, latest)
                    final.close()
                finally:
                    kernel.CloseHandle(second_lock)
            finally:
                kernel.CloseHandle(handle)

    def test_invalid_recovery_marker_keeps_previous_default(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            folder = root / "recordings"
            folder.mkdir()
            previous = folder / "last-playtest.cmjpractice"
            previous.write_bytes(b"previous")
            outside = root / "playtest.cmjpractice"
            outside.write_bytes(b"outside")
            marker = folder / "recovered-playtest.txt"
            for data in (b"\xff", b"../playtest.cmjpractice", b"missing/playtest.cmjpractice", b"x" * 4097):
                with self.subTest(data=data[:25]):
                    marker.write_bytes(data)
                    editor = Editor(root / "game.exe", recording_dir=folder)
                    self.assertEqual(editor.last_playtest, previous.resolve())
                    self.assertTrue(editor.resume_button.isEnabled())
                    editor.close()
                    self.assertEqual(previous.read_bytes(), b"previous")

    def test_new_default_playtest_clears_stale_recovery_preference(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "game.exe"
            game.touch()
            marker = folder / "recovered-playtest.txt"
            marker.write_text("missing/playtest.cmjpractice", encoding="utf-8")
            editor = Editor(game, recording_dir=folder)
            with patch.object(editor.process, "start"):
                editor.play_button.click()
            capture = Path(editor.preview_dir.name) / "playtest.cmjpractice"
            capture.write_bytes(b"new default recording")
            editor.preview_finished(0, QProcess.ExitStatus.NormalExit)
            self.assertEqual(editor.last_playtest.read_bytes(), b"new default recording")
            self.assertFalse(marker.exists())
            editor.close()
            reopened = Editor(game, recording_dir=folder)
            self.assertEqual(reopened.last_playtest.read_bytes(), b"new default recording")
            reopened.close()

    @unittest.skipUnless(sys.platform == "win32", "Requires Windows file sharing semantics")
    def test_locked_recovery_marker_still_keeps_new_recording(self):
        import ctypes
        from ctypes import wintypes

        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "captain-match-window.exe"
            game.touch()
            editor = Editor(game, recording_dir=folder)
            previous = editor.last_playtest
            previous.write_bytes(b"previous recording")
            marker = editor.recording_dir / "recovered-playtest.txt"
            marker.write_text("missing/playtest.cmjpractice", encoding="utf-8")
            with patch.object(editor.process, "start"):
                editor.play_button.click()
            capture = Path(editor.preview_dir.name) / "playtest.cmjpractice"
            capture.write_bytes(b"new recording")
            kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            kernel.CreateFileW.argtypes = (wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                                           wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE)
            kernel.CreateFileW.restype = wintypes.HANDLE
            kernel.CloseHandle.argtypes = (wintypes.HANDLE,)
            handles = [kernel.CreateFileW(str(path), 0x80000000, 1, None, 3, 0x80, None)
                       for path in (previous, marker)]
            try:
                self.assertNotIn(wintypes.HANDLE(-1).value, handles)
                editor.preview_finished(0, QProcess.ExitStatus.NormalExit)
                self.assertEqual(previous.read_bytes(), b"previous recording")
                self.assertEqual(editor.last_playtest.read_bytes(), b"new recording")
                self.assertIn("Keep this path", editor.status.text())
                self.assertIn(str(editor.last_playtest), editor.status.text())
                recovered = editor.last_playtest
                editor.close()
                self.assertEqual(recovered.read_bytes(), b"new recording")
            finally:
                for handle in handles:
                    if handle != wintypes.HANDLE(-1).value:
                        kernel.CloseHandle(handle)

    @staticmethod
    def launch_helper(window, action, code):
        interpreter = Path(sys.executable)
        if sys.platform == "win32":
            interpreter = interpreter.with_name("pythonw.exe")
        start = window.process.start

        def run_helper(_game, arguments):
            return start(str(interpreter), ["-c", code, *arguments])

        with patch.object(window.process, "start", side_effect=run_helper):
            action.click()

    def test_goalkeeper_choice_reaches_the_playable_draft_and_save(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "keepers.rebirth"
            editor = Editor(Path(directory) / "game", recording_dir=directory)
            editor.load(Scenario(), None)
            editor.goalkeepers.setChecked(True)
            with patch.object(editor, "launch_preview") as launch:
                editor.play_button.click()
                scenario, _ = launch.call_args.args
                self.assertTrue(scenario.goalkeepers)
            self.assertTrue(editor.save_to(path))
            self.assertTrue(read_scenario(path).goalkeepers)
            editor.close()

    def test_select_home_goals_for_preview_and_save_a_copy(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            source = folder / "recoveries.rebirth"
            saved = folder / "goals.rebirth"
            write_scenario(source, Scenario(trigger="recoveries", fixture="slate-river"))
            original = source.read_bytes()
            window = Editor(folder / "game", recording_dir=folder)
            window.load(read_scenario(source), source)
            self.assertEqual(window.trigger.currentData(), "recoveries")
            choice = window.trigger.findData("goals")
            self.assertGreaterEqual(choice, 0)
            window.trigger.setCurrentIndex(choice)
            window.target.setValue(1)
            self.assertEqual(window.deadline.currentData(), "half-time")
            window.deadline.setCurrentIndex(window.deadline.findData("full-time"))
            with patch.object(window, "launch_preview") as launch:
                window.play_button.click()
                draft, _ = launch.call_args.args
                self.assertEqual((draft.trigger, draft.target, draft.fixture), ("goals", 1, "slate-river"))
                self.assertEqual(draft.deadline, "full-time")
            self.assertTrue(window.save_to(saved))
            window.load(read_scenario(saved), saved)
            self.assertEqual(window.trigger.currentData(), "goals")
            self.assertEqual(window.deadline.currentData(), "full-time")
            self.assertEqual(source.read_bytes(), original)
            window.close()

    def test_play_and_stop_remain_visible_on_small_displays(self):
        window = Editor(Path("unused"))
        window.resize(740, 405)
        window.show()
        self.app.processEvents()
        self.assertLessEqual(window.height(), 405)
        self.assertGreater(window.form_scroll.verticalScrollBar().maximum(), 0)
        for widget in (window.play_button, window.stop_button, window.resume_button, window.review_button):
            self.assertTrue(window.rect().contains(widget.mapTo(window, widget.rect().bottomRight())))
        window.close()

    def test_export_playtest_replaces_destination_only_after_a_complete_copy(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            editor = Editor(root / "unused", recording_dir=root)
            self.assertFalse(editor.export_action.isEnabled())
            self.assertTrue(editor.review_file_action.isEnabled())
            editor.last_playtest.write_bytes(b"latest successful recording")
            editor.update_recording_buttons()
            editor.target.setValue(8)
            destination = root / "تجربة.cmjpractice"
            destination.write_bytes(b"previous version")
            names = set(root.iterdir())
            with patch.object(QFileDialog, "getSaveFileName", return_value=(str(destination), "")):
                with patch("rebirth_editor.shutil.copyfileobj", side_effect=OSError("Disk full")), \
                     patch.object(QMessageBox, "warning") as warning:
                    editor.export_action.trigger()
                    self.assertIn("Disk full", warning.call_args.args[-1])
                self.assertEqual(destination.read_bytes(), b"previous version")
                self.assertEqual(set(root.iterdir()), names)
                editor.export_action.trigger()
            self.assertEqual(destination.read_bytes(), b"latest successful recording")
            self.assertEqual(editor.last_playtest.read_bytes(), destination.read_bytes())
            self.assertTrue(editor.isWindowModified())
            self.assertEqual(editor.target.value(), 8)
            editor.setWindowModified(False)
            editor.close()

    def test_review_chosen_file_uses_snapshot_and_can_run_without_a_last_playtest(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            game = root / "game"
            game.touch()
            recording = root / "استعراض.cmjpractice"
            recording.write_bytes(b"named playtest")
            editor = Editor(game, recording_dir=root)
            editor.reward.setValue(625)
            start = editor.process.start
            code = """from pathlib import Path
import sys
args = sys.argv[1:]
assert args[0] == '--watch' and '--input-log' not in args
snapshot = Path(args[1])
assert snapshot.parent == Path.cwd() and snapshot.read_bytes() == b'named playtest'
assert not snapshot.stat().st_mode & 0o200
"""
            with patch.object(QFileDialog, "getOpenFileName", return_value=(str(recording), "")), \
                 patch.object(editor.process, "start", side_effect=lambda _, args: start(sys.executable, ["-c", code, *args])):
                editor.review_file_action.trigger()
                self.assertFalse(editor.review_file_action.isEnabled())
                self.assertTrue(editor.process.waitForFinished(5000))
                self.assertEqual(editor.process.exitCode(), 0, editor.status.text())
            self.assertFalse(editor.last_playtest.exists())
            self.assertFalse(editor.resume_button.isEnabled())
            editor.last_playtest.write_bytes(b"keep this slot")
            editor.update_recording_buttons()
            with patch.object(QFileDialog, "getOpenFileName", return_value=(str(recording), "")), \
                 patch.object(editor.process, "start", side_effect=lambda _, args: start(sys.executable, [
                     "-c", "import sys; print('Invalid match recording', file=sys.stderr); sys.exit(1)", *args])):
                editor.review_file_action.trigger()
                self.assertTrue(editor.process.waitForFinished(5000))
                self.assertIn("Invalid match recording", editor.status.text())
            with patch.object(QFileDialog, "getOpenFileName", return_value=(str(root / "missing.cmjpractice"), "")), \
                 patch.object(QMessageBox, "warning") as warning:
                editor.review_file_action.trigger()
                warning.assert_called_once()
            self.assertEqual(editor.last_playtest.read_bytes(), b"keep this slot")
            self.assertEqual(recording.read_bytes(), b"named playtest")
            self.assertTrue(editor.isWindowModified())
            self.assertTrue(editor.resume_button.isEnabled())
            self.assertEqual(editor.reward.value(), 625)
            editor.setWindowModified(False)
            editor.close()

    def test_review_uses_read_only_snapshot_and_keeps_slot_and_draft(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            slot = folder / "last-playtest.cmjpractice"
            slot.write_bytes(b"saved match\n")
            game = folder / "captain-match-window.exe"
            game.touch()
            window = Editor(game, recording_dir=folder)
            window.target.setValue(7)
            window.language.setCurrentIndex(window.language.findData("ja"))
            window.aspect.setCurrentIndex(window.aspect.findData("16:9"))
            helper = """
from pathlib import Path
import sys
import stat
mode, snapshot, lang, language, view, aspect = sys.argv[2:]
assert sys.argv[1] == '--practice' and mode == '--watch' and lang == '--language' and language == 'ja'
assert view == '--aspect' and aspect == '16:9'
recording = Path(snapshot)
assert recording.parent == Path.cwd() and recording.read_bytes() == b'saved match\\n'
assert not recording.stat().st_mode & stat.S_IWUSR
Path('playtest.cmjpractice').write_bytes(b'never publish review output')
"""
            self.launch_helper(window, window.review_button, helper)
            working = Path(window.preview_dir.name)
            self.assertFalse(window.resume_button.isEnabled())
            self.assertTrue(window.process.waitForFinished(5000))
            self.assertEqual(window.process.exitCode(), 0, window.status.text())
            self.assertEqual(slot.read_bytes(), b"saved match\n")
            self.assertFalse(working.exists())
            self.assertTrue(window.review_button.isEnabled())
            self.assertTrue(window.resume_button.isEnabled())
            self.assertEqual(window.target.value(), 7)
            self.assertTrue(window.isWindowModified())

            self.launch_helper(window, window.review_button, "import time; time.sleep(60)")
            self.assertTrue(window.process.waitForStarted(5000))
            window.stop_button.click()
            window.process.kill()
            window.process.waitForFinished(5000)
            self.assertTrue(window.review_button.isEnabled())
            self.assertEqual(slot.read_bytes(), b"saved match\n")
            window.setWindowModified(False)
            window.close()

    def test_resume_uses_recording_after_restart_and_keeps_changed_draft(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "captain-match-window.exe"
            game.touch()
            saved = folder / "starter.rebirth"
            write_scenario(saved, Scenario())
            source = saved.read_bytes()
            records = folder / "playtests"
            window = Editor(game, recording_dir=records)
            self.assertFalse(window.resume_button.isEnabled())
            window.load(read_scenario(saved), saved)
            helper = """
from pathlib import Path
import sys
mode, source, log, output, lang, language = sys.argv[2:]
assert sys.argv[1] == '--practice' and log == '--input-log' and lang == '--language'
assert Path(source) != Path(output) and not Path(output).exists()
if mode == '--rebirth':
    assert language == 'ar' and b'target=3' in Path(source).read_bytes().splitlines()
    capture = b'recorded opening\\n'
else:
    assert mode == '--resume' and language == 'ja' and Path(source).read_bytes() == b'recorded opening\\n'
    capture = b'continued playtest\\n'
Path(output).write_bytes(capture)
"""
            self.launch_helper(window, window.play_button, helper)
            self.assertTrue(window.process.waitForFinished(5000))
            self.assertEqual(window.process.exitCode(), 0, window.status.text())
            self.assertTrue(window.resume_button.isEnabled())
            window.close()

            window = Editor(game, recording_dir=records)
            self.assertTrue(window.resume_button.isEnabled())
            window.load(read_scenario(saved), saved)
            window.target.setValue(5)
            window.language.setCurrentIndex(window.language.findData("ja"))
            self.launch_helper(window, window.resume_button, helper)
            self.assertTrue(window.process.waitForFinished(5000))
            self.assertEqual(window.process.exitCode(), 0, window.status.text())
            self.assertEqual(window.last_playtest.read_bytes(), b"continued playtest\n")
            self.assertEqual(window.target.value(), 5)
            self.assertTrue(window.isWindowModified())
            self.assertEqual(saved.read_bytes(), source)
            window.setWindowModified(False)
            window.close()

    def test_failed_or_killed_preview_keeps_previous_recording(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            game = folder / "game"
            game.touch()
            window = Editor(game, recording_dir=folder)
            window.last_playtest.write_bytes(b"previous recording\n")
            window.play_button.click()  # The empty game file cannot start.
            self.assertFalse(window.process.waitForStarted(5000))
            self.assertEqual(window.last_playtest.read_bytes(), b"previous recording\n")
            self.assertTrue(window.resume_button.isEnabled())
            helper = """
from pathlib import Path
import sys
import time
Path(sys.argv[sys.argv.index('--input-log') + 1]).write_bytes(b'partial')
time.sleep(60)
"""
            self.launch_helper(window, window.resume_button, helper)
            partial = Path(window.preview_dir.name) / "playtest.cmjpractice"
            deadline = time.monotonic() + 5
            while not partial.is_file() and time.monotonic() < deadline:
                QTest.qWait(10)
            self.assertTrue(partial.is_file())
            window.stop_button.click()
            window.process.kill()
            window.process.waitForFinished(5000)
            self.assertEqual(window.last_playtest.read_bytes(), b"previous recording\n")
            self.assertTrue(window.resume_button.isEnabled())
            self.assertFalse(partial.exists())
            window.close()

    def test_localized_fixture_orders_home_team_first_and_keeps_selection(self):
        window = Editor(Path("unused"))
        window.fixture.setCurrentIndex(window.fixture.findData("slate-river"))
        self.assertEqual(window.fixture.currentText(), "\u2067Slate ضد River\u2069")
        for code, label in (("en", "Slate vs River"), ("ja", "Slate 対 River")):
            window.language.setCurrentIndex(window.language.findData(code))
            self.assertEqual(window.fixture.currentText(), label)
            self.assertEqual(window.fixture.currentData(), "slate-river")
        window.setWindowModified(False)
        window.close()

    def test_edit_save_open_then_play_the_unsaved_draft(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "تمريرة.rebirth"
            game = Path(directory) / "captain-match-window.exe"
            game.touch()
            window = Editor(game)
            window.show()
            self.app.processEvents()
            self.assertEqual(window.prompts["ar"].layoutDirection(), Qt.LayoutDirection.RightToLeft)
            self.assertTrue(window.prompts["ar"].alignment() & Qt.AlignmentFlag.AlignAbsolute)
            window.target.setValue(5)
            self.assertEqual(window.fixture.currentData(), "harbor-summit")
            window.fixture.setCurrentIndex(window.fixture.findData("slate-river"))
            window.reward.setValue(270)
            window.prompts["ar"].setText("أكمل التحدي")
            with patch.object(QFileDialog, "getSaveFileName", return_value=(str(path), "")):
                window.save_button.click()
            self.assertEqual(read_scenario(path).target, 5)
            self.assertEqual(read_scenario(path).fixture, "slate-river")
            window.new_button.click()
            with patch.object(QFileDialog, "getOpenFileName", return_value=(str(path), "")):
                window.open_button.click()
            self.assertEqual(window.reward.value(), 270)
            self.assertEqual(window.fixture.currentData(), "slate-river")
            window.fixture.setCurrentIndex(window.fixture.findData("quarry-vale"))
            window.trigger.setCurrentIndex(window.trigger.findData("recoveries"))
            window.target.setValue(1)
            window.dribble_speed.setCurrentIndex(window.dribble_speed.findData(3))
            with patch.object(window, "launch_preview") as launch:
                window.play_button.click()
                scenario, language = launch.call_args.args
                self.assertEqual((scenario.trigger, scenario.target, language), ("recoveries", 1, "ar"))
                self.assertEqual(scenario.dribble_speed, 3)
                self.assertEqual(scenario.fixture, "quarry-vale")
            self.assertEqual(read_scenario(path).trigger, "passes")
            self.assertEqual(read_scenario(path).fixture, "slate-river")
            window.prompts["ar"].clear()
            with patch.object(QMessageBox, "warning"), patch.object(window, "launch_preview") as launch:
                window.play_button.click()
                launch.assert_not_called()
            window.setWindowModified(False)
            window.close()

    def test_reopening_current_document_after_saving_loads_the_saved_edits(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "opening.rebirth"
            write_scenario(path, Scenario())
            window = Editor(Path(directory) / "game")
            window.load(read_scenario(path), path)
            window.target.setValue(7)
            with patch.object(QFileDialog, "getOpenFileName", return_value=(str(path), "")), \
                 patch.object(QMessageBox, "question", return_value=QMessageBox.StandardButton.Save):
                window.open_button.click()
            self.assertEqual(read_scenario(path).target, 7)
            self.assertEqual(window.target.value(), 7)
            window.close()

    def test_classic_mod_script_authoring_diagnostics_export_and_preview(self):
        import rebirth_editor
        import classic_mod_validator as validator
        studio = rebirth_editor.studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertFalse(window.isWindowModified())

            # Invalid syntax updates live inline diagnostics cleanly.
            window.script_hook.setCurrentIndex(window.script_hook.findData("on_halftime"))
            window.script_source.setPlainText("banner_code = ;")
            self.assertFalse(window.validate_classic_script())
            self.assertIn("Line 1", window.script_diagnostics.text())
            self.assertTrue(window.isWindowModified())

            # Valid Classic hook script passes inline diagnostics and exports with scripts.json.
            window.mod_pack_id.setText("rebirth.test.scripts")
            window.script_source.setPlainText(
                "if (difficulty_id != 0) { halftime_recovery_bonus_bps = 1000bp; banner_code = 2; banner_triggered = true; }"
            )
            self.assertTrue(window.validate_classic_script())
            self.assertIn("Syntax and types valid", window.script_diagnostics.text())
            self.assertIn("FNV-1a", window.script_diagnostics.text())

            exported_dir = root / "exported_mod"
            window.export_classic_mod_to(exported_dir)
            self.assertTrue((exported_dir / "manifest.json").is_file())
            self.assertTrue((exported_dir / "story_pack.json").is_file())
            self.assertTrue((exported_dir / "scripts.json").is_file())

            pack = studio.ScriptPack.from_json((exported_dir / "scripts.json").read_bytes()).to_dict()
            self.assertEqual(len(pack["scripts"]), 1)
            self.assertEqual(pack["scripts"][0]["hook"], "on_halftime")
            report = validator.validate_pack(exported_dir)
            self.assertTrue(report["valid"], report["errors"])

            # Preview in Classic delegates project containing the authored ScriptPack.
            with patch.object(studio, "preview_in_classic_engine") as preview_fn:
                window.preview_classic_button.click()
                preview_fn.assert_called_once()
                preview_project = preview_fn.call_args.args[0]
                self.assertEqual(preview_project.manifest.to_dict()["pack_id"], "rebirth.test.scripts")
                self.assertEqual(preview_project.scripts.to_dict()["scripts"][0]["hook"], "on_halftime")

            # Clearing script source omits scripts.json cleanly and still validates.
            window.script_source.clear()
            self.assertTrue(window.validate_classic_script())
            exported_plain = root / "exported_plain"
            window.export_classic_mod_to(exported_plain)
            self.assertFalse((exported_plain / "scripts.json").exists())
            self.assertTrue(validator.validate_pack(exported_plain)["valid"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_character_palette_preview_special_move_and_dry_run(self):
        import json
        import rebirth_editor
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertFalse(window.isWindowModified())

            png_blue = window.render_character_preview_png()
            self.assertTrue(png_blue.startswith(b"\x89PNG"))
            window.character_palette_preset.setCurrentIndex(
                window.character_palette_preset.findData("musashi_crimson")
            )
            png_red = window.render_character_preview_png()
            self.assertNotEqual(png_blue, png_red)
            window.character_expression.setCurrentIndex(
                window.character_expression.findData("shouting")
            )
            self.assertNotEqual(png_red, window.render_character_preview_png())

            # Dry-run script simulator compares story vs original lock cleanly.
            window.script_hook.setCurrentIndex(window.script_hook.findData("on_halftime"))
            window.script_source.setPlainText(
                "if (difficulty_id != 0) { halftime_recovery_bonus_bps = 1000bp; banner_code = 4; banner_triggered = true; }"
            )
            window.dry_run_difficulty.setCurrentIndex(window.dry_run_difficulty.findData("story"))
            story_res = window.dry_run_classic_script()
            self.assertTrue(story_res["ok"] and story_res["has_notification"])
            self.assertEqual(story_res["halftime_recovery_bonus_bps"], 1000)
            self.assertIn("Banner (ar):", window.script_diagnostics.text())

            window.dry_run_difficulty.setCurrentIndex(window.dry_run_difficulty.findData("original"))
            orig_res = window.dry_run_classic_script()
            self.assertTrue(orig_res["ok"] and not orig_res["has_notification"])
            self.assertEqual(orig_res["halftime_recovery_bonus_bps"], 0)

            # Character override + scripts export cleanly and pass classic_mod_validator.
            window.character_override_enabled.setChecked(True)
            window.character_id.setValue(32)
            window.character_names["en"].setText("Jun Misugi Custom")
            window.character_names["ar"].setText("مازن المخصص")
            window.character_names["ja"].setText("三杉淳")
            exported = root / "rebirth_full_mod"
            window.export_classic_mod_to(exported)
            self.assertTrue((exported / "manifest.json").is_file())
            self.assertTrue((exported / "story_pack.json").is_file())
            self.assertTrue((exported / "roster_override.json").is_file())
            self.assertTrue((exported / "characters.json").is_file())
            self.assertTrue((exported / "scripts.json").is_file())
            roster = json.loads((exported / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster["players"][0]["actor_id"], 32)
            chars = json.loads((exported / "characters.json").read_text(encoding="utf-8"))
            self.assertIn("jersey", chars["characters"][0]["kit_palette"])
            report = validator.validate_pack(exported)
            self.assertTrue(report["valid"], report["errors"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_shader_preset_rtl_lint_and_audio_pack_export(self):
        import json
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertFalse(window.isWindowModified())

            png_plain = window.render_character_preview_png()
            window.shader_preset.setCurrentIndex(window.shader_preset.findData("crt_scanlines"))
            png_crt = window.render_character_preview_png()
            self.assertNotEqual(png_plain, png_crt)

            window.prompts["en"].setText("Score 1 goal now")
            window.prompts["ar"].setText("سجل هدفا قبل نهاية الشوط")
            window.prompts["ja"].setText("今すぐ得点しよう")
            clean = window.lint_classic_mod_text()
            self.assertTrue(clean["ok"])
            self.assertEqual(clean["diagnostics"], [])

            window.prompts["ar"].setText("النتيجة 2-1 الآن")
            flagged = window.lint_classic_mod_text()
            self.assertTrue(any(d["code"] == "BIDI_SCORE_UNSAFE" for d in flagged["diagnostics"]))
            self.assertIn("BIDI_SCORE_UNSAFE", window.script_diagnostics.text())

            window.prompts["ar"].setText("سجل هدفا قبل نهاية الشوط")
            window.bundle_audio_cues.setChecked(True)
            exported = root / "rebirth_shader_audio"
            window.export_classic_mod_to(exported)
            self.assertTrue((exported / "shader_preset.json").is_file())
            self.assertTrue((exported / "audio_pack" / "audio_manifest.json").is_file())
            manifest = json.loads((exported / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["layers"]["shader"], "shader_preset.json")
            self.assertEqual(manifest["layers"]["audio"], "audio_pack/audio_manifest.json")
            report = validator.validate_pack(exported)
            self.assertTrue(report["valid"], report["errors"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_lineup_rules_export_and_pack_inspector(self):
        import json

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertFalse(window.isWindowModified())

            window.include_lineup_rules.setChecked(True)
            window.team_formation.setCurrentIndex(window.team_formation.findData(2))
            window.team_tactic.setCurrentIndex(window.team_tactic.findData(1))
            window.rules_preset.setCurrentIndex(window.rules_preset.findData("story"))

            exported = root / "rebirth_lineup_mod"
            window.export_classic_mod_to(exported)
            self.assertTrue((exported / "roster_override.json").is_file())
            self.assertTrue((exported / "rules.json").is_file())
            roster = json.loads((exported / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster["teams"][0]["formation_id"], 2)
            self.assertEqual(roster["teams"][0]["ai_strategy_id"], 1)
            rules_doc = json.loads((exported / "rules.json").read_text(encoding="utf-8"))
            self.assertEqual(rules_doc["preset"], "story")

            inspect_ok = window.inspect_exported_mod_pack()
            self.assertTrue(inspect_ok["valid"], inspect_ok["formatted_report"])
            self.assertIn("PASS", window.script_diagnostics.text())

            (exported / "rules.json").write_text("{broken", encoding="utf-8")
            inspect_bad = window.inspect_exported_mod_pack()
            self.assertFalse(inspect_bad["valid"])
            self.assertIn("[json]", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_34stage_override_and_self_audit(self):
        import json

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertFalse(window.isWindowModified())

            window.prompts["en"].setText("Score 1 goal now")
            window.prompts["ar"].setText("سجل هدفا الآن")
            window.prompts["ja"].setText("今すぐ得点")
            window.stage_override_enabled.setChecked(True)
            window.stage_index.setValue(33)
            window.stage_enemy_scale_bps.setValue(13500)
            window.stage_ht_recovery.setValue(120)
            window.stage_xp_mult_bps.setValue(20000)

            audit_ok = window.run_studio_self_audit()
            self.assertTrue(audit_ok["ok"], audit_ok["formatted_report"])
            self.assertIn("SELF-AUDIT PASS", window.script_diagnostics.text())

            exported = root / "rebirth_stage33_mod"
            window.export_classic_mod_to(exported)
            roster = json.loads((exported / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster["stage_overrides"][0]["stage_index"], 33)
            self.assertTrue((exported / "scripts.json").is_file())
            self.assertTrue((exported / "rules.json").is_file())
            self.assertTrue(window.inspect_exported_mod_pack()["valid"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_import_classic_mod_and_reexport(self):
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
            window.import_classic_mod(kit_dir)
            self.assertEqual(window.mod_pack_id.text(), "example.classic.starter-kit")
            self.assertEqual(window.shader_preset.currentData(), "crt_scanlines")
            self.assertTrue(window.bundle_audio_cues.isChecked())
            self.assertTrue(window.include_lineup_rules.isChecked())

            exported = root / "rebirth_reexported_kit"
            window.export_classic_mod_to(exported)
            for fname in ("manifest.json", "story_pack.json", "scripts.json", "shader_preset.json", "rules.json", "audio_pack/audio_manifest.json"):
                self.assertTrue((exported / fname).is_file(), f"Missing {fname}")
            report = validator.validate_pack(exported)
            self.assertTrue(report["valid"], report["errors"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_baseline_diff_and_name_bank_csv(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
            window.import_classic_mod(kit_dir)
            self.assertEqual(window.baseline_mod_dir, kit_dir)

            # Import CSV dub names and export back out.
            csv_in = root / "actor_names.csv"
            csv_in.write_text(
                "actor_id,en,ar,ja\n32,Tsubasa Dub,ماجد المدبلج,翼ダブ\n4,Kojiro Hyuga,بسام,日向小次郎\n",
                encoding="utf-8",
            )
            imported = window.import_name_bank_csv_from(csv_in)
            self.assertEqual(len(imported), 2)
            self.assertEqual(window.character_names["ar"].text(), "ماجد المدبلج")
            csv_out = root / "actor_names_out.csv"
            window.export_name_bank_csv_to(csv_out)
            self.assertTrue(csv_out.is_file())

            # Edit script & manifest title, then verify Diff vs Baseline detects name_overrides, scripts, manifest.
            window.prompts["en"].setText("Modified Rebirth Classic Mod")
            window.script_source.setPlainText("halftime_recovery_bonus_bps = 400bp;")
            diff_res = window.diff_against_baseline()
            self.assertTrue(diff_res["has_changes"], diff_res["formatted_report"])
            changed = {e["category"] for e in diff_res["entries"]}
            self.assertIn("name_overrides", changed)
            self.assertIn("manifest", changed)
            self.assertIn("scripts", changed)
            self.assertIn("Diff vs baseline:", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_portrait_quantizer_and_audio_cue_router(self):
        import classic_asset_pack_builder as builder
        import classic_creator_studio as studio
        import classic_mod_validator as validator
        import classic_scene_renderer as renderer

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            window.character_names["en"].setText("Misugi")
            window.character_names["ar"].setText("مازن")
            window.character_names["ja"].setText("三杉")
            drop_png = root / "hero_raw.png"
            drop_png.write_bytes(renderer.ImageRGBA(32, 32, bytes((35, 110, 215, 255)) * (32 * 32)).to_png())
            wav_payload, _ = studio.synthesize_classic_cue_wav("keeper_catch", sample_rate=44100)
            drop_wav = root / "custom_catch.wav"
            drop_wav.write_bytes(wav_payload)

            rel = window.import_and_quantize_portrait(drop_png, target_size=16)
            self.assertEqual(rel, "assets/portraits/actor_32_neutral.png")
            self.assertEqual(builder.inspect_png(window.staged_portrait_assets[rel]).width, 16)

            window.set_audio_cue_route("kickoff", "synth", "pre_match_briefing")
            window.set_audio_cue_route("keeper_catch", "wav", str(drop_wav))
            self.assertTrue(window.run_studio_self_audit()["ok"])

            exported = root / "rebirth_block28_mod"
            window.export_classic_mod_to(exported)
            self.assertTrue((exported / rel).is_file())
            self.assertTrue((exported / "audio_pack" / "pre_match_briefing.wav").is_file())
            self.assertTrue((exported / "audio_pack" / "keeper_catch.wav").is_file())
            report = validator.validate_pack(exported)
            self.assertTrue(report["valid"], report["errors"])

            window.import_classic_mod(exported)
            self.assertIn(rel, window.staged_portrait_assets)
            self.assertIn("keeper_catch", window.audio_routes)

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_imports_classic_arabic_dub_template_csv_with_human_dub_fallback(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            template_csv = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit" / "arabic_dub_template.csv"
            with template_csv.open("r", encoding="utf-8-sig", newline="") as fh:
                raw_rows = list(csv.DictReader(fh))
            raw_by_id = {int(r["type_id"]): r for r in raw_rows}
            self.assertEqual(raw_by_id[32]["current_arabic_default"], "جون ميسوغي")

            imported = window.import_name_bank_csv_from(template_csv)
            self.assertEqual(len(imported), 63)
            expected_32 = raw_by_id[32]["human_arabic_dub"].strip() or "جون ميسوغي"
            self.assertEqual(window.character_names["ar"].text(), expected_32)

            # Synthetic blank CSV confirms empty human_arabic_dub falls back to transliterated Japanese default.
            blank_csv = root / "blank_dub.csv"
            with blank_csv.open("w", encoding="utf-8-sig", newline="") as fh:
                writer = csv.DictWriter(fh, fieldnames=list(raw_rows[0].keys()), lineterminator="\n")
                writer.writeheader()
                for row in raw_rows:
                    writer.writerow(dict(row, human_arabic_dub=""))
            blank_imported = window.import_name_bank_csv_from(blank_csv)
            self.assertEqual(len(blank_imported), 63)
            self.assertEqual(window.character_names["ar"].text(), "جون ميسوغي")

            custom_csv = root / "edited_dub.csv"
            custom_csv.write_text(
                "\ufefftype_id,role_hint,english,japanese,current_arabic_default,human_arabic_dub,notes\n"
                "1,FW,Tsubasa Oozora,大空翼,تسوباسا أوزورا,,Fallback to transliterated\n"
                "32,MF,Jun Misugi,三杉淳,جون ميسوغي,مازن المعتمد,Human approved dub\n",
                encoding="utf-8",
            )
            edited = {r["actor_id"]: r for r in window.import_name_bank_csv_from(custom_csv)}
            self.assertEqual(edited[1]["ar"], "تسوباسا أوزورا")
            self.assertEqual(edited[32]["ar"], "مازن المعتمد")
            self.assertEqual(window.character_names["ar"].text(), "مازن المعتمد")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_arabic_moves_review_csv_and_mod_wizard_pipeline(self):
        import json
        import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)

            review_widget = window.open_arabic_moves_review(show=False)
            self.assertGreaterEqual(len(review_widget.rows()), 60)
            review_widget.set_category_filter("tactics")
            self.assertIn("tactics_title", review_widget.visible_row_ids())
            review_widget.set_category_filter("")
            review_widget.set_row_approval("move_golden_combi", "الثنائي الذهبي المعتمد", "Rebirth review")

            saved_csv = root / "rebirth_moves_review.csv"
            review_widget.save_csv(saved_csv)
            self.assertTrue(saved_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

            # Validation failure blocks wizard export.
            window.mod_pack_id.setText("invalid pack id!")
            blocked_dir = root / "rebirth_wizard_blocked"
            blocked = window.open_classic_mod_wizard(output_dir=str(blocked_dir), dry_run=True)
            self.assertFalse(blocked["ok"])
            self.assertEqual(blocked["stage"], "validate")
            self.assertFalse(blocked_dir.exists())

            # Valid pack_id exports, validates, applies approved Arabic override, and prepares launch CLI.
            window.mod_pack_id.setText("rebirth.wizard.mod")
            good_dir = root / "rebirth_wizard_good"
            launched = []
            res = window.open_classic_mod_wizard(
                output_dir=str(good_dir),
                launch=True,
                dry_run=True,
                runner=lambda cmd: launched.append(cmd),
            )
            self.assertTrue(res["ok"], res)
            self.assertTrue(res["launched"])
            self.assertEqual(len(launched), 1)
            self.assertIn("--mod-pack", launched[0])
            self.assertTrue(validator.validate_pack(good_dir)["valid"])
            roster_doc = json.loads((good_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "الثنائي الذهبي المعتمد")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_arabic_dub_readiness_card_and_nonblocking_japanese_defaults(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            review_widget = window.open_arabic_moves_review(show=False)
            report = review_widget.readiness_report()
            self.assertTrue(report["ok"])
            actors_approved = report["actors"]["approved_custom"]
            moves_approved = report["moves_and_ui"]["approved_custom"]
            self.assertGreaterEqual(actors_approved, 0)
            self.assertLessEqual(actors_approved, 63)
            self.assertGreaterEqual(moves_approved, 0)
            self.assertLessEqual(moves_approved, 60)
            self.assertEqual(report["totals"]["approved_custom"], actors_approved + moves_approved)
            self.assertEqual(report["totals"]["japanese_default"], 63 - actors_approved)
            self.assertEqual(report["totals"]["pending_review"], 60 - moves_approved)
            self.assertIn("READY", review_widget.readiness_summary_label.text())

            # Isolated synthetic blank CSV copy verifies exact 0-custom readiness counts.
            try:
                import classic_creator_studio as studio
            except ImportError:
                from tools import classic_creator_studio as studio
            blank_dir = root / "blank_readiness_kit"
            blank_dir.mkdir(parents=True, exist_ok=True)
            with studio.default_arabic_dub_template_csv_path().open("r", encoding="utf-8-sig", newline="") as fh:
                blank_dub_rows = [dict(r, human_arabic_dub="") for r in csv.DictReader(fh)]
            blank_rev_rows = [
                dict(r, human_approved_arabic_dub="")
                for r in studio.load_arabic_moves_and_ui_review_csv(studio.default_arabic_moves_review_csv_path())
            ]
            blank_dub = studio.save_arabic_dub_template_csv(blank_dub_rows, blank_dir / "arabic_dub_template.csv", create_backup=False)
            blank_rev = studio.save_arabic_moves_and_ui_review_csv(blank_rev_rows, blank_dir / "arabic_moves_and_ui_review.csv", create_backup=False)
            blank_report = studio.analyze_arabic_dub_readiness(
                dub_template_path=blank_dub,
                review_csv_path=blank_rev,
                require_files=True,
            )
            self.assertTrue(blank_report["ok"], blank_report["formatted_report"])
            self.assertEqual(blank_report["totals"]["approved_custom"], 0)
            self.assertEqual(blank_report["totals"]["japanese_default"], 63)
            self.assertEqual(blank_report["totals"]["pending_review"], 60)

            # Wizard succeeds even with 0 approved overrides (Japanese-default packs export cleanly).
            window.mod_pack_id.setText("rebirth.jpdefault.mod")
            good_dir = root / "rebirth_jp_default_pack"
            res = window.open_classic_mod_wizard(output_dir=str(good_dir), dry_run=True)
            self.assertTrue(res["ok"], res)
            self.assertTrue(res["readiness"]["ok"])
            self.assertFalse((good_dir / "roster_override.json").exists())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_template_gallery_and_backup_restore(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dest = root / "rebirth_rival_gallery_kit"
            created = window.open_template_gallery(
                preset_id="custom_rival_campaign_kit",
                dest_dir=str(dest),
                dry_run=True,
            )
            self.assertEqual(created["preset_id"], "custom_rival_campaign_kit")
            self.assertEqual(window.last_exported_mod_dir, dest)
            self.assertIsNotNone(window.arabic_review_widget)

            review_csv = Path(created["review_csv"])
            window.arabic_review_widget.set_row_approval("move_tiger_shot", "زئير النمر المعدل")
            window.arabic_review_widget.save_csv(review_csv)
            backups = studio.list_studio_backups(review_csv)
            self.assertEqual(len(backups), 1)

            window.restore_backup_for_file(review_csv, backups[0]["path"])
            self.assertEqual(len(window.arabic_review_widget.approved_rows()), 0)
            self.assertTrue(review_csv.read_bytes().startswith(b"\xef\xbb\xbf"))

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_mod_diff_summary_and_shareable_export(self):
        import zipfile

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dest = root / "rebirth_share_src"
            window.open_template_gallery(
                preset_id="custom_rival_campaign_kit",
                dest_dir=str(dest),
                dry_run=True,
            )
            window.arabic_review_widget.set_row_approval("move_tiger_shot", "تسديدة النمر للمشاركة")
            window.arabic_review_widget.save_csv(dest / "arabic_moves_and_ui_review.csv")
            window.arabic_review_widget.export_overrides(dest)

            summary = window.open_mod_diff_summary(dest, dry_run=True)
            self.assertTrue(summary["has_changes"])
            self.assertIn("move_tiger_shot", summary["newly_approved_moves_and_ui"])

            zip_out = root / "rebirth_share.zip"
            res = window.export_shareable_package(dest, zip_out, format="zip", dry_run=True)
            self.assertTrue(res["validator_report"]["valid"])
            with zipfile.ZipFile(zip_out, "r") as zf:
                self.assertIn("SHA256SUMS.txt", zf.namelist())
                self.assertFalse(any(".studio_backups" in n for n in zf.namelist()))

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_imports_verified_shareable_zip_and_updates_review_widget(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            src = root / "rebirth_share_src"
            window.open_template_gallery(
                preset_id="classic_arabic_dub_kit",
                dest_dir=str(src),
                dry_run=True,
            )
            zip_out = root / "rebirth_pkg.zip"
            window.export_shareable_package(src, zip_out, format="zip", dry_run=True)

            imported_dir = root / "rebirth_imported_pack"
            res = window.import_shareable_package(zip_out, imported_dir, dry_run=True)
            self.assertTrue(res["sha256_verified"])
            self.assertTrue(res["validator_report"]["valid"])
            self.assertEqual(window.last_exported_mod_dir, imported_dir)
            self.assertIsNotNone(window.arabic_review_widget)
            self.assertIn("Remaining to review:", window.arabic_review_widget.remaining_badge_label.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_arabic_dub_batch_sync_and_backup(self):
        import json
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            pack_dir = root / "rebirth_batch_sync"
            window.open_template_gallery(
                preset_id="classic_arabic_dub_kit",
                dest_dir=str(pack_dir),
                dry_run=True,
            )
            window.arabic_review_widget.set_row_approval("move_tiger_shot", "تسديدة النمر المزامنة")

            preview = window.open_arabic_dub_batch_sync(pack_dir, dry_run=True, apply=False)
            self.assertTrue(preview["ok"], preview["formatted_report"])
            self.assertFalse(preview["applied"])
            self.assertEqual(len(preview["move_and_ui_overrides"]), 1)

            applied = window.open_arabic_dub_batch_sync(pack_dir, dry_run=True, apply=True)
            self.assertTrue(applied["ok"])
            self.assertTrue(applied["applied"])
            self.assertGreaterEqual(len(studio.list_studio_backups(pack_dir / "story_pack.json")), 1)
            roster_doc = json.loads((pack_dir / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["special_moves"][0]["move_name"]["ar"], "تسديدة النمر المزامنة")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_audio_pack_widget_import_preview_and_mod_export(self):
        try:
            import classic_creator_studio as studio
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_creator_studio as studio
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            widget = window.open_audio_pack_editor(show=False)
            self.assertIsNotNone(widget)
            self.assertEqual(widget.slots_table.rowCount(), len(studio.CLASSIC_AUDIO_PACK_SLOTS))

            preview = widget.preview_selected_slot("referee_whistle_short")
            self.assertEqual(preview["cue_id"], "referee_whistle_short")
            self.assertGreater(preview["metadata"]["sample_rate"], 0)

            wav_bytes, _ = studio.synthesize_classic_cue_wav("referee_whistle_short")
            wav_path = root / "rebirth_whistle.wav"
            wav_path.write_bytes(wav_bytes)
            widget.import_wav_to_slot(wav_path, cue_id="referee_whistle_short")

            self.assertIn("referee_whistle_short", window.audio_routes)
            self.assertEqual(window.audio_routes["referee_whistle_short"]["mode"], "wav")
            self.assertIn("wav_bytes", window.audio_routes["referee_whistle_short"])

            audio_out = root / "rebirth_audio_pack"
            exp1 = widget.export_audio_pack(audio_out)
            self.assertTrue(exp1["ok"])
            exp2 = widget.export_audio_pack(audio_out)
            self.assertTrue(exp2["ok"])
            self.assertIsNotNone(exp2["backup_path"])

            mod_out = root / "rebirth_exported_mod"
            window.export_classic_mod_to(mod_out)
            report = validator.validate_pack(mod_out)
            self.assertTrue(report["valid"], report["errors"])
            loaded = studio.load_audio_manifest(mod_out / "audio_pack")
            self.assertIn("referee_whistle_short", loaded["track_overrides"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_story_flowchart_dialog_inspection(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            story_doc = {
                "format_version": 1,
                "entry_scene_id": "kickoff_scene",
                "scenes": [
                    {
                        "scene_id": "kickoff_scene",
                        "lines": [{
                            "speaker": {"en": "Tsubasa", "ar": "ماجد", "ja": "翼"},
                            "body": {"en": "Kickoff!", "ar": "بداية!", "ja": "開始！"},
                            "choices": [
                                {
                                    "choice_id": "pass",
                                    "label": {"en": "Pass", "ar": "تمرير", "ja": "パス"},
                                    "next_scene_id": "halftime_scene",
                                },
                                {
                                    "choice_id": "broken_route",
                                    "label": {"en": "Bad", "ar": "خطأ", "ja": "ミス"},
                                    "next_scene_id": "nonexistent_scene",
                                },
                            ],
                        }],
                    },
                    {
                        "scene_id": "halftime_scene",
                        "lines": [{
                            "speaker": {"en": "Coach", "ar": "المدرب", "ja": "監督"},
                            "body": {"en": "Hold line!", "ar": "تماسكوا!", "ja": "守れ！"},
                        }],
                    },
                    {
                        "scene_id": "orphan_epilogue",
                        "lines": [{
                            "speaker": {"en": "Narrator", "ar": "الراوي", "ja": "語り"},
                            "body": {"en": "Unreachable", "ar": "غير متصل", "ja": "未接続"},
                        }],
                    },
                ],
            }
            dlg = window.open_story_flowchart(story_doc, show=False)
            fw = dlg.flowchart_widget
            self.assertFalse(fw.analysis["ok"])
            self.assertEqual(fw.analysis["orphan_scenes"], ["orphan_epilogue"])
            self.assertEqual(fw.analysis["broken_targets"][0]["target_id"], "nonexistent_scene")
            self.assertIn("kickoff_scene", fw.ascii_preview.toPlainText())
            self.assertTrue(fw.select_node("halftime_scene"))
            self.assertEqual(fw.selected_node_id, "halftime_scene")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_formation_pitch_swap_and_mod_export(self):
        import json
        try:
            import classic_creator_studio as studio
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_creator_studio as studio
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dlg = window.open_formation_editor(show=False)
            pw = dlg.pitch_widget
            pw.resize(680, 420)
            pw.pitch_canvas.resize(480, 300)

            pw.rtl_flip_check.setChecked(True)
            self.assertGreater(pw.slot_center_x(0), pw.slot_center_x(9))

            pw.formation_combo.setCurrentIndex(pw.formation_combo.findData(2))  # 3-5-2
            pw.click_slot("starter", 0)
            pw.click_slot("bench", 0)
            self.assertTrue(window.include_lineup_rules.isChecked())
            self.assertEqual(window.team_formation.currentData(), 2)
            self.assertEqual(window.team_lineup_override["starting_actor_ids"][0], 12)

            mod_out = root / "rebirth_formation_mod"
            window.export_classic_mod_to(mod_out)
            vrep = validator.validate_pack(mod_out)
            self.assertTrue(vrep["valid"], vrep["errors"])
            roster_doc = json.loads((mod_out / "roster_override.json").read_text(encoding="utf-8"))
            self.assertEqual(roster_doc["teams"][0]["formation_id"], 2)
            self.assertEqual(roster_doc["teams"][0]["starting_actor_ids"][0], 12)

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_trilingual_heatmap_and_csv_jump(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dlg = window.open_trilingual_heatmap(show=False)
            hw = dlg.heatmap_widget
            self.assertEqual(hw.heatmap_table.rowCount(), 4)
            self.assertGreater(hw.gaps_table.rowCount(), 0)

            jumped = hw.jump_to_item("move_tiger_shot", "ar")
            self.assertIsNotNone(jumped)
            self.assertIsNotNone(window.arabic_review_widget)
            curr_row = window.arabic_review_widget.table.currentRow()
            self.assertGreaterEqual(curr_row, 0)
            self.assertEqual(window.arabic_review_widget.table.item(curr_row, 0).text(), "move_tiger_shot")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_move_balance_tuner_and_audit_report_export(self):
        try:
            import classic_creator_studio as studio
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_creator_studio as studio
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dlg = window.open_move_balance_tuner(show=False)
            bw = dlg.balance_widget
            bw.apply_selected_tuning(205, 220, move_key="move_drive_shot")

            pack_dir = root / "rebirth_balance_pack"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_dir)
            saved = bw.save_to_roster_override(pack_dir)
            self.assertTrue(saved["ok"])
            self.assertTrue(validator.validate_pack(pack_dir)["valid"])

            out_md = root / "rebirth_audit_report.md"
            rep = window.export_audit_report(pack_dir, out_md)
            self.assertTrue(rep["ok"])
            self.assertTrue(out_md.is_file())
            self.assertIn("# Classic Mod Audit Report", out_md.read_text(encoding="utf-8"))

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_preflight_checklist_and_starter_workspace_clone(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            ws_dir = root / "rebirth_starter_ws"
            cloned = window.clone_starter_workspace(ws_dir, project_name="Rebirth Workspace Cup", dry_run=True)
            self.assertTrue(cloned["ok"])
            self.assertEqual(window.mod_pack_id.text(), "studio.workspace.rebirth_workspace_cup")

            dlg = window.open_preflight_dashboard(ws_dir, show=False)
            pw = dlg.preflight_widget
            self.assertEqual(pw.checklist_table.rowCount(), 8)
            self.assertTrue(pw.analysis["ready"])

            pw.fix_check("audio_pack")
            self.assertIsNotNone(window.audio_pack_widget)

            out_md = root / "rebirth_preflight.md"
            md_res = pw.export_preflight_markdown(out_md, mod_dir=ws_dir)
            self.assertTrue(md_res["ok"])
            self.assertTrue(out_md.is_file())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_snapshot_diff_restore_and_live_preview(self):
        import json
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pack_a = root / "pack_a"
            pack_b = root / "pack_b"
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_a)
            studio.create_mod_kit_from_template("classic_arabic_dub_kit", pack_b)

            manifest_a = pack_a / "manifest.json"
            orig_bytes = manifest_a.read_bytes()
            data_a = json.loads(manifest_a.read_text(encoding="utf-8"))
            data_a["author"] = "Mutated Rebirth Author"
            manifest_a.write_text(json.dumps(data_a, indent=2) + "\n", encoding="utf-8")

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dlg = window.open_snapshot_diff_restore(pack_a, pack_b, show=False)
            dw = dlg.diff_widget
            self.assertIn("manifest.json", dw.analysis["modified_files"])
            res = dw.restore_selected_file("manifest.json")
            self.assertTrue(res["ok"])
            self.assertEqual(manifest_a.read_bytes(), orig_bytes)

            dry = window.launch_live_classic_preview(
                host="sdl",
                language="ar",
                preview_scene="campaign_intro",
                dry_run=True,
            )
            self.assertTrue(dry["ok"])
            self.assertIn("--lang", dry["command"])
            self.assertIn("ar", dry["command"])
            self.assertIn("--story-preview", dry["command"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_workspace_search_and_rules_inspector(self):
        try:
            import classic_creator_studio as studio
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_creator_studio as studio
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)

            # Global search inside Rebirth Editor finds EN/AR/JA & audio entries
            sdlg = window.open_workspace_search("whistle", show=False)
            self.assertGreaterEqual(sdlg.search_widget.results_table.rowCount(), 1)
            self.assertTrue(any(r["category"] == "audio" for r in sdlg.search_widget.last_report["results"]))

            # Rules & Campaign Preset Inspector applies hard preset cleanly to Rebirth lineup/rules + export
            idlg = window.open_rules_campaign_inspector(show=False)
            iw = idlg.inspector_widget
            iw.load_preset_defaults("hard")
            applied = iw.apply_to_workspace()
            self.assertEqual(applied["rules_config"]["preset"], "hard")
            self.assertTrue(window.include_lineup_rules.isChecked())
            self.assertEqual(window.rules_preset.currentData(), "hard")
            _, built_rules = window.build_classic_lineup_and_rules()
            self.assertEqual(built_rules["halftime_recovery_percent"], 65)

            out_pack = root / "rebirth_rules_pack"
            lineup, rules = window.build_classic_lineup_and_rules()
            studio.export_classic_mod_pack(
                window.build_classic_mod_project(),
                out_pack,
                root,
                team_lineup=lineup,
                rules_config=rules,
            )
            self.assertTrue(validator.validate_pack(out_pack)["valid"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_story_simulator_shortcuts_and_theme(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            story_doc = {
                "entry_scene_id": "start",
                "scenes": [
                    {
                        "scene_id": "start",
                        "lines": [
                            {
                                "speaker": {"en": "Majid", "ar": "ماجد", "ja": "翼"},
                                "body": {"en": "Kickoff!", "ar": "ضربة البداية!", "ja": "キックオフ！"},
                                "choices": [
                                    {
                                        "choice_id": "shot",
                                        "label": {"en": "Drive Shot", "ar": "الضربة اللولبية", "ja": "ドライブ"},
                                        "next_scene_id": "goal",
                                        "set_flag": "used_drive_shot",
                                    }
                                ],
                            }
                        ],
                    },
                    {
                        "scene_id": "goal",
                        "lines": [
                            {
                                "speaker": {"en": "Announcer", "ar": "المعلق", "ja": "実況"},
                                "body": {"en": "GOAL!", "ar": "هدف!", "ja": "ゴール！"},
                                "choices": [],
                            }
                        ],
                    },
                ],
            }
            sdlg = window.open_story_simulator(story_doc, start_scene_id="start", language="ar", show=False)
            view_goal = sdlg.simulator_widget.choose_branch("shot")
            self.assertEqual(view_goal["scene_id"], "goal")
            self.assertTrue(view_goal["flags"]["used_drive_shot"])

            hdlg = window.open_shortcuts_help(show=False)
            self.assertGreaterEqual(hdlg.shortcuts_table.rowCount(), 10)
            self.assertEqual(window.toggle_studio_theme()["theme_id"], "high_contrast")
            self.assertEqual(window.set_ui_font_scale(115)["font_scale_percent"], 115)

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_kit_palette_customizer_and_asset_inspector(self):
        try:
            import classic_creator_studio as studio
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_creator_studio as studio
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            dlg = window.open_team_kit_palette_customizer(show=False)
            kw = dlg.kit_widget
            kw.load_preset_colors("brazil_gold")
            res = kw.apply_kit()
            self.assertIsNotNone(res)
            self.assertTrue(window.include_lineup_rules.isChecked())
            lineup, rules = window.build_classic_lineup_and_rules()
            self.assertEqual(lineup["primary_rgb"], {"r": 244, "g": 196, "b": 48})

            out_pack = root / "rebirth_kit_pack"
            studio.export_classic_mod_pack(
                window.build_classic_mod_project(),
                out_pack,
                root,
                team_lineup=lineup,
                rules_config=rules,
            )
            self.assertTrue(validator.validate_pack(out_pack)["valid"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_campaign_bracket_and_export_profiles(self):
        import json
        try:
            import classic_mod_validator as validator
        except ImportError:
            from tools import classic_mod_validator as validator

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            prof = window.apply_export_profile("rebirth_full_pack")
            self.assertEqual(prof["id"], "rebirth_full_pack")
            self.assertTrue(window.include_lineup_rules.isChecked())
            self.assertEqual(window.shader_preset.currentData(), "crt_scanlines")

            bdlg = window.open_campaign_bracket_designer(show=False)
            self.assertEqual(bdlg.bracket_widget.stage_tree.topLevelItemCount(), 5)
            applied = bdlg.bracket_widget.apply_bracket()
            self.assertIsNotNone(applied)
            self.assertEqual(len(window.campaign_bracket_stages), 5)

            out_pack = root / "rebirth_bracket_pack"
            exported = window.export_classic_mod_to(out_pack)
            self.assertTrue(validator.validate_pack(exported)["valid"])
            story_doc = json.loads((exported / "story_pack.json").read_text(encoding="utf-8"))
            self.assertEqual(len(story_doc["campaign_bracket"]), 5)

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_arabic_csv_merge_wizard(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        kit_dir = Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            base_rev = root / "arabic_moves_and_ui_review.csv"
            rows = studio.load_arabic_moves_and_ui_review_csv(kit_dir / "arabic_moves_and_ui_review.csv")
            studio.save_arabic_moves_and_ui_review_csv(rows, base_rev, create_backup=False)
            ext_rev = root / "ext_moves.csv"
            studio.save_arabic_moves_and_ui_review_csv(
                [{**rows[0], "human_approved_arabic_dub": "الضربة اللولبية الرسمية"}],
                ext_rev,
                create_backup=False,
            )

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            mdlg = window.open_arabic_csv_merge_wizard(base_rev, ext_rev, show=False)
            res = mdlg.merge_widget.apply_merge()
            self.assertTrue(res["applied"])
            self.assertIsNotNone(res["backup_path"])
            updated = studio.load_arabic_moves_and_ui_review_csv(base_rev)
            self.assertEqual(updated[0]["human_approved_arabic_dub"], "الضربة اللولبية الرسمية")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_recovery_audit_and_host_smoke(self):
        import json
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_recovery_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth Recovery", preset_id="classic_mod_kit")
            (ws / "rules.json").write_text('{"preset": "custom", "halftime_recovery_percent": 999}', encoding="utf-8")

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            audit = window.run_recovery_audit_and_fix(ws, apply_fixes=True)
            self.assertTrue(audit["ok"])
            self.assertEqual(audit["fix_result"]["applied_count"], 1)
            self.assertEqual(
                json.loads((ws / "rules.json").read_text(encoding="utf-8"))["halftime_recovery_percent"],
                200,
            )

            smoke = window.run_host_smoke_verify(dry_run=True)
            self.assertTrue(smoke["ok"])
            self.assertTrue(smoke["validator_valid"])
            self.assertEqual(smoke["commands"]["ja"][2:5], ["--first-match", "--no-audio", "--render-check"])

            window.setWindowModified(False)
            window.close()


    def test_rebirth_editor_release_summary_and_rtl_fit(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_release_ws"
            out_dir = root / "rebirth_release_out"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth Release", preset_id="classic_mod_kit")

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.release_summary_button.text(), "Release Summary (MD)…")
            rel = window.generate_release_summary(ws, output_dir=out_dir, write=True)
            self.assertTrue(rel["ok"])
            self.assertTrue(rel["validator_valid"])
            out_md = out_dir / "MOD_RELEASE_SUMMARY.md"
            self.assertTrue(out_md.is_file())
            self.assertIn(rel["validator_sha256"], out_md.read_text(encoding="utf-8"))

            dlg = window.open_arabic_moves_review(show=False)
            self.assertIsNotNone(window.arabic_review_widget)
            window.arabic_review_widget.table.setCurrentCell(0, 5)
            self.assertIn("[", window.arabic_review_widget.rtl_fit_hint_label.text())
            dlg.close()

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_load_exported_pack_roundtrip(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.load_exported_pack_button.text(), "Load Exported Pack…")
            window.mod_pack_id.setText("rebirth.block73.roundtrip")
            window.campaign_bracket_stages = list(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
            exported = root / "rebirth_b73_pack"
            window.export_classic_mod_to(exported)

            window.mod_pack_id.setText("temporary.dirty.id")
            window.campaign_bracket_stages = []
            loaded = window.load_exported_mod_pack(exported)
            self.assertTrue(loaded["validator_report"]["valid"])
            self.assertEqual(window.mod_pack_id.text(), "rebirth.block73.roundtrip")
            self.assertEqual(len(window.campaign_bracket_stages), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))

            corrupt = root / "bad_rebirth_pack"
            corrupt.mkdir()
            with self.assertRaises(studio.ValidationError):
                window.load_exported_mod_pack(corrupt)
            self.assertEqual(window.mod_pack_id.text(), "rebirth.block73.roundtrip")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_balance_pacing_comparator(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.balance_comparator_button.text(), "Balance Pacing Diff")
            window.include_lineup_rules.setChecked(True)
            window.rules_config_overrides = {
                "preset": "custom",
                "halftime_recovery_percent": 175,
                "carrier_speed_scale_permille": 2400,
                "defender_speed_scale_permille": 800,
                "pass_speed_scale_permille": 1000,
            }
            comp = window.compare_balance_pacing()
            self.assertTrue(comp["ok"])
            self.assertTrue(comp["non_blocking"])
            self.assertGreater(comp["alert_count"], 0)
            self.assertIn("Balance Pacing Comparator", window.script_diagnostics.text())
            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_cross_ref_check_and_draft_snapshot(self):
        import json
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_xref_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth XRef", preset_id="classic_mod_kit")
            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "bad_rebirth_rule",
                "priority": 1,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "goal"},
                "then": [{"kind": "play_cutscene", "scene_id": "missing_rebirth_scene"}],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.cross_ref_button.text(), "Cross-Ref Check")
            self.assertEqual(window.save_draft_button.text(), "Save Draft Snapshot")
            self.assertEqual(window.restore_draft_button.text(), "Restore Draft Snapshot")

            xref = window.run_cross_reference_check(ws)
            self.assertFalse(xref["ok"])
            self.assertIn("DANGLING_TRIGGER_SCENE", window.script_diagnostics.text())

            draft_ws = root / "rebirth_draft_ws"
            draft_ws.mkdir()
            window.mod_pack_id.setText("rebirth.draft.snapshot")
            window.campaign_bracket_stages = list(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
            saved = window.save_draft_snapshot(draft_ws, notes="rebirth wip")
            self.assertTrue(saved["ok"])

            window.mod_pack_id.setText("wiped.id")
            window.campaign_bracket_stages = []
            restored = window.restore_draft_snapshot(draft_ws)
            self.assertTrue(restored["ok"])
            self.assertEqual(window.mod_pack_id.text(), "rebirth.draft.snapshot")
            self.assertEqual(len(window.campaign_bracket_stages), len(studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES))

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_stage_ai_tactics_profile(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            clamped = window.apply_stage_ai_tactics_profile({
                "formation_stance": "counter",
                "pressure_intensity_pct": 999,
                "keeper_aggression_bias": -80,
                "signature_move_freq_pct": 180,
            })
            self.assertEqual(clamped["profile"]["formation_stance"], "counter")
            self.assertEqual(clamped["profile"]["pressure_intensity_pct"], 300)
            self.assertEqual(clamped["profile"]["keeper_aggression_bias"], -50)
            self.assertEqual(clamped["profile"]["signature_move_freq_pct"], 180)
            built = window.build_stage_ai_tactics_profile(strict=True)
            self.assertEqual(built["profile"]["formation_stance"], "counter")
            self.assertEqual(window.stage_ai_pressure_pct.value(), 300)
            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_playtest_cleanup_retry_and_pre_export_readiness(self):
        import json
        import shutil
        from rebirth_editor import PlaytestDirectory
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            # 1. Transient WinError 32 PermissionError retries before clean removal
            pt = PlaytestDirectory(root)
            marker = Path(pt.name) / "recording.tmp"
            marker.write_bytes(b"busy")
            real_rmtree = shutil.rmtree
            attempts = {"count": 0}

            def flaky_rmtree(target, ignore_errors=False, **kwargs):
                attempts["count"] += 1
                if attempts["count"] < 3 and not ignore_errors:
                    raise PermissionError(32, "The process cannot access the file because it is being used by another process")
                return real_rmtree(target, ignore_errors=ignore_errors, **kwargs)

            with patch("rebirth_editor.shutil.rmtree", side_effect=flaky_rmtree), patch("rebirth_editor.time.sleep"):
                pt.cleanup()
            self.assertEqual(attempts["count"], 3)
            self.assertFalse(Path(pt.name).exists())

            # 2. Persistent PermissionError falls back cleanly without crashing
            pt2 = PlaytestDirectory(root)
            fallback_calls = []

            def always_locked(target, ignore_errors=False, **kwargs):
                fallback_calls.append(bool(ignore_errors))
                if not ignore_errors:
                    raise PermissionError(32, "locked")

            with patch("rebirth_editor.shutil.rmtree", side_effect=always_locked), patch("rebirth_editor.time.sleep"):
                pt2.cleanup(max_attempts=3, retry_delay=0)
            self.assertEqual(fallback_calls, [False, False, False, True])
            real_rmtree(pt2.name, ignore_errors=True)

            # 3. Unified Pre-Export Readiness wired cleanly into Rebirth Editor
            ws = root / "rebirth_ready_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth Ready", preset_id="classic_mod_kit")
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.pre_export_readiness_button.text(), "Pre-Export Readiness")
            ready = window.run_pre_export_readiness(ws)
            self.assertTrue(ready["ready"])
            self.assertIn("Pre-Export Readiness", window.script_diagnostics.text())

            tdoc = json.loads((ws / "triggers.json").read_text(encoding="utf-8"))
            tdoc["rules"].append({
                "rule_id": "rebirth_broken_ready",
                "priority": 1,
                "fire_policy": "once_per_match",
                "when": {"kind": "match_event", "event": "goal"},
                "then": [{"kind": "play_cutscene", "scene_id": "missing_rebirth_ready"}],
            })
            (ws / "triggers.json").write_text(json.dumps(tdoc, indent=2), encoding="utf-8")
            blocked = window.run_pre_export_readiness(ws)
            self.assertEqual(blocked["status"], "blocked")
            self.assertFalse(blocked["ready"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_asset_footprint_inspector(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_fp_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth Footprint", preset_id="classic_mod_kit")
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.footprint_button.text(), "Asset Footprint")
            ok_fp = window.inspect_mod_footprint(ws)
            self.assertTrue(ok_fp["ok"])
            self.assertEqual(ok_fp["wav_file_count"], 2)

            (ws / "audio_pack" / "whistle.wav").write_bytes(b"CORRUPT_AUDIO")
            bad_fp = window.inspect_mod_footprint(ws)
            self.assertFalse(bad_fp["ok"])
            self.assertIn("INVALID_AUDIO_WAV_HEADER", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_preset_delta_summary_and_bookmark(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_delta_ws"
            studio.clone_starter_kit_workspace(ws, project_name="Rebirth Delta", preset_id="classic_mod_kit")
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.preset_delta_button.text(), "Classic vs Rebirth Delta")

            # Change AI tactics & rules, verify delta summary updates script_diagnostics
            window.apply_stage_ai_tactics_profile({
                "stage_id": 3,
                "formation_stance": "pressing",
                "pressure_intensity_pct": 140,
                "keeper_aggression_bias": 15,
                "signature_move_freq_pct": 150,
            })
            window.include_lineup_rules.setChecked(True)
            window.rules_config_overrides = {"halftime_recovery_percent": 75, "enable_extra_time": False}
            delta_res = window.show_preset_delta_summary()
            self.assertTrue(delta_res["has_deltas"])
            self.assertGreaterEqual(len(delta_res["ai_deltas"]), 4)
            self.assertGreaterEqual(len(delta_res["rules_deltas"]), 2)
            self.assertIn("Classic 1990 vs Active Preset Delta Summary", window.script_diagnostics.text())

            # Bookmark translator row inside Arabic review dialog and round-trip via draft snapshot
            rw = window.ensure_arabic_moves_review_widget(ws / "arabic_moves_and_ui_review.csv")
            all_rows = rw.rows()
            target_row = all_rows[2]
            self.assertTrue(rw.select_row(target_row["id"]))
            snap = window.save_draft_snapshot(ws, notes="Rebirth Block 85 bookmark")
            self.assertEqual(snap["arabic_review_cursor"]["row_id"], target_row["id"])

            rw.select_row(all_rows[0]["id"])
            self.assertEqual(rw.current_bookmark()["row_id"], all_rows[0]["id"])
            restored = window.restore_draft_snapshot(ws)
            self.assertEqual(restored["arabic_review_cursor"]["row_id"], target_row["id"])
            self.assertEqual(rw.current_bookmark()["row_id"], target_row["id"])

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_glossary_check_and_starter_cloner(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dest = root / "rebirth_cloned_mod"
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.glossary_check_button.text(), "Arabic Glossary")
            self.assertEqual(window.new_starter_mod_button.text(), "New Mod from Starter")

            cloned = window.new_mod_from_starter_kit(
                dest,
                pack_id="rebirth.starter.clone",
                name="Rebirth Cloned Mod",
                author="Rebirth Tester",
                version="1.4.0",
            )
            self.assertTrue(cloned["ok"])
            self.assertEqual(cloned["pack_id"], "rebirth.starter.clone")
            self.assertEqual(window.mod_pack_id.text(), "rebirth.starter.clone")

            gl = window.run_glossary_consistency_check(dest)
            self.assertTrue(gl["ok"])
            self.assertEqual(gl["placeholder_count"], 0)
            for finding in gl["findings"]:
                self.assertEqual(finding["severity"], "warning")
                self.assertNotEqual(finding["code"], "LEFTOVER_PLACEHOLDER")

            try:
                import classic_creator_studio as studio
            except ImportError:
                from tools import classic_creator_studio as studio
            dub_path = dest / "arabic_dub_template.csv"
            with dub_path.open("r", encoding="utf-8-sig", newline="") as fh:
                dub_rows = [dict(r, human_arabic_dub="") for r in csv.DictReader(fh)]
            studio.save_arabic_dub_template_csv(dub_rows, dub_path, create_backup=False)
            rev_path = dest / "arabic_moves_and_ui_review.csv"
            rev_rows = [dict(r, human_approved_arabic_dub="") for r in studio.load_arabic_moves_and_ui_review_csv(rev_path)]
            studio.save_arabic_moves_and_ui_review_csv(rev_rows, rev_path, create_backup=False)
            blank_gl = window.run_glossary_consistency_check(dest)
            self.assertTrue(blank_gl["ok"])
            self.assertEqual(blank_gl["warning_count"], 0)
            self.assertIn("Arabic Glossary Consistency", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_export_audit_bundle_and_help_shortcuts(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_audit_ws"
            out_dir = root / "rebirth_audit_out"
            studio.clone_starter_mod_template(
                Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit",
                ws,
                pack_id="rebirth.audit.bundle",
                name="Rebirth Audit Bundle",
            )
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.help_menu.title(), "Help")
            self.assertEqual(window.help_shortcuts_action.text(), "Keyboard Shortcuts")
            self.assertEqual(window.export_audit_bundle_button.text(), "Export Audit Bundle…")

            hdlg = window.open_shortcuts_help(show=False)
            self.assertGreaterEqual(hdlg.shortcut_reference["count"], 15)

            res = window.export_audit_bundle(ws, output_dir=out_dir, write=True)
            self.assertTrue(res["ok"])
            self.assertTrue(Path(res["json_path"]).is_file())
            self.assertTrue(Path(res["markdown_path"]).is_file())
            self.assertIn("Export Verification Audit Report", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_revert_row_and_audio_pcm_card(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_b91_ws"
            studio.clone_starter_mod_template(
                Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit",
                ws,
                pack_id="rebirth.b91.test",
                name="Rebirth B91",
            )
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.audio_pcm_button.text(), "Audio PCM Card")

            pcm = window.inspect_audio_pack_pcm(ws)
            self.assertTrue(pcm["ok"])
            self.assertEqual(pcm["valid_wav_count"], 2)
            self.assertIn("Hz", window.script_diagnostics.text())

            rw = window.ensure_arabic_moves_review_widget(ws / "arabic_moves_and_ui_review.csv")
            r0 = rw.rows()[0]
            self.assertTrue(rw.set_row_approval(r0["id"], "تعديل مؤقت"))
            rev = window.revert_arabic_review_row_to_default(r0["id"])
            self.assertTrue(rev["found"])
            self.assertEqual(rw.rows()[0]["human_approved_arabic_dub"], "")

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_backup_pruner_and_cup_tier_filter(self):
        import json
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_b93_ws"
            ws.mkdir()
            target = ws / "rules.json"
            for i in range(4):
                target.write_text(json.dumps({"rev": i}), encoding="utf-8")
                studio.backup_studio_file(target)

            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.manage_backups_button.text(), "Manage Backups")
            pruned = window.manage_backups(ws, keep_count=2)
            self.assertTrue(pruned["ok"])
            self.assertEqual(pruned["kept_count"], 2)
            self.assertEqual(pruned["removed_count"], 2)
            self.assertIn("Backup Pruner", window.script_diagnostics.text())

            wy = window.filter_campaign_stages_by_tier(
                "World Youth",
                stages=[{"stage_id": 0}, {"stage_id": 14}, {"stage_id": 28}],
            )
            self.assertEqual(wy["matched_count"], 1)
            self.assertEqual(window.stage_index.value(), 28)

            window.setWindowModified(False)
            window.close()

    def test_rebirth_editor_portable_mod_zip_export_and_verify(self):
        try:
            import classic_creator_studio as studio
        except ImportError:
            from tools import classic_creator_studio as studio

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            ws = root / "rebirth_zip_ws"
            out_zip = root / "rebirth_portable.zip"
            studio.clone_starter_mod_template(
                Path(__file__).resolve().parent.parent / "examples" / "classic_mod_kit",
                ws,
                pack_id="rebirth.zip.bundle",
                name="Rebirth Zip Bundle",
            )
            window = Editor(root / "captain-match-window.exe", recording_dir=root)
            self.assertEqual(window.export_zip_button.text(), "Export Mod .zip…")
            self.assertEqual(window.verify_zip_button.text(), "Verify Mod .zip…")

            exp = window.export_mod_zip(ws, out_zip)
            self.assertTrue(exp["ok"])
            self.assertTrue(out_zip.is_file())
            self.assertIn("exported portable mod .zip", window.script_diagnostics.text())

            ver = window.verify_mod_zip(out_zip)
            self.assertTrue(ver["valid"])
            self.assertTrue(ver["has_export_audit"])
            self.assertIn("PASS", window.script_diagnostics.text())

            window.setWindowModified(False)
            window.close()


if __name__ == "__main__":
    unittest.main()
