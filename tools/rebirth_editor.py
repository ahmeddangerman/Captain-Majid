"""Desktop editor for editable Rebirth match objectives."""

import argparse
import copy
import os
from pathlib import Path
import shutil
import stat
import sys
import tempfile
import time

from PySide6.QtCore import QProcess, QStandardPaths, QTimer, Qt
from PySide6.QtGui import QFont, QImage, QKeySequence, QPixmap, QShortcut
from PySide6.QtWidgets import (
    QApplication, QCheckBox, QComboBox, QDialog, QFileDialog, QFormLayout, QGridLayout, QHBoxLayout,
    QFrame, QLabel, QLineEdit, QMainWindow, QMessageBox, QPlainTextEdit, QPushButton, QScrollArea,
    QSizePolicy, QSpinBox, QStyleFactory, QVBoxLayout, QWidget,
)

from rebirth_scenario import (
    DEADLINES, DIFFICULTIES, DRIBBLE_SPEEDS, FIXTURES, LANGUAGES, LIMITS, OBJECTIVES,
    Scenario, read_scenario, write_scenario,
)
try:
    import classic_asset_pack_builder as asset_builder
except ImportError:
    from tools import classic_asset_pack_builder as asset_builder
try:
    import classic_creator_studio as studio
except ImportError:
    from tools import classic_creator_studio as studio
try:
    import classic_scene_renderer as scene_renderer
except ImportError:
    from tools import classic_scene_renderer as scene_renderer


FROZEN = getattr(sys, "frozen", False)
ROOT = Path(sys.executable).resolve().parent if FROZEN else Path(__file__).resolve().parents[1]
EXAMPLES = ROOT / "examples" / "rebirth"
FILTER = "Rebirth scenarios (*.rebirth)"
RECORDING_FILTER = "Match recordings (*.cmjpractice)"


def default_game():
    executable = "captain-match-window.exe" if sys.platform == "win32" else "captain-practice-sdl"
    return ROOT / executable if FROZEN else ROOT / "build" / "rebirth-20261124" / executable


class PlaytestDirectory:
    """A temporary playtest directory that can be retained if saving fails."""

    def __init__(self, parent):
        self.name = tempfile.mkdtemp(prefix="rebirth-play-", dir=parent)

    def cleanup(self, *, max_attempts=8, retry_delay=0.025):
        def remove_readonly(function, path, _error):
            try:
                os.chmod(path, stat.S_IRWXU)
            except OSError:
                pass
            function(path)

        attempts = max(1, int(max_attempts))
        for attempt in range(attempts):
            try:
                shutil.rmtree(self.name, onerror=remove_readonly)
                return
            except FileNotFoundError:
                return
            except (PermissionError, OSError):
                if attempt + 1 < attempts and retry_delay > 0:
                    time.sleep(retry_delay)
        shutil.rmtree(self.name, ignore_errors=True)


def restored_playtest(directory):
    default = directory / "last-playtest.cmjpractice"
    try:
        marker = directory / "recovered-playtest.txt"
        with marker.open("rb") as file:
            raw = file.read(4097)
        if len(raw) > 4096:
            return default
        candidate = (directory / raw.decode("utf-8")).resolve()
        if candidate.is_relative_to(directory.resolve()) and candidate.name == "playtest.cmjpractice" and candidate.is_file():
            return candidate
    except (OSError, UnicodeError, ValueError):
        pass
    return default


def remember_recovered_playtest(directory, recording):
    staging = None
    try:
        relative = recording.resolve().relative_to(directory.resolve())
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=directory, delete=False) as file:
            staging = Path(file.name)
            file.write(str(relative))
        os.replace(staging, directory / "recovered-playtest.txt")
        return True
    except (OSError, ValueError):
        return False
    finally:
        if staging:
            try:
                staging.unlink(missing_ok=True)
            except OSError:
                pass


class Editor(QMainWindow):
    def __init__(self, game, recording_dir=None):
        super().__init__()
        self.game = Path(game).resolve()
        if recording_dir is None:
            app_data = QStandardPaths.writableLocation(QStandardPaths.StandardLocation.GenericDataLocation)
            recording_dir = Path(app_data) / "Captain Majid" / "Rebirth Editor"
        self.recording_dir = Path(recording_dir).resolve()
        self.last_playtest = restored_playtest(self.recording_dir)
        self.path = None
        self.preview_dir = None
        self.reviewing = False
        self.stopping = False
        self.loading = False
        self.process = QProcess(self)
        self.process.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        self.process.finished.connect(self.preview_finished)
        self.process.errorOccurred.connect(self.preview_error)
        self.stop_timer = QTimer(self)
        self.stop_timer.setSingleShot(True)
        self.stop_timer.timeout.connect(self.process.kill)

        recordings = self.menuBar().addMenu("Recordings")
        self.export_action = recordings.addAction("Export last playtest…", self.export_recording)
        self.review_file_action = recordings.addAction("Review recording from file…", self.review_file)
        self.help_menu = self.menuBar().addMenu("Help")
        self.help_shortcuts_action = self.help_menu.addAction("Keyboard Shortcuts", self.open_shortcuts_help)

        panel = QWidget()
        self.setCentralWidget(panel)
        layout = QVBoxLayout(panel)
        layout.setContentsMargins(28, 22, 28, 20)
        layout.setSpacing(12)
        top = QHBoxLayout()
        heading = QLabel("Rebirth match editor")
        heading.setObjectName("title")
        top.addWidget(heading)
        top.addStretch()
        self.new_button = QPushButton("New")
        self.open_button = QPushButton("Open…")
        self.save_button = QPushButton("Save")
        save_as = QPushButton("Save as…")
        for button, action in ((self.new_button, self.new_file), (self.open_button, self.open_file),
                               (self.save_button, self.save), (save_as, self.save_as)):
            button.clicked.connect(action)
            top.addWidget(button)
        layout.addLayout(top)
        self.file_label = QLabel()
        self.file_label.setObjectName("file")
        self.file_label.setTextFormat(Qt.TextFormat.PlainText)
        self.file_label.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Preferred)
        layout.addWidget(self.file_label)

        self.form_scroll = QScrollArea()
        self.form_scroll.setWidgetResizable(True)
        self.form_scroll.setFrameShape(QFrame.Shape.NoFrame)
        form_panel = QWidget()
        form_layout = QVBoxLayout(form_panel)
        form_layout.setContentsMargins(0, 0, 0, 0)
        form_layout.setSpacing(12)
        self.form_scroll.setWidget(form_panel)
        layout.addWidget(self.form_scroll, 1)
        self.section(form_layout, "Match rules")
        self.fixture = QComboBox()
        self.fixture.setAccessibleName("Fixture")
        for identifier in FIXTURES:
            self.fixture.addItem("", identifier)
        self.deadline = QComboBox()
        for identifier, name in DEADLINES.items():
            self.deadline.addItem(name, identifier)
        match_options = QHBoxLayout()
        for label, widget in (("Fixture", self.fixture), ("Objective deadline", self.deadline)):
            field_label = QLabel(label)
            field_label.setBuddy(widget)
            match_options.addWidget(field_label)
            match_options.addWidget(widget, 1)
        form_layout.addLayout(match_options)
        rules = QGridLayout()
        rules.setHorizontalSpacing(20)
        rules.setVerticalSpacing(5)
        self.trigger = QComboBox()
        for trigger, label in OBJECTIVES.items():
            self.trigger.addItem(label, trigger)
        self.target = self.spin("target")
        self.reward = self.spin("reward")
        self.half_seconds = self.spin("half_seconds")
        self.dribble_speed = QComboBox()
        for speed, name in DRIBBLE_SPEEDS.items():
            self.dribble_speed.addItem(name, speed)
        self.dribble_speed.setToolTip("Movement speed when your player has the ball.")
        self.difficulty = QComboBox()
        for value, level in DIFFICULTIES.items():
            self.difficulty.addItem(level, value)
        self.difficulty.setToolTip("How often opponents close down your player in open play.")
        for index, (label, widget) in enumerate((("Objective", self.trigger), ("Target", self.target),
                     ("Points on completion", self.reward), ("Seconds per half", self.half_seconds),
                     ("Dribbling speed", self.dribble_speed), ("Difficulty", self.difficulty))):
            row, col = divmod(index, 3)
            field_label = QLabel(label)
            field_label.setBuddy(widget)
            rules.addWidget(field_label, row * 2, col)
            rules.addWidget(widget, row * 2 + 1, col)
        form_layout.addLayout(rules)
        self.goalkeepers = QCheckBox("Enable goalkeepers")
        self.goalkeepers.setToolTip("Use the shared goalkeeper and save rules for this match.")
        form_layout.addWidget(self.goalkeepers)

        self.section(form_layout, "In-game objective text")
        texts = QFormLayout()
        texts.setHorizontalSpacing(20)
        texts.setVerticalSpacing(10)
        self.prompts = {}
        for code, language in LANGUAGES.items():
            entry = QLineEdit()
            if code == "ar":
                entry.setLayoutDirection(Qt.LayoutDirection.RightToLeft)
                entry.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignAbsolute)
            entry.setAccessibleName(f"{language} objective text")
            self.prompts[code] = entry
            texts.addRow(language, entry)
            entry.textChanged.connect(self.edited)
        form_layout.addLayout(texts)

        self.section(form_layout, "Classic Mod Pack & Script Hook")
        mod_form = QFormLayout()
        mod_form.setHorizontalSpacing(20)
        mod_form.setVerticalSpacing(8)
        self.mod_pack_id = QLineEdit("rebirth.classic.mod")
        self.mod_pack_id.setAccessibleName("Classic mod pack ID")
        self.mod_pack_id.textChanged.connect(self.edited)
        mod_form.addRow("Mod pack ID", self.mod_pack_id)

        hook_row = QHBoxLayout()
        self.script_hook = QComboBox()
        for hook_name in ("on_kickoff", "on_halftime", "on_goal", "on_stamina_tick"):
            self.script_hook.addItem(hook_name, hook_name)
        self.script_hook.setAccessibleName("Classic script hook")
        self.script_hook.currentIndexChanged.connect(self.on_script_changed)
        self.script_enabled = QCheckBox("Enabled in scripts.json")
        self.script_enabled.setChecked(True)
        self.script_enabled.toggled.connect(self.on_script_changed)
        hook_row.addWidget(self.script_hook, 1)
        hook_row.addWidget(self.script_enabled)
        mod_form.addRow("Script hook", hook_row)

        self.script_source = QPlainTextEdit()
        self.script_source.setFont(QFont("Consolas", 10))
        self.script_source.setMaximumHeight(92)
        self.script_source.setAccessibleName("Classic mod script source")
        self.script_source.setPlaceholderText(
            "Optional Classic VM hook script, e.g.:\n"
            "if (difficulty_id != 0) { halftime_recovery_bonus_bps = 1000bp; banner_code = 2; banner_triggered = true; }"
        )
        self.script_source.textChanged.connect(self.on_script_changed)
        mod_form.addRow("Script source", self.script_source)
        form_layout.addLayout(mod_form)

        self.script_diagnostics = QLabel()
        self.script_diagnostics.setTextFormat(Qt.TextFormat.PlainText)
        self.script_diagnostics.setWordWrap(True)
        form_layout.addWidget(self.script_diagnostics)

        self.last_exported_mod_dir = None
        self.baseline_mod_dir = None
        self.name_bank_entries = []
        self.staged_portrait_assets = {}
        self.staged_portraits_by_actor = {}
        self.audio_routes = {}
        lineup_row = QHBoxLayout()
        self.include_lineup_rules = QCheckBox("Include lineup & rules.json")
        self.include_lineup_rules.setChecked(False)
        self.include_lineup_rules.toggled.connect(self.edited)
        self.team_formation = QComboBox()
        for fid, fname in studio.CLASSIC_FORMATIONS:
            self.team_formation.addItem(f"{fid}: {fname}", fid)
        self.team_formation.currentIndexChanged.connect(self.edited)
        self.team_tactic = QComboBox()
        for tid, tname in studio.CLASSIC_DEFENSE_TACTICS:
            self.team_tactic.addItem(f"{tid}: {tname}", tid)
        self.team_tactic.currentIndexChanged.connect(self.edited)
        self.rules_preset = QComboBox()
        for preset_name in ("original", "story", "hard", "custom"):
            self.rules_preset.addItem(preset_name, preset_name)
        self.rules_preset.currentIndexChanged.connect(self.edited)
        lineup_row.addWidget(self.include_lineup_rules)
        lineup_row.addWidget(QLabel("Formation"))
        lineup_row.addWidget(self.team_formation)
        lineup_row.addWidget(QLabel("Tactic"))
        lineup_row.addWidget(self.team_tactic)
        lineup_row.addWidget(QLabel("Rules"))
        lineup_row.addWidget(self.rules_preset)
        form_layout.addLayout(lineup_row)

        stage_row = QHBoxLayout()
        self.stage_override_enabled = QCheckBox("Include 34-stage override")
        self.stage_override_enabled.setChecked(False)
        self.stage_override_enabled.toggled.connect(self.edited)
        self.stage_index = QSpinBox()
        self.stage_index.setRange(0, 33)
        self.stage_index.valueChanged.connect(self.edited)
        self.stage_enemy_scale_bps = QSpinBox()
        self.stage_enemy_scale_bps.setRange(5000, 25000)
        self.stage_enemy_scale_bps.setSingleStep(500)
        self.stage_enemy_scale_bps.setValue(10000)
        self.stage_enemy_scale_bps.valueChanged.connect(self.edited)
        self.stage_ht_recovery = QSpinBox()
        self.stage_ht_recovery.setRange(0, 200)
        self.stage_ht_recovery.setValue(100)
        self.stage_ht_recovery.valueChanged.connect(self.edited)
        self.stage_xp_mult_bps = QSpinBox()
        self.stage_xp_mult_bps.setRange(2500, 40000)
        self.stage_xp_mult_bps.setSingleStep(500)
        self.stage_xp_mult_bps.setValue(10000)
        self.stage_xp_mult_bps.valueChanged.connect(self.edited)
        stage_row.addWidget(self.stage_override_enabled)
        stage_row.addWidget(QLabel("Stage"))
        stage_row.addWidget(self.stage_index)
        stage_row.addWidget(QLabel("Enemy bps"))
        stage_row.addWidget(self.stage_enemy_scale_bps)
        stage_row.addWidget(QLabel("HT %"))
        stage_row.addWidget(self.stage_ht_recovery)
        stage_row.addWidget(QLabel("XP bps"))
        stage_row.addWidget(self.stage_xp_mult_bps)
        form_layout.addLayout(stage_row)

        ai_row = QHBoxLayout()
        self.stage_ai_stance = QComboBox()
        for stance in studio.RIVAL_AI_FORMATION_STANCES:
            self.stage_ai_stance.addItem(stance, stance)
        self.stage_ai_stance.currentIndexChanged.connect(self.edited)
        self.stage_ai_pressure_pct = QSpinBox()
        self.stage_ai_pressure_pct.setRange(50, 300)
        self.stage_ai_pressure_pct.setValue(100)
        self.stage_ai_pressure_pct.valueChanged.connect(self.edited)
        self.stage_ai_gk_bias = QSpinBox()
        self.stage_ai_gk_bias.setRange(-50, 100)
        self.stage_ai_gk_bias.setValue(0)
        self.stage_ai_gk_bias.valueChanged.connect(self.edited)
        self.stage_ai_move_freq_pct = QSpinBox()
        self.stage_ai_move_freq_pct.setRange(0, 300)
        self.stage_ai_move_freq_pct.setValue(100)
        self.stage_ai_move_freq_pct.valueChanged.connect(self.edited)
        self.stage_tier_filter = QComboBox()
        for tspec in studio.CLASSIC_CAMPAIGN_CUP_TIERS:
            self.stage_tier_filter.addItem(tspec["label"], tspec["id"])
        self.stage_tier_filter.activated.connect(lambda *_: self.filter_campaign_stages_by_tier())
        ai_row.addWidget(QLabel("Rival AI Stance"))
        ai_row.addWidget(self.stage_ai_stance)
        ai_row.addWidget(QLabel("Pressure %"))
        ai_row.addWidget(self.stage_ai_pressure_pct)
        ai_row.addWidget(QLabel("GK Bias"))
        ai_row.addWidget(self.stage_ai_gk_bias)
        ai_row.addWidget(QLabel("Move Freq %"))
        ai_row.addWidget(self.stage_ai_move_freq_pct)
        ai_row.addWidget(QLabel("Cup Tier"))
        ai_row.addWidget(self.stage_tier_filter)
        ai_row.addStretch()
        form_layout.addLayout(ai_row)

        mod_actions = QHBoxLayout()
        self.validate_script_button = QPushButton("Validate script")
        self.validate_script_button.clicked.connect(self.validate_classic_script)
        self.lint_mod_button = QPushButton("Lint RTL & Text")
        self.lint_mod_button.clicked.connect(self.lint_classic_mod_text)
        self.self_audit_button = QPushButton("Self-Audit Mod")
        self.self_audit_button.clicked.connect(self.run_studio_self_audit)
        self.inspect_pack_button = QPushButton("Inspect Mod Pack")
        self.inspect_pack_button.clicked.connect(lambda: self.inspect_exported_mod_pack())
        self.diff_baseline_button = QPushButton("Diff vs Baseline")
        self.diff_baseline_button.clicked.connect(lambda: self.diff_against_baseline())
        self.import_mod_button = QPushButton("Import Classic Mod…")
        self.import_mod_button.clicked.connect(lambda: self.import_classic_mod())
        self.load_exported_pack_button = QPushButton("Load Exported Pack…")
        self.load_exported_pack_button.clicked.connect(lambda: self.load_exported_mod_pack())
        self.dry_run_difficulty = QComboBox()
        for diff_name in ("story", "original", "hard"):
            self.dry_run_difficulty.addItem(diff_name, diff_name)
        self.dry_run_script_button = QPushButton("Dry-run script")
        self.dry_run_script_button.clicked.connect(self.dry_run_classic_script)
        self.export_mod_button = QPushButton("Export Classic Mod Pack…")
        self.export_mod_button.clicked.connect(self.export_classic_mod)
        self.mod_wizard_button = QPushButton("Mod Wizard…")
        self.mod_wizard_button.clicked.connect(lambda: self.open_classic_mod_wizard())
        self.arabic_review_button = QPushButton("Arabic Moves & UI CSV…")
        self.arabic_review_button.clicked.connect(lambda: self.open_arabic_moves_review())
        self.batch_sync_button = QPushButton("Arabic Dub Sync…")
        self.batch_sync_button.clicked.connect(lambda: self.open_arabic_dub_batch_sync())
        self.template_gallery_button = QPushButton("Template Gallery…")
        self.template_gallery_button.clicked.connect(lambda: self.open_template_gallery())
        self.restore_backup_button = QPushButton("Restore Backup…")
        self.restore_backup_button.clicked.connect(lambda: self.restore_backup_for_file())
        self.audio_pack_button = QPushButton("Audio Pack…")
        self.audio_pack_button.clicked.connect(lambda: self.open_audio_pack_editor())
        self.story_flowchart_button = QPushButton("Story Flowchart…")
        self.story_flowchart_button.clicked.connect(lambda: self.open_story_flowchart())
        self.formation_swap_button = QPushButton("Formation / Swap…")
        self.formation_swap_button.clicked.connect(lambda: self.open_formation_editor())
        self.trilingual_heatmap_button = QPushButton("Trilingual Heatmap…")
        self.trilingual_heatmap_button.clicked.connect(lambda: self.open_trilingual_heatmap())
        self.move_balance_button = QPushButton("Move Balance Tuner…")
        self.move_balance_button.clicked.connect(lambda: self.open_move_balance_tuner())
        self.export_audit_report_button = QPushButton("Export Audit Report…")
        self.export_audit_report_button.clicked.connect(lambda: self.export_audit_report())
        self.preflight_button = QPushButton("Preflight Checklist…")
        self.preflight_button.clicked.connect(lambda: self.open_preflight_dashboard())
        self.clone_workspace_button = QPushButton("Clone Starter Kit…")
        self.clone_workspace_button.clicked.connect(lambda: self.clone_starter_workspace())
        self.snapshot_diff_button = QPushButton("Snapshot Diff / Restore…")
        self.snapshot_diff_button.clicked.connect(lambda: self.open_snapshot_diff_restore())
        self.workspace_search_button = QPushButton("Search Workspace…")
        self.workspace_search_button.clicked.connect(lambda: self.open_workspace_search())
        self.rules_inspector_button = QPushButton("Rules & Presets…")
        self.rules_inspector_button.clicked.connect(lambda: self.open_rules_campaign_inspector())
        self.story_simulator_button = QPushButton("Playtest Story…")
        self.story_simulator_button.clicked.connect(lambda: self.open_story_simulator())
        self.shortcuts_help_button = QPushButton("Shortcuts (F1)")
        self.shortcuts_help_button.clicked.connect(lambda: self.open_shortcuts_help())
        self.kit_palette_button = QPushButton("Kit Palette & Assets…")
        self.kit_palette_button.clicked.connect(lambda: self.open_team_kit_palette_customizer())
        self.mod_diff_summary_button = QPushButton("Mod Diff Summary…")
        self.mod_diff_summary_button.clicked.connect(lambda: self.open_mod_diff_summary())
        self.share_export_button = QPushButton("Shareable Export…")
        self.share_export_button.clicked.connect(lambda: self.export_shareable_package())
        self.share_import_button = QPushButton("Import Shareable…")
        self.share_import_button.clicked.connect(lambda: self.import_shareable_package())
        self.preview_classic_button = QPushButton("Preview in Classic")
        self.preview_classic_button.clicked.connect(self.preview_classic)
        mod_actions.addWidget(self.validate_script_button)
        mod_actions.addWidget(self.lint_mod_button)
        mod_actions.addWidget(self.self_audit_button)
        mod_actions.addWidget(self.inspect_pack_button)
        mod_actions.addWidget(self.diff_baseline_button)
        mod_actions.addWidget(self.mod_diff_summary_button)
        mod_actions.addWidget(self.import_mod_button)
        mod_actions.addWidget(self.load_exported_pack_button)
        mod_actions.addWidget(self.arabic_review_button)
        mod_actions.addWidget(self.batch_sync_button)
        mod_actions.addWidget(self.template_gallery_button)
        mod_actions.addWidget(self.restore_backup_button)
        mod_actions.addWidget(self.audio_pack_button)
        mod_actions.addWidget(self.story_flowchart_button)
        mod_actions.addWidget(self.formation_swap_button)
        mod_actions.addWidget(self.trilingual_heatmap_button)
        mod_actions.addWidget(self.move_balance_button)
        mod_actions.addWidget(self.export_audit_report_button)
        mod_actions.addWidget(self.preflight_button)
        mod_actions.addWidget(self.clone_workspace_button)
        mod_actions.addWidget(self.snapshot_diff_button)
        mod_actions.addWidget(self.workspace_search_button)
        mod_actions.addWidget(self.rules_inspector_button)
        mod_actions.addWidget(self.story_simulator_button)
        mod_actions.addWidget(self.shortcuts_help_button)
        mod_actions.addWidget(self.kit_palette_button)
        mod_actions.addWidget(self.dry_run_difficulty)
        mod_actions.addWidget(self.dry_run_script_button)
        self.preview_host_combo = QComboBox()
        self.preview_host_combo.addItem("SDL2 (--lang)", "sdl")
        self.preview_host_combo.addItem("Win32 (--language)", "win32")
        self.preview_lang_combo = QComboBox()
        for code, lbl in (("ar", "AR (RTL)"), ("en", "EN"), ("ja", "JA")):
            self.preview_lang_combo.addItem(lbl, code)
        self.preview_scene_combo = QComboBox()
        for sc in studio.CLASSIC_PREVIEW_SCENES:
            self.preview_scene_combo.addItem(sc["label"], sc["id"])
        self.launch_live_preview_button = QPushButton("Live Preview…")
        self.launch_live_preview_button.clicked.connect(lambda: self.launch_live_classic_preview())
        self.export_profile_combo = QComboBox()
        for pid, pspec in studio.STUDIO_EXPORT_PROFILES.items():
            self.export_profile_combo.addItem(pspec["label"], pid)
        self.apply_export_profile_button = QPushButton("Apply Profile")
        self.apply_export_profile_button.clicked.connect(lambda: self.apply_export_profile())
        self.campaign_bracket_button = QPushButton("Campaign Bracket…")
        self.campaign_bracket_button.clicked.connect(lambda: self.open_campaign_bracket_designer())
        self.merge_csv_button = QPushButton("Merge Arabic CSV…")
        self.merge_csv_button.clicked.connect(lambda: self.open_arabic_csv_merge_wizard())
        self.recovery_audit_button = QPushButton("Recovery Audit & Fix")
        self.recovery_audit_button.clicked.connect(lambda: self.run_recovery_audit_and_fix())
        self.host_smoke_button = QPushButton("Host Smoke Verify")
        self.host_smoke_button.clicked.connect(lambda: self.run_host_smoke_verify())
        self.release_summary_button = QPushButton("Release Summary (MD)…")
        self.release_summary_button.clicked.connect(lambda: self.generate_release_summary())
        self.balance_comparator_button = QPushButton("Balance Pacing Diff")
        self.balance_comparator_button.clicked.connect(lambda: self.compare_balance_pacing())
        self.cross_ref_button = QPushButton("Cross-Ref Check")
        self.cross_ref_button.clicked.connect(lambda: self.run_cross_reference_check())
        self.save_draft_button = QPushButton("Save Draft Snapshot")
        self.save_draft_button.clicked.connect(lambda: self.save_draft_snapshot())
        self.restore_draft_button = QPushButton("Restore Draft Snapshot")
        self.restore_draft_button.clicked.connect(lambda: self.restore_draft_snapshot())
        self.pre_export_readiness_button = QPushButton("Pre-Export Readiness")
        self.pre_export_readiness_button.clicked.connect(lambda: self.run_pre_export_readiness())
        self.footprint_button = QPushButton("Asset Footprint")
        self.footprint_button.clicked.connect(lambda: self.inspect_mod_footprint())
        self.preset_delta_button = QPushButton("Classic vs Rebirth Delta")
        self.preset_delta_button.clicked.connect(lambda: self.show_preset_delta_summary())
        self.glossary_check_button = QPushButton("Arabic Glossary")
        self.glossary_check_button.clicked.connect(lambda: self.run_glossary_consistency_check())
        self.new_starter_mod_button = QPushButton("New Mod from Starter")
        self.new_starter_mod_button.clicked.connect(lambda: self.new_mod_from_starter_kit())
        self.export_audit_bundle_button = QPushButton("Export Audit Bundle…")
        self.export_audit_bundle_button.clicked.connect(lambda: self.export_audit_bundle())
        self.audio_pcm_button = QPushButton("Audio PCM Card")
        self.audio_pcm_button.clicked.connect(lambda: self.inspect_audio_pack_pcm())
        self.manage_backups_button = QPushButton("Manage Backups")
        self.manage_backups_button.clicked.connect(lambda: self.manage_backups())
        self.export_zip_button = QPushButton("Export Mod .zip…")
        self.export_zip_button.clicked.connect(lambda: self.export_mod_zip())
        self.verify_zip_button = QPushButton("Verify Mod .zip…")
        self.verify_zip_button.clicked.connect(lambda: self.verify_mod_zip())
        mod_actions.addWidget(self.preview_host_combo)
        mod_actions.addWidget(self.preview_lang_combo)
        mod_actions.addWidget(self.preview_scene_combo)
        mod_actions.addWidget(self.launch_live_preview_button)
        mod_actions.addWidget(self.export_profile_combo)
        mod_actions.addWidget(self.apply_export_profile_button)
        mod_actions.addWidget(self.campaign_bracket_button)
        mod_actions.addWidget(self.merge_csv_button)
        mod_actions.addWidget(self.recovery_audit_button)
        mod_actions.addWidget(self.host_smoke_button)
        mod_actions.addWidget(self.release_summary_button)
        mod_actions.addWidget(self.balance_comparator_button)
        mod_actions.addWidget(self.cross_ref_button)
        mod_actions.addWidget(self.save_draft_button)
        mod_actions.addWidget(self.restore_draft_button)
        mod_actions.addWidget(self.pre_export_readiness_button)
        mod_actions.addWidget(self.footprint_button)
        mod_actions.addWidget(self.preset_delta_button)
        mod_actions.addWidget(self.glossary_check_button)
        mod_actions.addWidget(self.new_starter_mod_button)
        mod_actions.addWidget(self.export_audit_bundle_button)
        mod_actions.addWidget(self.audio_pcm_button)
        mod_actions.addWidget(self.manage_backups_button)
        mod_actions.addWidget(self.export_zip_button)
        mod_actions.addWidget(self.verify_zip_button)
        mod_actions.addStretch()
        mod_actions.addWidget(self.export_mod_button)
        mod_actions.addWidget(self.share_export_button)
        mod_actions.addWidget(self.share_import_button)
        mod_actions.addWidget(self.mod_wizard_button)
        mod_actions.addWidget(self.preview_classic_button)
        form_layout.addLayout(mod_actions)
        self.arabic_review_dialog = None
        self.arabic_review_widget = None
        self.arabic_review_cursor = None
        self.audio_pack_dialog = None
        self.audio_pack_widget = None
        self.story_flowchart_dialog = None
        self.formation_swap_dialog = None
        self.trilingual_heatmap_dialog = None
        self.move_balance_dialog = None
        self.preflight_dialog = None
        self.snapshot_diff_dialog = None
        self.workspace_search_dialog = None
        self.rules_inspector_dialog = None
        self.story_simulator_dialog = None
        self.shortcuts_help_dialog = None
        self.team_kit_dialog = None
        self.campaign_bracket_dialog = None
        self.arabic_csv_merge_dialog = None
        self.ui_theme = "dark"
        self.ui_font_scale = 100
        self.team_lineup_override = None
        self.team_kit_overrides = None
        self.rules_config_overrides = None
        self.active_export_profile = None
        self.campaign_bracket_stages = []

        self.section(form_layout, "Character Portrait Palette, Shader & Special Move")
        char_row = QHBoxLayout()
        self.character_thumbnail = QLabel()
        self.character_thumbnail.setFixedSize(64, 64)
        self.character_thumbnail.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.character_thumbnail.setAccessibleName("Character portrait preview")
        char_row.addWidget(self.character_thumbnail)

        char_form = QFormLayout()
        char_form.setHorizontalSpacing(14)
        char_form.setVerticalSpacing(6)
        override_row = QHBoxLayout()
        self.character_override_enabled = QCheckBox("Include character override in Classic Mod Pack")
        self.character_override_enabled.setChecked(False)
        self.character_override_enabled.toggled.connect(self.edited)
        self.bundle_audio_cues = QCheckBox("Bundle starter SFX WAVs")
        self.bundle_audio_cues.setChecked(False)
        self.bundle_audio_cues.toggled.connect(self.edited)
        override_row.addWidget(self.character_override_enabled)
        override_row.addWidget(self.bundle_audio_cues)
        char_form.addRow(override_row)

        id_pal_row = QHBoxLayout()
        self.character_id = QSpinBox()
        self.character_id.setRange(1, 255)
        self.character_id.setValue(32)
        self.character_id.valueChanged.connect(self.on_character_changed)
        self.character_palette_preset = QComboBox()
        for pname in asset_builder.CLASSIC_PORTRAIT_PALETTE_PRESETS:
            self.character_palette_preset.addItem(pname, pname)
        self.character_palette_preset.currentIndexChanged.connect(self.on_character_changed)
        self.character_expression = QComboBox()
        for expr in studio.PORTRAIT_EXPRESSIONS:
            self.character_expression.addItem(expr, expr)
        self.character_expression.currentIndexChanged.connect(self.on_character_changed)
        self.shader_preset = QComboBox()
        self.shader_preset.setAccessibleName("Shader preset")
        self.shader_preset.addItem("(none)", "")
        for preset_id in scene_renderer.CLASSIC_SHADER_PRESETS:
            self.shader_preset.addItem(preset_id, preset_id)
        self.shader_preset.currentIndexChanged.connect(self.on_character_changed)
        id_pal_row.addWidget(QLabel("ID"))
        id_pal_row.addWidget(self.character_id)
        id_pal_row.addWidget(QLabel("Palette"))
        id_pal_row.addWidget(self.character_palette_preset)
        id_pal_row.addWidget(QLabel("Expr"))
        id_pal_row.addWidget(self.character_expression)
        id_pal_row.addWidget(QLabel("Shader"))
        id_pal_row.addWidget(self.shader_preset)
        char_form.addRow("Hero / Palette", id_pal_row)

        char_names_row = QHBoxLayout()
        self.character_names = {}
        for code in ("en", "ar", "ja"):
            fld = QLineEdit()
            fld.setPlaceholderText(code.upper())
            if code == "ar":
                fld.setLayoutDirection(Qt.LayoutDirection.RightToLeft)
                fld.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignAbsolute)
            fld.textChanged.connect(self.edited)
            self.character_names[code] = fld
            char_names_row.addWidget(fld)
        char_form.addRow("Names (EN/AR/JA)", char_names_row)

        move_row = QHBoxLayout()
        self.character_special_id = QSpinBox()
        self.character_special_id.setRange(0, 999999)
        self.character_special_id.setValue(101)
        self.character_special_id.valueChanged.connect(self.edited)
        self.character_special_visual = QLineEdit()
        self.character_special_visual.setPlaceholderText("Optional special move visual (e.g. assets/drive_shot.png)")
        self.character_special_visual.textChanged.connect(self.edited)
        move_row.addWidget(self.character_special_id)
        move_row.addWidget(self.character_special_visual, 1)
        char_form.addRow("Special move", move_row)

        char_row.addLayout(char_form, 1)
        form_layout.addLayout(char_row)

        quantize_row = QHBoxLayout()
        self.portrait_quantize_size = QComboBox()
        self.portrait_quantize_size.addItem("16x16", 16)
        self.portrait_quantize_size.addItem("32x32", 32)
        self.import_portrait_button = QPushButton("Import & Quantize PNG…")
        self.import_portrait_button.clicked.connect(lambda: self.import_and_quantize_portrait())
        quantize_row.addWidget(QLabel("Portrait PNG"))
        quantize_row.addWidget(self.portrait_quantize_size)
        quantize_row.addWidget(self.import_portrait_button)

        self.audio_cue_target = QComboBox()
        for cue_id in studio.CORE_CLASSIC_AUDIO_ROUTING_CUES:
            self.audio_cue_target.addItem(cue_id, cue_id)
        self.audio_route_mode = QComboBox()
        for mode_id in ("builtin", "synth", "wav"):
            self.audio_route_mode.addItem(mode_id, mode_id)
        self.audio_wav_path = QLineEdit()
        self.audio_wav_path.setPlaceholderText("Optional custom .wav path (for wav mode)")
        self.set_audio_route_button = QPushButton("Set Cue Route")
        self.set_audio_route_button.clicked.connect(lambda: self.set_audio_cue_route())
        quantize_row.addWidget(QLabel("Cue"))
        quantize_row.addWidget(self.audio_cue_target)
        quantize_row.addWidget(self.audio_route_mode)
        quantize_row.addWidget(self.audio_wav_path, 1)
        quantize_row.addWidget(self.set_audio_route_button)
        form_layout.addLayout(quantize_row)

        form_layout.addStretch()
        self.section(layout, "Playtest")
        playback = QHBoxLayout()
        self.language = QComboBox()
        for code, language in LANGUAGES.items():
            self.language.addItem(language, code)
        self.language.currentIndexChanged.connect(self.update_fixture_names)
        self.update_fixture_names()
        language_label = QLabel("Game language")
        language_label.setBuddy(self.language)
        playback.addWidget(language_label)
        playback.addWidget(self.language)
        self.aspect = QComboBox()
        for label, value in (("Game default", ""), ("4:3", "4:3"), ("16:9", "16:9")):
            self.aspect.addItem(label, value)
        aspect_label = QLabel("View")
        aspect_label.setBuddy(self.aspect)
        playback.addWidget(aspect_label)
        playback.addWidget(self.aspect)
        playback.addStretch()
        layout.addLayout(playback)
        actions = QHBoxLayout()
        actions.addStretch()
        self.resume_button = QPushButton("Resume playtest")
        self.resume_button.setToolTip("Reopen the last recorded playtest. Press Space to continue.")
        self.resume_button.clicked.connect(lambda: self.open_recording(review=False))
        self.review_button = QPushButton("Review playtest")
        self.review_button.setToolTip("Watch the last recorded playtest. Space plays or pauses the replay.")
        self.review_button.clicked.connect(lambda: self.open_recording(review=True))
        self.update_recording_buttons()
        self.stop_button = QPushButton("Stop preview")
        self.stop_button.setEnabled(False)
        self.stop_button.clicked.connect(self.stop_preview)
        self.play_button = QPushButton("Play this match")
        self.play_button.setObjectName("play")
        self.play_button.clicked.connect(self.play)
        actions.addWidget(self.review_button)
        actions.addWidget(self.resume_button)
        actions.addWidget(self.stop_button)
        actions.addWidget(self.play_button)
        layout.addLayout(actions)
        restored = self.last_playtest != self.recording_dir / "last-playtest.cmjpractice"
        self.status = QLabel("A recovered playtest is ready to resume." if restored else "Play uses your current edits.")
        self.status.setTextFormat(Qt.TextFormat.PlainText)
        self.status.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        self.status.setWordWrap(True)
        layout.addWidget(self.status)

        for widget in (self.target, self.reward, self.half_seconds):
            widget.valueChanged.connect(self.edited)
        self.trigger.currentIndexChanged.connect(self.edited)
        self.fixture.currentIndexChanged.connect(self.edited)
        self.deadline.currentIndexChanged.connect(self.edited)
        self.dribble_speed.currentIndexChanged.connect(self.edited)
        self.difficulty.currentIndexChanged.connect(self.edited)
        self.goalkeepers.toggled.connect(self.edited)
        for key, action in ((QKeySequence.StandardKey.New, self.new_file),
                            (QKeySequence.StandardKey.Open, self.open_file),
                            (QKeySequence.StandardKey.Save, self.save),
                            (QKeySequence.StandardKey.SaveAs, self.save_as)):
            QShortcut(QKeySequence(key), self, activated=action)
        self.setStyleSheet("""
            QMainWindow, QScrollArea, QScrollArea > QWidget > QWidget { background: #f4f5ef; color: #1a2922; }
            QLabel { color: #26372d; }
            QLabel#title { color: #193f31; font-size: 25px; font-weight: 700; }
            QLabel#section { margin-top: 6px; font-size: 17px; font-weight: 600; }
            QLabel#file { color: #506158; }
            QLineEdit, QSpinBox, QComboBox { padding: 5px 7px; min-height: 22px; }
            QPushButton { padding: 6px 12px; }
            QPushButton#play { background: #16523c; color: white; border-radius: 4px; padding: 9px 18px; }
            QPushButton#play:focus { border: 2px solid #d99a22; }
            QPushButton#play:disabled { background: #63766b; }
        """)
        available = self.screen().availableGeometry()
        self.resize(min(740, available.width() - 32), min(580, available.height() - 64))
        self.load(Scenario(), None)

    @staticmethod
    def section(layout, title):
        label = QLabel(title)
        label.setObjectName("section")
        layout.addWidget(label)

    @staticmethod
    def spin(key):
        widget = QSpinBox()
        widget.setRange(*LIMITS[key][:2])
        widget.setKeyboardTracking(False)
        return widget

    def edited(self):
        if not self.loading:
            self.setWindowModified(True)

    def update_fixture_names(self):
        language = self.language.currentData()
        separator = {"ar": " ضد ", "en": " vs ", "ja": " 対 "}[language]
        self.fixture.setLayoutDirection(Qt.LayoutDirection.RightToLeft if language == "ar"
                                       else Qt.LayoutDirection.LeftToRight)
        for index in range(self.fixture.count()):
            teams = FIXTURES[self.fixture.itemData(index)]
            name = separator.join(teams)
            # Isolate the RTL phrase so the first Latin team name appears on the right.
            self.fixture.setItemText(index, f"\u2067{name}\u2069" if language == "ar" else name)

    def load(self, scenario, path):
        self.loading = True
        self.path = path
        for key in ("target", "reward", "half_seconds"):
            getattr(self, key).setValue(getattr(scenario, key))
        self.trigger.setCurrentIndex(self.trigger.findData(scenario.trigger))
        self.fixture.setCurrentIndex(self.fixture.findData(scenario.fixture))
        self.deadline.setCurrentIndex(self.deadline.findData(scenario.deadline))
        self.dribble_speed.setCurrentIndex(self.dribble_speed.findData(scenario.dribble_speed))
        self.difficulty.setCurrentIndex(self.difficulty.findData(scenario.difficulty))
        self.goalkeepers.setChecked(scenario.goalkeepers)
        for code, entry in self.prompts.items():
            entry.setText(getattr(scenario, f"text_{code}"))
        self.validate_classic_script()
        self.update_character_preview()
        self.loading = False
        self.identify_file()

    def identify_file(self):
        name = self.path.name if self.path else "Untitled scenario"
        self.file_label.setText(name)
        self.file_label.setToolTip(str(self.path) if self.path else "")
        self.setWindowTitle(f"{name}[*] — Rebirth match editor")
        self.setWindowModified(False)

    def draft(self):
        return Scenario(half_seconds=self.half_seconds.value(), trigger=self.trigger.currentData(),
                        target=self.target.value(), reward=self.reward.value(), dribble_speed=self.dribble_speed.currentData(),
                        difficulty=self.difficulty.currentData(), fixture=self.fixture.currentData(),
                        deadline=self.deadline.currentData(), goalkeepers=self.goalkeepers.isChecked(),
                        **{f"text_{code}": entry.text().strip(" ") for code, entry in self.prompts.items()})

    def on_script_changed(self):
        self.validate_classic_script()
        self.edited()

    def validate_classic_script(self):
        source = self.script_source.toPlainText()
        if not source.strip():
            self.script_diagnostics.setText(
                "No script entered (optional). Registers: difficulty_id, match_period, clock_remaining, "
                "home_score, away_score, active_stamina, is_fragile_actor, banner_code, banner_triggered, "
                "halftime_recovery_bonus_bps, stamina_drain_scale_bps, goals_observed, stamina_ticks."
            )
            self.script_diagnostics.setStyleSheet("color: #506158")
            return True
        variables = list(studio.CLASSIC_HOST_SCRIPT_VARIABLES)
        issues, est_instructions, has_loop = studio.analyze_script_source(source, variables)
        if issues:
            self.script_diagnostics.setText(
                "\n".join(f"Line {d.line}, column {d.column} (byte {d.offset}): {d.message}" for d in issues)
            )
            self.script_diagnostics.setStyleSheet("color: #9e2a2b")
            return False
        hook_name = self.script_hook.currentData() or "on_kickoff"
        pack = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": variables,
            "scripts": [{
                "id": "rebirth_mod_hook",
                "hook": hook_name,
                "enabled": self.script_enabled.isChecked(),
                "source": source,
            }],
        })
        diag = studio.validate_script_pack_diagnostics(pack)
        loop_note = f" · while-loop clamped at {studio.SCRIPT_HOST_HOOK_BUDGET} instr/hook" if has_loop else ""
        self.script_diagnostics.setText(
            f"Syntax and types valid (~{est_instructions}/{studio.SCRIPT_HOST_HOOK_BUDGET} host instr{loop_note}; "
            f"FNV-1a {diag['fingerprint_hex']})."
        )
        self.script_diagnostics.setStyleSheet("color: #16523c")
        return True

    def on_character_changed(self):
        self.update_character_preview()
        self.edited()

    def build_character_profile(self):
        preset_key = self.character_palette_preset.currentData() or "nankatsu_blue"
        palette = dict(asset_builder.CLASSIC_PORTRAIT_PALETTE_PRESETS.get(preset_key, {}))
        cid = int(self.character_id.value())
        names = {
            code: self.character_names[code].text().strip()
            for code in ("en", "ar", "ja")
        }
        special_moves = {}
        visual = self.character_special_visual.text().strip()
        if visual:
            special_moves[str(int(self.character_special_id.value()))] = {"visual": visual}
        return {
            "id": cid,
            "names": names,
            "kit_palette": palette,
            "field_clips": {},
            "portraits": dict(self.staged_portraits_by_actor.get(cid, {})),
            "cinema_layers": {},
            "special_moves": special_moves,
        }

    def render_character_preview_png(self):
        expr = self.character_expression.currentData() or "neutral"
        shader = self.shader_preset.currentData() or None
        return scene_renderer.render_character_thumbnail_png(
            self.build_character_profile(),
            ROOT,
            expression=expr,
            size=64,
            show_swatches=True,
            allow_pillow=False,
            shader_preset=shader,
            staged_assets=self.staged_portrait_assets,
        )

    def import_and_quantize_portrait(self, src_png=None, target_size=None):
        if src_png is None or isinstance(src_png, bool):
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Choose PNG Portrait / Sprite to Quantize", "", "PNG Images (*.png)"
            )
            if not chosen:
                return None
            src = Path(chosen)
        else:
            src = src_png
        size_val = target_size if isinstance(target_size, int) and not isinstance(target_size, bool) else (
            self.portrait_quantize_size.currentData() or 16
        )
        cid = int(self.character_id.value())
        expr = self.character_expression.currentData() or "neutral"
        preset_name = self.character_palette_preset.currentData() or "nankatsu_blue"
        png_bytes = studio.import_png_and_quantize_portrait(
            src, target_size=int(size_val), palette=preset_name
        )
        rel_path = f"assets/portraits/actor_{cid}_{expr}.png"
        self.staged_portrait_assets[rel_path] = png_bytes
        self.staged_portraits_by_actor.setdefault(cid, {})[expr] = rel_path
        self.character_override_enabled.setChecked(True)
        self.update_character_preview()
        self.status.setText(f"Quantized portrait {rel_path} ({size_val}x{size_val}, {preset_name}).")
        return rel_path

    def set_audio_cue_route(self, cue_name=None, mode=None, target=None, *, wav_bytes=None):
        cue_id = studio.resolve_classic_audio_cue_id(
            cue_name if isinstance(cue_name, str) and cue_name else (self.audio_cue_target.currentData() or "pre_match_briefing")
        )
        mode_val = mode if isinstance(mode, str) and mode else (self.audio_route_mode.currentData() or "builtin")
        target_val = target if isinstance(target, str) else self.audio_wav_path.text().strip()
        if mode_val == "builtin":
            self.audio_routes.pop(cue_id, None)
        elif mode_val == "synth":
            preset = studio.resolve_classic_audio_cue_id(target_val or cue_id)
            self.audio_routes[cue_id] = {"mode": "synth", "preset": preset}
        else:
            raw_spec = {"mode": "wav", "wav_path": target_val}
            if wav_bytes is not None:
                raw_spec["wav_bytes"] = bytes(wav_bytes)
            validated = studio.normalize_audio_cue_routes({cue_id: raw_spec})
            self.audio_routes[cue_id] = validated[cue_id]
        self.status.setText(f"Audio route {cue_id} -> {mode_val}.")
        return dict(self.audio_routes)

    def effective_audio_config(self):
        if self.audio_routes:
            return dict(self.audio_routes), tuple(self.audio_routes.keys())
        if self.bundle_audio_cues.isChecked():
            return None, studio.DEFAULT_BUNDLE_AUDIO_CUES
        return None, None

    def update_character_preview(self):
        png = self.render_character_preview_png()
        self.character_thumbnail.setPixmap(QPixmap.fromImage(QImage.fromData(png, "PNG")))

    def lint_classic_mod_text(self):
        project = self.build_classic_mod_project()
        res = studio.lint_project_localization(project)
        if not res["diagnostics"]:
            self.script_diagnostics.setText(f"PASS · {res['summary']} Arabic RTL & trilingual slots clean.")
            self.script_diagnostics.setStyleSheet("color: #16523c")
        else:
            lines = [res["summary"]]
            lines.extend(f"[{d['severity'].upper()}] {d['code']} ({d['path']}): {d['message']}" for d in res["diagnostics"][:12])
            self.script_diagnostics.setText("\n".join(lines))
            self.script_diagnostics.setStyleSheet("color: #9e2a2b" if not res["ok"] else "color: #945d14")
        self.status.setText(res["summary"])
        return res

    def dry_run_classic_script(self):
        source = self.script_source.toPlainText()
        if not source.strip():
            self.validate_classic_script()
            return None
        if not self.validate_classic_script():
            return None
        hook_name = self.script_hook.currentData() or "on_kickoff"
        difficulty = self.dry_run_difficulty.currentData() or "story"
        preset_map = {
            "on_kickoff": "kickoff",
            "on_halftime": "halftime_original" if difficulty == "original" else "halftime_trailing",
            "on_goal": "goal_scored",
            "on_stamina_tick": "stamina_tick",
        }
        preset = studio.sample_hook_scenario(preset_map.get(hook_name, "kickoff"))
        pack = studio.ScriptPack.from_dict({
            "version": 1,
            "variables": list(studio.CLASSIC_HOST_SCRIPT_VARIABLES),
            "scripts": [{
                "id": "rebirth_mod_hook",
                "hook": hook_name,
                "enabled": self.script_enabled.isChecked(),
                "source": source,
            }],
        })
        lang = self.language.currentData() or "en"
        res = studio.simulate_script_hook(
            pack, hook_name,
            difficulty=difficulty,
            period=preset["period"],
            clock_remaining=preset["clock_remaining"],
            home_score=preset["home_score"],
            away_score=preset["away_score"],
            active_stamina=preset["active_stamina"],
            is_fragile_actor=preset["is_fragile_actor"],
            language=lang,
            mod_title=self.mod_pack_id.text().strip() or "Rebirth Mod",
        )
        if not res["ok"]:
            self.script_diagnostics.setText(res["telemetry_summary"])
            self.script_diagnostics.setStyleSheet("color: #9e2a2b")
            return res
        banner = f"\nBanner ({lang}): {res['banner_text']}" if res["has_notification"] else ""
        self.script_diagnostics.setText(f"{res['telemetry_summary']}{banner}")
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(f"Dry-run {hook_name} ({difficulty}): {res['instructions_used']} instr.")
        return res

    def build_classic_mod_project(self):
        scenario = self.draft()
        scenario.validate()
        pack_id = self.mod_pack_id.text().strip() or "rebirth.classic.mod"
        title_text = {
            "en": scenario.text_en or "Rebirth Classic Mod",
            "ar": scenario.text_ar or "تعديل كلاسيكي",
            "ja": scenario.text_ja or "クラシックモッド",
        }
        manifest = studio.ModManifest.from_dict({
            "schema_version": 1,
            "pack_id": pack_id,
            "version": "1.0.0",
            "title": title_text,
            "description": title_text,
            "author": "Rebirth Editor",
            "license": "MIT",
            "target_engine_api": "1.0.0",
            "layers": {},
        })
        scene = studio.SceneDocument.from_dict({
            "format_version": 1,
            "id": "rebirth_mod_intro",
            "duration_ticks": 60,
            "fps": 30,
            "layers": [],
            "camera_track": [],
            "audio_cues": [],
            "dialogue_cues": [{
                "id": "rebirth_objective",
                "start_tick": 0,
                "end_tick": 60,
                "speaker": title_text,
                "text": title_text,
                "choices": [],
            }],
            "markers": [],
        })
        source = self.script_source.toPlainText()
        if source.strip():
            hook_name = self.script_hook.currentData() or "on_kickoff"
            scripts = studio.ScriptPack.from_dict({
                "version": 1,
                "variables": list(studio.CLASSIC_HOST_SCRIPT_VARIABLES),
                "scripts": [{
                    "id": "rebirth_mod_hook",
                    "hook": hook_name,
                    "enabled": self.script_enabled.isChecked(),
                    "source": source,
                }],
            })
        else:
            scripts = studio.ScriptPack.new()
        characters = studio.CharacterCatalog.new()
        project = studio.StudioProject(
            manifest=manifest,
            scenes=[scene],
            characters=characters,
            scripts=scripts,
            asset_root=".",
        )
        if self.name_bank_entries:
            project = studio.apply_name_bank_to_project(
                project, self.name_bank_entries, replace_classic_ids=False, strict=False
            )
        if self.character_override_enabled.isChecked():
            profile = self.build_character_profile()
            chars_list = [c for c in project.characters.to_dict()["characters"] if int(c["id"]) != int(profile["id"])]
            chars_list.append(profile)
            chars_list.sort(key=lambda c: int(c["id"]))
            project.characters = studio.CharacterCatalog.from_dict({"version": 1, "characters": chars_list})
        if self.staged_portrait_assets:
            object.__setattr__(project, "_staged_assets", dict(self.staged_portrait_assets))
        if self.team_kit_overrides:
            kit_res = studio.apply_team_kit_palette_to_project(
                project,
                self.team_kit_overrides,
                team_lineup=self.team_lineup_override,
                actor_ids=[10, 1] if not project.characters.to_dict().get("characters") else None,
            )
            self.team_lineup_override = kit_res["team_lineup"]
        return project

    def build_classic_lineup_and_rules(self):
        if not self.include_lineup_rules.isChecked():
            return None, None
        lineup = copy.deepcopy(self.team_lineup_override) if self.team_lineup_override is not None else studio.default_team_lineup()
        if self.team_kit_overrides:
            kit_rep = studio.validate_team_kit_palette(self.team_kit_overrides)
            lineup["primary_rgb"] = dict(kit_rep["lineup_colors"]["primary_rgb"])
            lineup["secondary_rgb"] = dict(kit_rep["lineup_colors"]["secondary_rgb"])
        lineup["formation_id"] = int(self.team_formation.currentData() or 0)
        lineup["ai_strategy_id"] = int(self.team_tactic.currentData() or 0)
        rules = dict(self.rules_config_overrides or {})
        rules["preset"] = self.rules_preset.currentData() or "original"
        rules = studio.normalize_and_clamp_rules_config(rules, strict=False)["rules"]
        return lineup, rules

    def import_classic_mod(self, folder=None):
        if folder is None or isinstance(folder, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to import")
            if not chosen:
                return None
            folder = chosen
        bundle = studio.load_exported_mod_pack_into_project(folder)
        project = bundle["project"]
        mdata = project.manifest.to_dict()
        self.mod_pack_id.setText(mdata.get("pack_id", "rebirth.classic.mod"))
        title = mdata.get("title", {})
        for code in ("en", "ar", "ja"):
            if title.get(code):
                self.prompts[code].setText(title[code])
        scripts_list = project.scripts.to_dict().get("scripts", [])
        if scripts_list:
            first = scripts_list[0]
            hidx = self.script_hook.findData(first["hook"])
            if hidx >= 0:
                self.script_hook.setCurrentIndex(hidx)
            self.script_enabled.setChecked(bool(first.get("enabled", True)))
            self.script_source.setPlainText(first.get("source", ""))
        else:
            self.script_source.clear()
        shader = bundle.get("shader_preset")
        shader_id = shader["id"] if isinstance(shader, dict) else (shader or "")
        sidx = self.shader_preset.findData(shader_id)
        self.shader_preset.setCurrentIndex(max(0, sidx) if shader_id else 0)
        self.bundle_audio_cues.setChecked(bool(bundle.get("synth_audio_cues")))
        lineup = bundle.get("team_lineup")
        rules = bundle.get("rules_config")
        if lineup is not None or rules is not None:
            self.include_lineup_rules.setChecked(True)
            if lineup is not None:
                self.team_lineup_override = copy.deepcopy(lineup)
                self.team_formation.setCurrentIndex(max(0, self.team_formation.findData(int(lineup["formation_id"]))))
                self.team_tactic.setCurrentIndex(max(0, self.team_tactic.findData(int(lineup["ai_strategy_id"]))))
            if rules is not None:
                self.rules_config_overrides = studio.normalize_and_clamp_rules_config(rules, strict=False)["rules"]
                if rules.get("preset") in ("original", "story", "hard", "custom"):
                    self.rules_preset.setCurrentIndex(max(0, self.rules_preset.findData(rules["preset"])))
        else:
            self.team_lineup_override = None
            self.rules_config_overrides = None
            self.include_lineup_rules.setChecked(False)
        stages = bundle.get("stage_overrides") or []
        if stages:
            self.stage_override_enabled.setChecked(True)
            self.stage_index.setValue(int(stages[0]["stage_id"]))
            self.stage_enemy_scale_bps.setValue(int(stages[0]["enemy_scale_bps"]))
            self.stage_ht_recovery.setValue(int(stages[0]["halftime_recovery_percent"]))
            self.stage_xp_mult_bps.setValue(int(stages[0]["xp_multiplier_bps"]))
        else:
            self.stage_override_enabled.setChecked(False)
        self.last_exported_mod_dir = Path(folder)
        self.baseline_mod_dir = Path(folder)
        self.name_bank_entries = studio.extract_name_bank_from_project(project)
        self.staged_portrait_assets = dict(getattr(project, "_staged_assets", None) or {})
        self.staged_portraits_by_actor = {
            int(ch["id"]): dict(ch.get("portraits", {}))
            for ch in project.characters.to_dict().get("characters", [])
            if ch.get("portraits")
        }
        self.audio_routes = dict(bundle.get("audio_routes") or {})
        self.campaign_bracket_stages = copy.deepcopy(bundle.get("campaign_bracket") or [])
        self.arabic_csv_refs = dict(bundle.get("arabic_csv_refs") or {})
        self.validate_classic_script()
        self.update_character_preview()
        self.status.setText(bundle.get("summary") or f"Imported Classic Mod Pack from {Path(folder).name}.")
        return bundle

    def load_exported_mod_pack(self, folder=None):
        return self.import_classic_mod(folder)

    def build_classic_stage_overrides(self):
        if not self.stage_override_enabled.isChecked():
            return None
        sid = int(self.stage_index.value())
        return [studio.validate_stage_override({
            "stage_id": sid,
            "opponent_team_id": sid % 64,
            "half_length_ticks": 180,
            "tie_policy": "extra_time_and_penalties",
            "enemy_scale_bps": int(self.stage_enemy_scale_bps.value()),
            "halftime_recovery_percent": int(self.stage_ht_recovery.value()),
            "xp_multiplier_bps": int(self.stage_xp_mult_bps.value()),
        })]

    def run_studio_self_audit(self):
        project = self.build_classic_mod_project()
        shader = self.shader_preset.currentData() or None
        routes, cues = self.effective_audio_config()
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        res = studio.run_studio_self_audit(
            project,
            ROOT,
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=stage_overrides,
            shader_preset=shader,
            synth_audio_cues=cues,
            audio_routes=routes,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def inspect_exported_mod_pack(self, folder=None):
        target = folder or self.last_exported_mod_dir
        if target is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose exported Classic Mod Pack folder")
            if not chosen:
                return None
            target = chosen
        res = studio.inspect_classic_mod_pack(target)
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["valid"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def diff_against_baseline(self, baseline=None):
        target = baseline or self.baseline_mod_dir or self.last_exported_mod_dir
        if target is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose baseline Classic Mod Pack folder")
            if not chosen:
                return None
            target = chosen
        project = self.build_classic_mod_project()
        shader = self.shader_preset.currentData() or None
        routes, cues = self.effective_audio_config()
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        current_bundle = {
            "project": project,
            "team_lineup": team_lineup,
            "rules_config": rules_config,
            "stage_overrides": stage_overrides,
            "shader_preset": shader,
            "synth_audio_cues": cues,
            "audio_routes": routes,
        }
        res = studio.diff_studio_project_vs_pack(current_bundle, target)
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #1b4d7e" if res["has_changes"] else "color: #16523c")
        self.status.setText(res["summary"])
        return res

    def import_name_bank_csv_from(self, source):
        entries = studio.import_name_bank_csv(source)
        self.name_bank_entries = entries
        target_id = int(self.character_id.value())
        match = next((row for row in entries if row["actor_id"] == target_id), None)
        if match is not None:
            for code in ("en", "ar", "ja"):
                self.character_names[code].setText(match[code])
            self.character_override_enabled.setChecked(True)
        self.status.setText(f"Loaded {len(entries)} actor dub name overrides.")
        return entries

    def export_name_bank_csv_to(self, destination):
        entries = self.name_bank_entries or [
            {
                "actor_id": int(self.character_id.value()),
                "en": self.character_names["en"].text() or "Tsubasa",
                "ar": self.character_names["ar"].text() or "ماجد",
                "ja": self.character_names["ja"].text() or "翼",
            }
        ]
        return studio.export_name_bank_csv(entries, destination)

    def export_classic_mod_to(self, destination):
        project = self.build_classic_mod_project()
        shader = self.shader_preset.currentData() or None
        routes, cues = self.effective_audio_config()
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        exported = studio.export_classic_mod_pack(
            project,
            destination,
            ROOT,
            shader_preset=shader,
            synth_audio_cues=cues,
            audio_routes=routes,
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=stage_overrides,
            campaign_bracket=self.campaign_bracket_stages or None,
        )
        self.last_exported_mod_dir = exported
        has_scripts = (exported / "scripts.json").is_file()
        self.status.setText(
            f"Exported Classic Mod Pack to {exported.name}"
            + (" (with scripts.json)." if has_scripts else ".")
        )
        return exported

    def export_classic_mod(self):
        parent = QFileDialog.getExistingDirectory(self, "Choose parent folder for Classic Mod Pack")
        if not parent:
            return None
        pack_id = self.mod_pack_id.text().strip() or "rebirth.classic.mod"
        destination = Path(parent) / f"{pack_id}-1.0.0"
        try:
            return self.export_classic_mod_to(destination)
        except (OSError, ValueError, studio.ValidationError) as error:
            QMessageBox.warning(self, "Could not export Classic Mod Pack", str(error))
            return None

    def preview_classic(self):
        try:
            project = self.build_classic_mod_project()
            studio.preview_in_classic_engine(
                project, ROOT, language=self.language.currentData(), repo_root=ROOT
            )
            self.status.setText("Launched Classic Engine preview with current Classic Mod Pack.")
        except (OSError, ValueError, studio.ValidationError) as error:
            QMessageBox.warning(self, "Could not preview in Classic Engine", str(error))

    def ensure_arabic_moves_review_widget(self, csv_path=None):
        qt_types = studio._qt_types()
        if self.arabic_review_widget is None:
            dialog = QDialog(self)
            dialog.setWindowTitle("Arabic Moves & UI Dub Review (UTF-8-BOM)")
            dialog.resize(980, 560)
            layout = QVBoxLayout(dialog)
            widget = qt_types["ArabicMovesReviewWidget"](
                default_csv=Path(csv_path) if csv_path else studio.default_arabic_moves_review_csv_path(ROOT),
                parent=dialog,
            )
            layout.addWidget(widget)
            self.arabic_review_dialog = dialog
            self.arabic_review_widget = widget
        elif csv_path is not None:
            self.arabic_review_widget.load_csv(csv_path)
        if self.arabic_review_cursor is not None:
            self.arabic_review_widget.restore_bookmark(self.arabic_review_cursor)
        return self.arabic_review_widget

    def open_arabic_moves_review(self, csv_path=None, *, show=True):
        widget = self.ensure_arabic_moves_review_widget(csv_path)
        if show and self.arabic_review_dialog is not None:
            self.arabic_review_dialog.exec()
        return widget

    def _sync_audio_routes_from_editor(self, routes: dict):
        self.audio_routes.clear()
        for cue_id, spec in sorted((routes or {}).items()):
            mode = spec.get("mode", "builtin")
            if mode == "wav":
                self.set_audio_cue_route(
                    cue_id,
                    "wav",
                    spec.get("wav_path", f"{cue_id}.wav"),
                    wav_bytes=spec.get("wav_bytes"),
                )
            elif mode == "synth":
                self.set_audio_cue_route(cue_id, "synth", spec.get("preset", cue_id))

    def ensure_audio_pack_editor(self, audio_dir=None):
        qt_types = studio._qt_types()
        if self.audio_pack_widget is None:
            dialog = QDialog(self)
            dialog.setWindowTitle("Classic Audio Pack & Sound Assignment Editor")
            dialog.resize(1020, 580)
            layout = QVBoxLayout(dialog)
            widget = qt_types["AudioPackEditorWidget"](
                audio_dir=audio_dir,
                on_routes_changed=self._sync_audio_routes_from_editor,
                parent=dialog,
            )
            if self.audio_routes:
                widget.apply_routes(self.audio_routes)
            layout.addWidget(widget)
            self.audio_pack_dialog = dialog
            self.audio_pack_widget = widget
        elif audio_dir is not None:
            self.audio_pack_widget.load_manifest_dir(audio_dir)
        return self.audio_pack_widget

    def open_audio_pack_editor(self, audio_dir=None, *, show=True):
        widget = self.ensure_audio_pack_editor(audio_dir)
        if show and self.audio_pack_dialog is not None:
            self.audio_pack_dialog.exec()
        return widget

    def open_story_flowchart(self, story_source=None, *, show=True):
        qt_types = studio._qt_types()
        if story_source is None or isinstance(story_source, bool):
            source = self.build_classic_mod_project()
        else:
            source = story_source
        if self.story_flowchart_dialog is None:
            self.story_flowchart_dialog = qt_types["StoryFlowchartDialog"](source, parent=self)
        else:
            self.story_flowchart_dialog.load_source(source)
        if show:
            self.story_flowchart_dialog.exec()
        return self.story_flowchart_dialog

    def _sync_formation_lineup(self, lineup: dict):
        self.team_lineup_override = copy.deepcopy(lineup)
        self.include_lineup_rules.setChecked(True)
        fidx = self.team_formation.findData(int(lineup["formation_id"]))
        if fidx >= 0:
            self.team_formation.setCurrentIndex(fidx)
        self.status.setText(
            f"Formation {studio.resolve_formation_template(int(lineup['formation_id']))['code']} · "
            f"GK #{lineup['starting_actor_ids'][0]} synced."
        )

    def open_formation_editor(self, lineup=None, *, show=True):
        qt_types = studio._qt_types()
        current = copy.deepcopy(lineup) if isinstance(lineup, dict) else (
            copy.deepcopy(self.team_lineup_override) if self.team_lineup_override is not None else studio.default_team_lineup()
        )
        current["formation_id"] = int(self.team_formation.currentData() or current.get("formation_id", 0))
        current["ai_strategy_id"] = int(self.team_tactic.currentData() or current.get("ai_strategy_id", 0))
        if self.formation_swap_dialog is None:
            self.formation_swap_dialog = qt_types["FormationSwapDialog"](
                current,
                project=self.build_classic_mod_project(),
                default_roster_path=self.last_exported_mod_dir,
                on_lineup_changed=self._sync_formation_lineup,
                parent=self,
            )
        else:
            self.formation_swap_dialog.pitch_widget.set_lineup(
                current, project=self.build_classic_mod_project(), emit=False
            )
        if show:
            self.formation_swap_dialog.exec()
        return self.formation_swap_dialog

    def _jump_from_heatmap(self, gap: dict):
        if gap.get("tab_target") == "Arabic Dub Review":
            widget = self.ensure_arabic_moves_review_widget()
            widget.select_row(gap["item_id"])
            self.status.setText(f"Heatmap jump -> Arabic Moves & UI row '{gap['item_id']}'.")
        else:
            self.status.setText(f"Heatmap gap [{gap.get('lang', '').upper()}]: {gap.get('label', gap.get('item_id'))}")

    def open_trilingual_heatmap(self,
                                mod_dir=None,
                                *,
                                review_rows=None,
                                dub_template_rows=None,
                                show=True):
        qt_types = studio._qt_types()
        project = self.build_classic_mod_project()
        eff_dir = mod_dir or self.last_exported_mod_dir
        eff_review = review_rows if review_rows is not None else (
            self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        )
        if self.trilingual_heatmap_dialog is None:
            self.trilingual_heatmap_dialog = qt_types["TrilingualHeatmapDialog"](
                project,
                mod_dir=eff_dir,
                review_rows=eff_review,
                dub_template_rows=dub_template_rows,
                on_jump_to_gap=self._jump_from_heatmap,
                parent=self,
            )
        else:
            self.trilingual_heatmap_dialog.heatmap_widget.refresh_analysis(
                project,
                mod_dir=eff_dir,
                review_rows=eff_review,
                dub_template_rows=dub_template_rows,
            )
        if show:
            self.trilingual_heatmap_dialog.exec()
        return self.trilingual_heatmap_dialog

    def open_move_balance_tuner(self, *, show=True):
        qt_types = studio._qt_types()
        if self.move_balance_dialog is None:
            self.move_balance_dialog = qt_types["SpecialMoveBalanceDialog"](
                project=self.build_classic_mod_project(),
                default_roster_path=self.last_exported_mod_dir,
                parent=self,
            )
        if show:
            self.move_balance_dialog.exec()
        return self.move_balance_dialog

    def export_audit_report(self, mod_dir=None, out_path=None):
        target_dir = mod_dir or self.last_exported_mod_dir
        if target_dir is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to audit")
            if not chosen:
                return None
            target_dir = chosen
        eff_out = out_path
        if eff_out is None and mod_dir is None:
            default_md = str(Path(target_dir).with_name(f"{Path(target_dir).name}_AUDIT_REPORT.md"))
            chosen_md, _ = QFileDialog.getSaveFileName(
                self, "Export Mod Audit Report (Markdown)", default_md, "Markdown (*.md)"
            )
            if not chosen_md:
                return None
            eff_out = chosen_md
        eff_review = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        res = studio.export_studio_audit_report(
            target_dir,
            eff_out,
            project=self.build_classic_mod_project(),
            asset_root=ROOT,
            review_rows=eff_review,
        )
        self.status.setText(f"Exported Mod Audit Report -> {res['report_path']} (overall_valid={res['overall_valid']}).")
        return res

    def _jump_from_preflight(self, chk: dict):
        tab_target = chk.get("tab_target", "")
        item_id = str(chk.get("jump_item_id", "") or "")
        if tab_target == "Arabic Dub Review":
            widget = self.ensure_arabic_moves_review_widget()
            if item_id:
                widget.select_row(item_id)
        elif tab_target == "Audio Pack":
            self.open_audio_pack_editor(show=False)
        self.status.setText(f"Preflight jump -> {tab_target} ({chk.get('title', '')})")

    def open_preflight_dashboard(self, mod_dir=None, *, show=True):
        qt_types = studio._qt_types()
        eff_dir = mod_dir or self.last_exported_mod_dir
        project = self.build_classic_mod_project()
        team_lineup, rules = self.build_classic_lineup_and_rules()
        stages = self.build_classic_stage_overrides()
        eff_review = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        if self.preflight_dialog is None:
            self.preflight_dialog = qt_types["ModPreflightDialog"](
                project,
                mod_dir=eff_dir,
                asset_root=ROOT,
                team_lineup=team_lineup,
                rules_config=rules,
                stage_overrides=stages,
                review_rows=eff_review,
                on_fix_check=self._jump_from_preflight,
                on_clone_workspace=self.clone_starter_workspace,
                parent=self,
            )
        else:
            self.preflight_dialog.preflight_widget.refresh_preflight(
                project,
                mod_dir=eff_dir,
                asset_root=ROOT,
                team_lineup=team_lineup,
                rules_config=rules,
                stage_overrides=stages,
                review_rows=eff_review,
            )
        if show:
            self.preflight_dialog.exec()
        return self.preflight_dialog

    def clone_starter_workspace(self, dest_dir=None, *, project_name=None, preset_id="classic_arabic_dub_kit", dry_run=False):
        target = dest_dir
        if target is None or isinstance(target, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose empty parent folder for Starter Workspace")
            if not chosen:
                return None
            target = str(Path(chosen) / "classic_mod_workspace")
        res = studio.clone_starter_kit_workspace(target, project_name=project_name, preset_id=preset_id, repo_root=ROOT)
        self.last_exported_mod_dir = Path(res["dest_dir"])
        self.import_classic_mod(res["dest_dir"])
        if self.arabic_review_widget is not None and Path(res["review_csv"]).is_file():
            self.arabic_review_widget.load_csv(res["review_csv"])
        if self.preflight_dialog is not None:
            self.preflight_dialog.preflight_widget.refresh_preflight(
                res["bundle"]["project"],
                mod_dir=res["dest_dir"],
                asset_root=res["dest_dir"],
            )
        self.status.setText(f"Cloned starter workspace -> {res['dest_dir']} ({res['preflight']['summary']})")
        return res

    def open_snapshot_diff_restore(self, current_dir=None, reference_dir=None, *, show=True):
        qt_types = studio._qt_types()
        cur = current_dir or self.last_exported_mod_dir
        if self.snapshot_diff_dialog is None:
            self.snapshot_diff_dialog = qt_types["SnapshotDiffRestoreDialog"](cur, reference_dir, parent=self)
        elif cur is not None:
            self.snapshot_diff_dialog.diff_widget.refresh_diff(cur, reference_dir)
        if show:
            self.snapshot_diff_dialog.exec()
        return self.snapshot_diff_dialog

    def _jump_from_workspace_search(self, entry):
        tab_target = str(entry.get("tab_target", ""))
        payload = entry.get("jump_payload") or {}
        if tab_target == "Arabic Dub Review":
            dlg = self.open_arabic_review(show=True)
            rid = str(payload.get("row_id") or entry.get("id") or "")
            if rid and self.arabic_review_widget is not None:
                self.arabic_review_widget.select_row(rid)
            return dlg
        if tab_target == "Audio Pack":
            dlg = self.open_audio_pack_editor(show=True)
            cue_id = str(payload.get("cue_id") or entry.get("id") or "")
            if cue_id and self.audio_pack_widget is not None:
                self.audio_pack_widget.select_cue(cue_id)
            return dlg
        if tab_target == "Special Move Balance Tuner":
            dlg = self.open_move_balance_tuner(show=True)
            mkey = payload.get("move_key") or payload.get("move_id")
            if mkey is not None:
                dlg.balance_widget.select_move(mkey)
            return dlg
        self.status.setText(f"Search hit [{entry.get('category', '')}] {entry.get('id', '')} -> {tab_target}")
        return entry

    def open_workspace_search(self, query="", *, show=True):
        qt_types = studio._qt_types()
        q = "" if isinstance(query, bool) else str(query or "")
        project = self.build_classic_mod_project()
        lineup, _ = self.build_classic_lineup_and_rules()
        routes, _ = self.effective_audio_config()
        rev_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        if self.workspace_search_dialog is None:
            self.workspace_search_dialog = qt_types["GlobalWorkspaceSearchDialog"](
                project,
                mod_dir=self.last_exported_mod_dir,
                team_lineup=lineup,
                review_rows=rev_rows,
                audio_routes=routes,
                on_jump_to_result=self._jump_from_workspace_search,
                parent=self,
            )
        self.workspace_search_dialog.search_widget.run_search(
            q,
            project=project,
            mod_dir=self.last_exported_mod_dir,
            team_lineup=lineup,
            review_rows=rev_rows,
            audio_routes=routes,
        )
        if show:
            self.workspace_search_dialog.exec()
        return self.workspace_search_dialog

    def _apply_rules_inspector(self, payload):
        rules = payload.get("rules_config")
        if rules:
            self.include_lineup_rules.setChecked(True)
            self.rules_config_overrides = copy.deepcopy(rules)
            pidx = self.rules_preset.findData(rules.get("preset", "original"))
            if pidx >= 0:
                self.rules_preset.setCurrentIndex(pidx)
        shader_id = payload.get("shader_preset")
        if shader_id is not None:
            sidx = self.shader_preset.findData(shader_id)
            self.shader_preset.setCurrentIndex(max(0, sidx) if shader_id else 0)
        self.edited()
        self.status.setText(f"Applied rules preset '{(rules or {}).get('preset', 'original')}' to Rebirth Classic mod.")

    def open_rules_campaign_inspector(self, *, show=True):
        qt_types = studio._qt_types()
        _, rules_cfg = self.build_classic_lineup_and_rules()
        eff_rules = rules_cfg or dict(self.rules_config_overrides or {"preset": self.rules_preset.currentData() or "original"})
        stages = self.build_classic_stage_overrides()
        shader = self.shader_preset.currentData() or ""
        project = self.build_classic_mod_project()
        if self.rules_inspector_dialog is None:
            self.rules_inspector_dialog = qt_types["RulesCampaignInspectorDialog"](
                eff_rules,
                stage_overrides=stages,
                shader_preset=shader,
                project=project,
                on_apply=self._apply_rules_inspector,
                parent=self,
            )
        else:
            self.rules_inspector_dialog.inspector_widget.load_state(
                rules_config=eff_rules,
                stage_overrides=stages,
                shader_preset=shader,
                project=project,
            )
        if show:
            self.rules_inspector_dialog.exec()
        return self.rules_inspector_dialog

    def apply_ui_preferences(self, *, theme_id=None, font_scale_percent=None):
        if theme_id is not None:
            self.ui_theme = str(theme_id)
        if font_scale_percent is not None:
            self.ui_font_scale = max(85, min(150, int(font_scale_percent)))
        spec = studio.build_studio_stylesheet(self.ui_theme, self.ui_font_scale)
        self.ui_theme = spec["theme_id"]
        self.ui_font_scale = spec["font_scale_percent"]
        self.setStyleSheet(spec["stylesheet"])
        self.status.setText(f"Rebirth UI: {spec['label']} · {spec['font_scale_percent']}% scale")
        return spec

    def toggle_studio_theme(self):
        return self.apply_ui_preferences(
            theme_id="high_contrast" if self.ui_theme != "high_contrast" else "dark"
        )

    def set_ui_font_scale(self, percent):
        return self.apply_ui_preferences(font_scale_percent=percent)

    def open_story_simulator(self, story_source=None, *, triggers_source=None, start_scene_id=None, language="ar", show=True):
        qt_types = studio._qt_types()
        src = story_source if story_source is not None else self.build_classic_mod_project()
        if self.story_simulator_dialog is None:
            self.story_simulator_dialog = qt_types["StoryFlowSimulatorDialog"](
                src,
                triggers_source=triggers_source,
                start_scene_id=start_scene_id,
                language=language,
                parent=self,
            )
        else:
            self.story_simulator_dialog.simulator_widget.load_story(
                src,
                triggers_source=triggers_source,
                start_scene_id=start_scene_id,
            )
        if show:
            self.story_simulator_dialog.exec()
        return self.story_simulator_dialog

    def open_shortcuts_help(self, *, show=True):
        qt_types = studio._qt_types()
        if self.shortcuts_help_dialog is None:
            self.shortcuts_help_dialog = qt_types["CreatorShortcutsHelpDialog"](
                on_toggle_theme=self.toggle_studio_theme,
                on_set_scale=self.set_ui_font_scale,
                parent=self,
            )
        if show:
            self.shortcuts_help_dialog.exec()
        return self.shortcuts_help_dialog

    def _apply_team_kit_palette(self, payload):
        self.team_kit_overrides = copy.deepcopy(payload["kit_config"])
        self.include_lineup_rules.setChecked(True)
        applied = payload.get("applied")
        if applied and "team_lineup" in applied:
            self.team_lineup_override = copy.deepcopy(applied["team_lineup"])
        else:
            lineup = copy.deepcopy(self.team_lineup_override) if self.team_lineup_override is not None else studio.default_team_lineup()
            lineup["primary_rgb"] = dict(payload["kit"]["lineup_colors"]["primary_rgb"])
            lineup["secondary_rgb"] = dict(payload["kit"]["lineup_colors"]["secondary_rgb"])
            self.team_lineup_override = lineup
        self.edited()
        self.status.setText(payload["kit"]["summary"])

    def open_team_kit_palette_customizer(self, *, pack_dir=None, show=True):
        qt_types = studio._qt_types()
        project = self.build_classic_mod_project()
        lineup, _ = self.build_classic_lineup_and_rules()
        eff_pack = pack_dir or self.last_exported_mod_dir
        if self.team_kit_dialog is None:
            self.team_kit_dialog = qt_types["TeamKitPaletteDialog"](
                project,
                ROOT,
                team_lineup=lineup or self.team_lineup_override or studio.default_team_lineup(),
                pack_dir=eff_pack,
                on_apply=self._apply_team_kit_palette,
                parent=self,
            )
        else:
            self.team_kit_dialog.kit_widget._project = project
            self.team_kit_dialog.kit_widget._team_lineup = lineup or self.team_lineup_override or studio.default_team_lineup()
            self.team_kit_dialog.kit_widget.inspect_assets(project, ROOT, pack_dir=eff_pack)
        if show:
            self.team_kit_dialog.exec()
        return self.team_kit_dialog

    def apply_export_profile(self, profile_id=None):
        pid = profile_id if (isinstance(profile_id, str) and profile_id) else (self.export_profile_combo.currentData() or "rebirth_full_pack")
        spec = studio.resolve_studio_export_profile(pid)
        self.active_export_profile = spec
        pidx = self.export_profile_combo.findData(spec["id"])
        if pidx >= 0:
            self.export_profile_combo.setCurrentIndex(pidx)
        self.include_lineup_rules.setChecked(bool(spec["include_lineup"] or spec["include_rules"]))
        self.bundle_audio_cues.setChecked(bool(spec["bundle_audio_cues"]))
        shader = spec.get("shader_preset") or ""
        sidx = self.shader_preset.findData(shader)
        self.shader_preset.setCurrentIndex(max(0, sidx) if shader else 0)
        if spec["include_campaign_bracket"] and not self.campaign_bracket_stages:
            self.campaign_bracket_stages = [copy.deepcopy(s) for s in studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES]
        self.edited()
        self.status.setText(f"Applied Export Profile: {spec['label']}")
        return spec

    def _apply_campaign_bracket(self, payload):
        self.campaign_bracket_stages = copy.deepcopy(payload["stages"])
        self.stage_override_enabled.setChecked(True)
        if payload["stage_overrides"]:
            st0 = payload["stage_overrides"][0]
            self.stage_index.setValue(int(st0["stage_id"]))
            self.stage_enemy_scale_bps.setValue(int(st0["enemy_scale_bps"]))
            self.stage_ht_recovery.setValue(int(st0["halftime_recovery_percent"]))
            self.stage_xp_mult_bps.setValue(int(st0["xp_multiplier_bps"]))
        self.edited()
        self.status.setText(payload["report"]["summary"])

    def open_campaign_bracket_designer(self, stages=None, *, show=True):
        qt_types = studio._qt_types()
        src = stages if stages is not None else (self.campaign_bracket_stages or studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
        if self.campaign_bracket_dialog is None:
            self.campaign_bracket_dialog = qt_types["CampaignBracketDialog"](
                src,
                on_apply=self._apply_campaign_bracket,
                parent=self,
            )
        else:
            self.campaign_bracket_dialog.bracket_widget.load_stages(src)
        if show:
            self.campaign_bracket_dialog.exec()
        return self.campaign_bracket_dialog

    def open_arabic_csv_merge_wizard(self,
                                     base_csv=None,
                                     external_csv=None,
                                     *,
                                     preserve_existing_approved=True,
                                     show=True):
        qt_types = studio._qt_types()
        eff_base = base_csv or (
            self.last_exported_mod_dir / "arabic_moves_and_ui_review.csv"
            if self.last_exported_mod_dir and (self.last_exported_mod_dir / "arabic_moves_and_ui_review.csv").is_file()
            else studio.default_arabic_moves_review_csv_path()
        )

        def _after_apply(res):
            if res.get("applied") and res.get("csv_kind") == "moves_review" and self.arabic_review_widget is not None:
                self.arabic_review_widget.load_csv(Path(res["base_path"]))
            self.status.setText(res["summary"])

        self.arabic_csv_merge_dialog = qt_types["ArabicCsvMergeWizardDialog"](
            eff_base,
            external_csv,
            preserve_existing_approved=preserve_existing_approved,
            on_applied=_after_apply,
            parent=self,
        )
        if show:
            self.arabic_csv_merge_dialog.exec()
        return self.arabic_csv_merge_dialog

    def run_recovery_audit_and_fix(self, mod_dir=None, *, apply_fixes=True):
        eff_dir = mod_dir or self.last_exported_mod_dir
        res = studio.audit_and_repair_mod_workspace(
            eff_dir,
            project=self.build_classic_mod_project(),
            asset_root=ROOT,
            campaign_bracket=self.campaign_bracket_stages or None,
            apply_fixes=apply_fixes,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def run_host_smoke_verify(self, *, host=None, preview_scene=None, dry_run=False, runner=None, repo_root=None):
        eff_host = host if isinstance(host, str) and host else (self.preview_host_combo.currentData() or "win32")
        eff_scene = (
            preview_scene
            if isinstance(preview_scene, str) and preview_scene
            else (self.preview_scene_combo.currentData() or "campaign_intro")
        )
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        res = studio.run_exported_mod_host_smoke(
            self.build_classic_mod_project(),
            ROOT,
            host=eff_host,
            preview_scene=eff_scene,
            repo_root=repo_root or ROOT,
            runner=runner,
            dry_run=dry_run,
            shader_preset=self.shader_preset.currentData() or None,
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=stage_overrides,
            campaign_bracket=self.campaign_bracket_stages or None,
        )
        self.script_diagnostics.setText(res["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def generate_release_summary(self, mod_dir=None, output_dir=None, *, write: bool = True):
        eff_mod = mod_dir or self.last_exported_mod_dir
        eff_out = output_dir or eff_mod
        if write and eff_out is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose output folder for MOD_RELEASE_SUMMARY.md", str(ROOT))
            if not chosen:
                return None
            eff_out = chosen
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        routes, _cues = self.effective_audio_config()
        res = studio.generate_mod_release_summary_markdown(
            eff_mod,
            project=self.build_classic_mod_project(),
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=stage_overrides,
            campaign_bracket=self.campaign_bracket_stages or None,
            audio_routes=routes or None,
            output_dir=eff_out,
            write=bool(write and eff_out is not None),
        )
        self.script_diagnostics.setText(res["markdown"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def compare_balance_pacing(self, mod_dir=None):
        eff_mod = mod_dir or self.last_exported_mod_dir
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        stage_overrides = self.build_classic_stage_overrides()
        res = studio.compute_mod_balance_delta_table(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else self.build_classic_mod_project(),
            rules_config=rules_config,
            team_lineup=team_lineup,
            stage_overrides=stage_overrides,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #9e2a2b" if res["alert_count"] > 0 else "color: #16523c")
        self.status.setText(res["summary"])
        return res

    def run_cross_reference_check(self, mod_dir=None):
        eff_mod = mod_dir or self.last_exported_mod_dir
        routes, _cues = self.effective_audio_config()
        audio_doc = (
            {"format_version": 1, "pack_name": "Rebirth Draft", "track_overrides": routes}
            if routes
            else None
        )
        res = studio.validate_mod_cross_references(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else None,
            project=self.build_classic_mod_project(),
            audio_manifest=audio_doc,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def run_pre_export_readiness(self, mod_dir=None):
        eff_mod = mod_dir or self.last_exported_mod_dir
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        routes, _cues = self.effective_audio_config()
        res = studio.build_pre_export_readiness_report(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else None,
            project=self.build_classic_mod_project(),
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=self.build_classic_stage_overrides(),
            campaign_bracket=self.campaign_bracket_stages or None,
            audio_routes=routes or None,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet(
            "color: #9e2a2b" if res["status"] == "blocked" else "color: #16523c"
        )
        self.status.setText(res["summary"])
        return res

    def inspect_mod_footprint(self, mod_dir=None):
        eff_mod = mod_dir or self.last_exported_mod_dir
        routes, _cues = self.effective_audio_config()
        res = studio.inspect_exported_mod_footprint(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else self.build_classic_mod_project(),
            shader_preset=(self.shader_preset.currentData() or None) if not (eff_mod and Path(eff_mod).is_dir()) else None,
            audio_routes=routes or None,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def show_preset_delta_summary(self, mod_dir=None, *, format="markdown"):
        eff_mod = mod_dir or self.last_exported_mod_dir
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        routes, _cues = self.effective_audio_config()
        ai_profile = self.build_stage_ai_tactics_profile(strict=False)["profile"]
        res = studio.format_preset_delta_summary(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else self.build_classic_mod_project(),
            rules_config=rules_config,
            team_lineup=team_lineup,
            stage_overrides=self.build_classic_stage_overrides(),
            campaign_bracket=self.campaign_bracket_stages or None,
            audio_routes=routes or None,
            stage_ai_profile=ai_profile,
            format=format,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def run_glossary_consistency_check(self, mod_dir=None, *, dub_template_rows=None):
        eff_mod = mod_dir or self.last_exported_mod_dir
        rev_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        res = studio.audit_arabic_glossary_consistency(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else self.build_classic_mod_project(),
            dub_template_rows=dub_template_rows,
            review_rows=rev_rows,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #9a5b13" if res["warning_count"] > 0 else "color: #16523c")
        self.status.setText(res["summary"])
        return res

    def new_mod_from_starter_kit(self,
                                 dest_dir=None,
                                 *,
                                 source_dir=None,
                                 pack_id=None,
                                 name=None,
                                 author=None,
                                 version=None,
                                 overwrite=False):
        target = dest_dir
        if target is None or isinstance(target, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose empty parent folder for New Classic Mod", str(ROOT))
            if not chosen:
                return None
            target = str(Path(chosen) / "new_classic_mod")
        res = studio.clone_starter_mod_template(
            source_dir,
            target,
            pack_id=pack_id,
            name=name,
            author=author,
            version=version,
            overwrite=overwrite,
            repo_root=ROOT,
        )
        self.last_exported_mod_dir = Path(res["dest_dir"])
        self.import_classic_mod(res["dest_dir"])
        if self.arabic_review_widget is not None and Path(res["review_csv"]).is_file():
            self.arabic_review_widget.load_csv(res["review_csv"])
        self.script_diagnostics.setText(res["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def save_draft_snapshot(self, workspace_dir=None, *, notes: str = ""):
        target = workspace_dir
        if target is None or isinstance(target, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose workspace folder for opt-in draft snapshot", str(ROOT))
            if not chosen:
                return None
            target = chosen
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        routes, _cues = self.effective_audio_config()
        eff_cursor = (
            self.arabic_review_widget.current_bookmark()
            if self.arabic_review_widget is not None
            else self.arabic_review_cursor
        )
        eff_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        res = studio.save_studio_draft_snapshot(
            target,
            project=self.build_classic_mod_project(),
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=self.build_classic_stage_overrides(),
            campaign_bracket=self.campaign_bracket_stages or None,
            shader_preset=self.shader_preset.currentData() or None,
            audio_routes=routes or None,
            review_rows=eff_rows,
            arabic_review_cursor=eff_cursor,
            source_app="rebirth_editor",
            notes=notes,
        )
        self.script_diagnostics.setText(res["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def export_audit_bundle(self, mod_dir=None, output_dir=None, *, write: bool = True):
        eff_mod = mod_dir or self.last_exported_mod_dir
        eff_out = output_dir or eff_mod
        if write and eff_out is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose output folder for EXPORT_AUDIT_REPORT", str(ROOT))
            if not chosen:
                return None
            eff_out = chosen
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        routes, _cues = self.effective_audio_config()
        ai_profile = self.build_stage_ai_tactics_profile(strict=False)["profile"]
        rev_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        res = studio.build_export_audit_bundle(
            eff_mod if (eff_mod and Path(eff_mod).is_dir()) else None,
            project=self.build_classic_mod_project(),
            team_lineup=team_lineup,
            rules_config=rules_config,
            stage_overrides=self.build_classic_stage_overrides(),
            campaign_bracket=self.campaign_bracket_stages or None,
            audio_routes=routes or None,
            stage_ai_profile=ai_profile,
            review_rows=rev_rows,
            output_dir=eff_out,
            write=bool(write and eff_out is not None),
        )
        self.script_diagnostics.setText(res["markdown"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ready"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def revert_arabic_review_row_to_default(self, row_id=None, *, clear_notes=False):
        rw = self.ensure_arabic_moves_review_widget()
        res = rw.revert_selected_row_to_default(row_id, clear_notes=clear_notes)
        self.script_diagnostics.setText(res["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def inspect_audio_pack_pcm(self, pack_or_audio_dir=None):
        eff_dir = pack_or_audio_dir or self.last_exported_mod_dir
        routes, _cues = self.effective_audio_config()
        res = studio.summarize_audio_pack_details(
            eff_dir if (eff_dir and Path(eff_dir).exists()) else None,
            audio_routes=routes or None,
        )
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["ok"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def manage_backups(self, target_path=None, *, keep_count=3, dry_run=False):
        target = target_path or self.last_exported_mod_dir
        if target is None or isinstance(target, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose workspace folder with .studio_backups/", str(ROOT))
            if not chosen:
                return None
            target = chosen
        res = studio.prune_studio_backups(target, keep_count=keep_count, dry_run=dry_run)
        self.script_diagnostics.setText(res["summary"] + f"\nBackup Dir: {res['backup_dir']}")
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def filter_campaign_stages_by_tier(self, tier=None, *, stages=None):
        eff_tier = tier if isinstance(tier, str) and tier else (self.stage_tier_filter.currentData() or "all")
        tidx = self.stage_tier_filter.findData(eff_tier)
        if tidx >= 0:
            self.stage_tier_filter.setCurrentIndex(tidx)
        src_stages = stages if stages is not None else (self.campaign_bracket_stages or studio.CLASSIC_CAMPAIGN_SCHEDULE_TEMPLATES)
        res = studio.filter_campaign_stages_by_tier(src_stages, eff_tier)
        if res["stages"]:
            self.stage_index.setValue(int(res["stages"][0].get("stage_id", 0)))
        self.script_diagnostics.setText(res["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def export_mod_zip(self, mod_dir=None, out_zip=None, *, overwrite=False):
        eff_mod = mod_dir or self.last_exported_mod_dir
        if eff_mod is None or not Path(eff_mod).is_dir():
            chosen = QFileDialog.getExistingDirectory(self, "Choose exported Classic Mod Pack folder to archive", str(ROOT))
            if not chosen:
                return None
            eff_mod = chosen
        dest = out_zip
        if dest is None or isinstance(dest, bool):
            default_zip = str(Path(eff_mod).with_name(f"{Path(eff_mod).name}.zip"))
            chosen_zip, _ = QFileDialog.getSaveFileName(self, "Export Portable Mod .zip", default_zip, "ZIP Archive (*.zip)")
            if not chosen_zip:
                return None
            dest = chosen_zip
        team_lineup, rules_config = self.build_classic_lineup_and_rules()
        routes, _cues = self.effective_audio_config()
        ai_profile = self.build_stage_ai_tactics_profile(strict=False)["profile"]
        rev_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        res = studio.export_mod_pack_zip(
            eff_mod,
            dest,
            rules_config=rules_config,
            team_lineup=team_lineup,
            stage_overrides=self.build_classic_stage_overrides(),
            campaign_bracket=self.campaign_bracket_stages or None,
            audio_routes=routes or None,
            stage_ai_profile=ai_profile,
            review_rows=rev_rows,
            overwrite=overwrite,
        )
        self.script_diagnostics.setText(res["summary"] + f"\nPath: {res['zip_path']}")
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(res["summary"])
        return res

    def verify_mod_zip(self, zip_path=None):
        src = zip_path
        if src is None or isinstance(src, bool):
            chosen, _ = QFileDialog.getOpenFileName(self, "Verify Portable Mod .zip", str(ROOT), "ZIP Archive (*.zip)")
            if not chosen:
                return None
            src = chosen
        res = studio.verify_mod_pack_zip(src)
        self.script_diagnostics.setText(res["formatted_report"])
        self.script_diagnostics.setStyleSheet("color: #16523c" if res["valid"] else "color: #9e2a2b")
        self.status.setText(res["summary"])
        return res

    def restore_draft_snapshot(self, workspace_dir=None):
        target = workspace_dir
        if target is None or isinstance(target, bool):
            chosen = QFileDialog.getExistingDirectory(self, "Choose workspace folder with draft snapshot", str(ROOT))
            if not chosen:
                return None
            target = chosen
        restored = studio.restore_studio_draft_snapshot(target)
        project = restored.get("project")
        if project is not None:
            mdata = project.manifest.to_dict()
            self.mod_pack_id.setText(mdata.get("pack_id", "rebirth.classic.mod"))
            title = mdata.get("title", {})
            for code in ("en", "ar", "ja"):
                if title.get(code):
                    self.prompts[code].setText(title[code])
            scripts_list = project.scripts.to_dict().get("scripts", [])
            if scripts_list:
                self.script_source.setPlainText(scripts_list[0].get("source", ""))
        if restored.get("team_lineup") is not None:
            self.team_lineup_override = copy.deepcopy(restored["team_lineup"])
            self.include_lineup_rules.setChecked(True)
        if restored.get("rules_config") is not None:
            self.rules_config_overrides = copy.deepcopy(restored["rules_config"])
            self.include_lineup_rules.setChecked(True)
        if restored.get("campaign_bracket") is not None:
            self.campaign_bracket_stages = copy.deepcopy(restored["campaign_bracket"])
        if restored.get("audio_routes") is not None:
            self.audio_routes = copy.deepcopy(restored["audio_routes"])
        self.arabic_review_cursor = copy.deepcopy(restored.get("arabic_review_cursor"))
        if self.arabic_review_widget is not None:
            if restored.get("review_rows"):
                self.arabic_review_widget._rows = [dict(r) for r in restored["review_rows"]]
                self.arabic_review_widget._refresh_categories()
                self.arabic_review_widget._populate_table()
            if self.arabic_review_cursor is not None:
                self.arabic_review_widget.restore_bookmark(self.arabic_review_cursor)
        self.script_diagnostics.setText(restored["summary"])
        self.script_diagnostics.setStyleSheet("color: #16523c")
        self.status.setText(restored["summary"])
        return restored

    def build_stage_ai_tactics_profile(self, *, strict=False):
        sid = int(self.stage_index.value())
        return studio.normalize_stage_ai_tactics_profile({
            "stage_id": sid,
            "formation_stance": self.stage_ai_stance.currentData() or "balanced",
            "pressure_intensity_pct": int(self.stage_ai_pressure_pct.value()),
            "keeper_aggression_bias": int(self.stage_ai_gk_bias.value()),
            "signature_move_freq_pct": int(self.stage_ai_move_freq_pct.value()),
        }, stage_id=sid, strict=strict)

    def apply_stage_ai_tactics_profile(self, profile):
        res = studio.normalize_stage_ai_tactics_profile(profile, stage_id=int(self.stage_index.value()), strict=False)
        p = res["profile"]
        self.stage_ai_stance.setCurrentIndex(max(0, self.stage_ai_stance.findData(p["formation_stance"])))
        self.stage_ai_pressure_pct.setValue(int(p["pressure_intensity_pct"]))
        self.stage_ai_gk_bias.setValue(int(p["keeper_aggression_bias"]))
        self.stage_ai_move_freq_pct.setValue(int(p["signature_move_freq_pct"]))
        self.status.setText(res["summary"])
        return res

    def launch_live_classic_preview(self, *, host=None, language=None, preview_scene=None, dry_run=False, runner=None):
        eff_host = host if isinstance(host, str) and host else (self.preview_host_combo.currentData() or "sdl")
        eff_lang = language if isinstance(language, str) and language else (self.preview_lang_combo.currentData() or "ar")
        eff_scene = (
            preview_scene
            if isinstance(preview_scene, str) and preview_scene
            else (self.preview_scene_combo.currentData() or "match_default")
        )
        shader = self.shader_preset.currentData() or None
        res = studio.launch_studio_classic_preview(
            self.build_classic_mod_project(),
            ROOT,
            host=eff_host,
            language=eff_lang,
            preview_scene=eff_scene,
            shader_preset=shader,
            dry_run=dry_run,
            runner=runner,
            repo_root=ROOT,
        )
        self.status.setText(
            f"Live Classic Preview ({eff_host}/{eff_lang}/{eff_scene}): "
            + (res["fallback_reason"] or ("launched" if res["launched"] else "command ready"))
        )
        return res

    def open_classic_mod_wizard(self, output_dir=None, *, launch=False, dry_run=False, runner=None):
        qt_types = studio._qt_types()
        pack_id = self.mod_pack_id.text().strip() or "rebirth.classic.mod"
        default_out = output_dir or str(ROOT / f"{pack_id}-wizard")

        def extras():
            shader = self.shader_preset.currentData() or None
            routes, cues = self.effective_audio_config()
            team_lineup, rules_config = self.build_classic_lineup_and_rules()
            stage_overrides = self.build_classic_stage_overrides()
            return {
                "shader_preset": shader,
                "audio_routes": routes,
                "synth_audio_cues": cues,
                "team_lineup": team_lineup,
                "rules_config": rules_config,
                "stage_overrides": stage_overrides,
                "review_csv_rows": (
                    self.arabic_review_widget.rows()
                    if self.arabic_review_widget is not None else None
                ),
            }

        dialog = qt_types["ClassicModWizardDialog"](
            project_provider=self.build_classic_mod_project,
            asset_root_provider=lambda: ROOT,
            extras_provider=extras,
            default_output=str(default_out),
            parent=self,
            on_exported=lambda res: setattr(
                self, "last_exported_mod_dir", Path(res["exported_dir"])
            ) if res.get("exported_dir") else None,
        )
        if dry_run:
            res = dialog.run_wizard(launch=launch, runner=runner)
            self.status.setText(res.get("summary", ""))
            return res
        dialog.exec()
        if dialog.last_result:
            self.status.setText(dialog.last_result.get("summary", ""))
        return dialog.last_result

    def open_template_gallery(self, preset_id=None, dest_dir=None, *, dry_run=False):
        qt_types = studio._qt_types()

        def on_created(created):
            self.import_classic_mod(created["dest_dir"])
            widget = self.ensure_arabic_moves_review_widget(created["review_csv"])
            readiness = widget.refresh_readiness(dub_template_path=created["dub_template_csv"])
            self.status.setText(
                f"Created template '{created['label']}' in {Path(created['dest_dir']).name} · {readiness['summary']}"
            )

        dialog = qt_types["TemplateGalleryDialog"](
            default_parent=str(ROOT),
            parent=self,
            on_created=on_created,
        )
        if dry_run:
            chosen_preset = preset_id or next(iter(studio.CLASSIC_MOD_TEMPLATE_PRESETS))
            chosen_dest = dest_dir or str(ROOT / f"{chosen_preset}-kit")
            return dialog.create_and_open(chosen_preset, chosen_dest)
        dialog.exec()
        return dialog.last_created

    def restore_backup_for_file(self, target_path=None, backup_path=None):
        if target_path is None or isinstance(target_path, bool):
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Choose file to restore from .studio_backups", str(ROOT), "Mod files (*.csv *.json)"
            )
            if not chosen:
                return None
            target_path = chosen
        res = studio.restore_studio_backup(target_path, backup_path)
        if self.arabic_review_widget is not None and self.arabic_review_widget.csv_path == Path(target_path):
            self.arabic_review_widget.load_csv(target_path)
        self.status.setText(f"Restored {Path(target_path).name} from {Path(res['from_backup']).name}.")
        return res

    def open_mod_diff_summary(self, mod_dir=None, baseline_dir=None, *, dry_run=False):
        qt_types = studio._qt_types()
        target = mod_dir or self.last_exported_mod_dir
        if target is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to summarize")
            if not chosen:
                return None
            target = chosen
        summary = studio.summarize_mod_changes_vs_baseline(target, baseline_dir)
        self.script_diagnostics.setText(summary["formatted_report"])
        self.status.setText(summary["summary"])
        dialog = qt_types["ModChangeSummaryDialog"](summary, parent=self)
        if dry_run:
            return summary
        dialog.exec()
        return summary

    def export_shareable_package(self, source_dir=None, out_path=None, *, format: str = "zip", dry_run=False):
        src = source_dir or self.last_exported_mod_dir
        if src is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder to share")
            if not chosen:
                return None
            src = chosen
        dest = out_path
        if dest is None or isinstance(dest, bool):
            default_name = f"{Path(src).name}-shareable.zip" if format == "zip" else f"{Path(src).name}-shareable"
            if format == "zip":
                chosen, _ = QFileDialog.getSaveFileName(
                    self, "Export Shareable Mod Package (.zip)", str(ROOT / default_name), "ZIP Archive (*.zip)"
                )
            else:
                chosen = QFileDialog.getExistingDirectory(self, "Choose parent folder for clean shareable folder")
                if chosen:
                    chosen = str(Path(chosen) / default_name)
            if not chosen:
                return None
            dest = chosen
        res = studio.export_shareable_mod_package(src, dest, format=format)
        self.status.setText(res["summary"])
        return res

    def import_shareable_package(self, pkg_path=None, dest_dir=None, *, dry_run=False):
        src = pkg_path
        if src is None or isinstance(src, bool):
            chosen, _ = QFileDialog.getOpenFileName(
                self, "Import Shareable Mod Package (.zip)", str(ROOT), "ZIP Archive (*.zip)"
            )
            if not chosen:
                chosen = QFileDialog.getExistingDirectory(self, "Or choose Shareable Mod folder", str(ROOT))
            if not chosen:
                return None
            src = chosen
        dest = dest_dir
        if dest is None or isinstance(dest, bool):
            parent = QFileDialog.getExistingDirectory(self, "Choose parent folder for extracted Classic Mod Pack", str(ROOT))
            if not parent:
                return None
            stem = Path(src).stem if Path(src).is_file() else Path(src).name
            dest = str(Path(parent) / f"{stem}-imported")
        res = studio.import_shareable_mod_package(src, dest)
        self.import_classic_mod(res["dest_dir"])
        if res.get("review_csv"):
            widget = self.ensure_arabic_moves_review_widget(res["review_csv"])
            widget.refresh_readiness(dub_template_path=res.get("dub_template_csv"))
        self.status.setText(res["summary"])
        return res

    def open_arabic_dub_batch_sync(self, mod_pack_dir=None, *, dub_template_path=None, dry_run=False, apply=True):
        qt_types = studio._qt_types()
        target = mod_pack_dir or self.last_exported_mod_dir
        if target is None:
            chosen = QFileDialog.getExistingDirectory(self, "Choose Classic Mod Pack folder for Arabic Dub Batch Sync")
            if not chosen:
                return None
            target = chosen
        target = Path(target)
        review_rows = self.arabic_review_widget.rows() if self.arabic_review_widget is not None else None
        default_dub = dub_template_path or (
            target / "arabic_dub_template.csv"
            if (target / "arabic_dub_template.csv").is_file()
            else studio.default_arabic_dub_template_csv_path(ROOT)
        )
        default_rev = (
            self.arabic_review_widget.csv_path
            if (self.arabic_review_widget is not None and self.arabic_review_widget.csv_path is not None)
            else (
                target / "arabic_moves_and_ui_review.csv"
                if (target / "arabic_moves_and_ui_review.csv").is_file()
                else studio.default_arabic_moves_review_csv_path(ROOT)
            )
        )
        dlg = qt_types["ArabicDubBatchSyncDialog"](
            default_mod_dir=str(target),
            default_dub_path=str(default_dub),
            default_review_path=str(default_rev),
            review_rows=review_rows,
            parent=self,
        )
        if dry_run:
            res = dlg.run_sync(apply=apply)
            self.status.setText(res.get("summary", ""))
            return res
        dlg.exec()
        if dlg.last_result:
            self.status.setText(dlg.last_result.get("summary", ""))
        return dlg.last_result

    def keep_changes(self):
        if not self.isWindowModified():
            return True
        choice = QMessageBox.question(self, "Unsaved changes", "Save your changes first?",
                                      QMessageBox.StandardButton.Save | QMessageBox.StandardButton.Discard |
                                      QMessageBox.StandardButton.Cancel, QMessageBox.StandardButton.Save)
        return choice == QMessageBox.StandardButton.Discard or (choice == QMessageBox.StandardButton.Save and self.save())

    def new_file(self):
        if self.keep_changes():
            self.load(Scenario(), None)

    def open_file(self):
        path, _ = QFileDialog.getOpenFileName(self, "Open scenario", str(self.path.parent if self.path else EXAMPLES), FILTER)
        if not path or not self.keep_changes():
            return
        try:
            scenario = read_scenario(path)
        except (OSError, ValueError) as error:
            QMessageBox.warning(self, "Could not open scenario", str(error))
            return
        self.load(scenario, Path(path))

    def save_as(self):
        path, _ = QFileDialog.getSaveFileName(self, "Save scenario", str(self.path or Path.home() / "match.rebirth"), FILTER)
        if not path:
            return False
        path = Path(path)
        if path.suffix.lower() != ".rebirth":
            QMessageBox.warning(self, "Choose a scenario filename", "Use a filename ending in .rebirth.")
            return False
        return self.save_to(path)

    def save(self):
        return self.save_to(self.path) if self.path else self.save_as()

    def save_to(self, path):
        try:
            write_scenario(path, self.draft())
        except (OSError, ValueError) as error:
            QMessageBox.warning(self, "Could not save scenario", str(error))
            return False
        self.path = path
        self.identify_file()
        self.status.setText(f"Saved {path.name}.")
        return True

    def play(self):
        if self.preview_dir:
            return
        try:
            scenario = self.draft()
            scenario.validate()
            self.launch_preview(scenario, self.language.currentData())
        except (OSError, ValueError) as error:
            QMessageBox.warning(self, "Could not start match", str(error))

    def update_recording_buttons(self):
        available = self.preview_dir is None and self.last_playtest.is_file()
        self.resume_button.setEnabled(available)
        self.review_button.setEnabled(available)
        self.export_action.setEnabled(available)
        self.review_file_action.setEnabled(self.preview_dir is None)

    def export_recording(self):
        path, _ = QFileDialog.getSaveFileName(self, "Export last playtest",
                                              str(Path.home() / "Playtest.cmjpractice"), RECORDING_FILTER)
        if not path:
            return
        target = Path(path)
        if target.suffix.lower() != ".cmjpractice":
            QMessageBox.warning(self, "Choose a recording filename", "Use a filename ending in .cmjpractice.")
            return
        try:
            if target.exists() and target.samefile(self.last_playtest):
                self.status.setText("The last playtest is already saved there.")
                return
            with tempfile.TemporaryDirectory(dir=target.parent, prefix=".rebirth-export-") as folder:
                staging = Path(folder) / "playtest.cmjpractice"
                with self.last_playtest.open("rb") as source, staging.open("wb") as output:
                    shutil.copyfileobj(source, output)
                    if not output.tell():
                        raise OSError("The last playtest is empty.")
                staging.replace(target)
        except OSError as error:
            self.update_recording_buttons()
            QMessageBox.warning(self, "Could not export playtest", str(error))
            return
        self.status.setText(f"Exported {target.name}.")

    def review_file(self):
        path, _ = QFileDialog.getOpenFileName(self, "Review a recording", str(Path.home()), RECORDING_FILTER)
        if path:
            self.open_recording(review=True, source=Path(path))

    def open_recording(self, *, review, source=None):
        if self.preview_dir:
            return
        try:
            self.launch_preview(None, self.language.currentData(), review=review, source=source)
        except OSError as error:
            self.update_recording_buttons()
            QMessageBox.warning(self, "Could not open playtest", str(error))

    def launch_preview(self, scenario, language, *, review=False, source=None):
        if not self.game.is_file():
            raise FileNotFoundError(f"The Rebirth match window is missing. Expected {self.game}")
        self.last_playtest.parent.mkdir(parents=True, exist_ok=True)
        preview = PlaytestDirectory(self.last_playtest.parent)
        try:
            directory = Path(preview.name)
            if scenario is None:
                path = directory / "recording.cmjpractice"
                shutil.copyfile(source if source is not None else self.last_playtest, path)
                if path.stat().st_size == 0:
                    raise OSError("The selected recording is empty.")
                if review:
                    path.chmod(0o400)
                arguments = ["--watch" if review else "--resume", str(path)]
            else:
                path = directory / "preview.rebirth"
                write_scenario(path, scenario)
                arguments = ["--rebirth", str(path)]
        except (OSError, ValueError):
            preview.cleanup()
            raise
        if not review:
            arguments.extend(("--input-log", str(directory / "playtest.cmjpractice")))
        arguments.extend(("--language", language))
        if self.aspect.currentData():
            arguments.extend(("--aspect", self.aspect.currentData()))
        if self.game.stem.lower() == "captain-match-window":
            arguments.insert(0, "--practice")
        self.preview_dir = preview
        self.reviewing = review
        self.play_button.setEnabled(False)
        self.update_recording_buttons()
        self.stop_button.setEnabled(True)
        if review:
            self.status.setText("Review running. Space plays or pauses the replay.")
        elif scenario is None:
            self.status.setText("Playtest reopened. Press Space in the match to continue.")
        else:
            self.status.setText("Preview running. Close the match or choose Stop preview to keep your place.")
        self.process.setWorkingDirectory(preview.name)
        self.process.start(str(self.game), arguments)

    def stop_preview(self):
        if self.preview_dir:
            self.stopping = True
            self.stop_button.setEnabled(False)
            self.process.terminate()
            self.stop_timer.start(2500)

    def preview_finished(self, exit_code, exit_status):
        output = bytes(self.process.readAllStandardOutput()).decode("utf-8", errors="replace").strip()
        successful = exit_code == 0 and exit_status == QProcess.ExitStatus.NormalExit
        preserve_playtest = False
        if self.reviewing:
            if successful or self.stopping:
                message = "Review closed."
            else:
                detail = output.splitlines()[0][:400] if output else "Check that this is a valid match recording."
                message = f"Could not review this recording. {detail}"
        elif successful and self.preview_dir:
            capture = Path(self.preview_dir.name) / "playtest.cmjpractice"
            try:
                if not capture.stat().st_size:
                    raise OSError("The match recording is empty.")
                capture.replace(self.last_playtest)
                if self.last_playtest == self.recording_dir / "last-playtest.cmjpractice":
                    try:
                        (self.recording_dir / "recovered-playtest.txt").unlink(missing_ok=True)
                    except OSError:
                        pass
                message = "Playtest saved. Resume playtest reopens it paused."
            except OSError as error:
                try:
                    has_capture = capture.stat().st_size > 0
                except FileNotFoundError:
                    has_capture = False
                except OSError:
                    has_capture = True
                if has_capture:
                    self.last_playtest = capture
                    preserve_playtest = True
                    remembered = remember_recovered_playtest(self.recording_dir, capture)
                    message = (f"Could not update the previous playtest. The new recording is kept at {capture}. "
                               "You can resume, review or export it. " +
                               ("It will be available after reopening the editor." if remembered
                                else "Keep this path to find it after reopening the editor."))
                else:
                    message = f"Could not keep this playtest. {error}"
        elif self.stopping:
            message = "The preview stopped before it could save."
        else:
            message = output[-500:] or f"The match closed with exit code {exit_code}."
        self.reset_preview(message, preserve_playtest=preserve_playtest)

    def preview_error(self, error):
        if error == QProcess.ProcessError.FailedToStart:
            self.reset_preview(f"Could not open the match. {self.process.errorString()}")

    def reset_preview(self, message, *, preserve_playtest=False):
        self.stop_timer.stop()
        self.stopping = False
        self.reviewing = False
        if self.preview_dir:
            if not preserve_playtest:
                self.preview_dir.cleanup()
            self.preview_dir = None
        self.play_button.setEnabled(True)
        self.update_recording_buttons()
        self.stop_button.setEnabled(False)
        self.status.setText(message)

    def closeEvent(self, event):
        if not self.keep_changes():
            event.ignore()
            return
        if self.preview_dir:
            self.stop_preview()
            if not self.process.waitForFinished(2500):
                self.process.kill()
                self.process.waitForFinished(2500)
        event.accept()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", nargs="?", type=Path)
    parser.add_argument("--game", type=Path, default=default_game())
    parser.add_argument("--recording-dir", type=Path, help="Use a separate folder for playtest recordings.")
    args = parser.parse_args()
    app = QApplication(sys.argv[:1])
    if "Fusion" in QStyleFactory.keys():
        app.setStyle("Fusion")
    app.styleHints().setColorScheme(Qt.ColorScheme.Light)
    window = Editor(args.game, recording_dir=args.recording_dir)
    if args.scenario:
        try:
            window.load(read_scenario(args.scenario), args.scenario.resolve())
        except (ValueError, OSError) as error:
            QMessageBox.warning(window, "Could not open scenario", str(error))
    window.show()
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
