import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class DesktopUiRegressionTests(unittest.TestCase):
    def test_desktop_wizard_visual_system_has_clear_focus_and_step_hierarchy(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('outline=FOCUS if self.focused else BORDER', source)
        self.assertIn('self.entry.bind("<FocusIn>", self._focus_in, add="+")', source)
        self.assertIn('text=f"STEP {self.step + 1} OF {len(STEP_NAMES)}"', source)
        self.assertIn('bg=BLUE if complete else "#c5dce7", height=3', source)
        self.assertIn('text=STEP_NAMES[self.step].upper()', source)
        self.assertIn('text="WII MENU  /  ASSET BUILDER"', source)
        self.assertIn('highlightbackground="#d6e8f0"', source)
        self.assertNotIn("def _animate_scanlines", source)

    def test_build_review_uses_aligned_scan_friendly_rows(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('row_bg = "#f4f9fc" if index % 2 == 0 else WHITE', source)
        self.assertIn('text=label.upper()', source)
        self.assertIn('font=bold_font(9)', source)

    def test_status_feedback_uses_semantic_state_colours(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('self.status.trace_add("write", self._refresh_status_style)', source)
        self.assertIn('("failed", "unavailable", "error")', source)
        self.assertIn('("building", "preparing", "extracting", "encoding", "packaging", "writing")', source)
        self.assertIn('self.status_label.configure(fg=color)', source)

    def test_completed_wizard_steps_are_clickable(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("reachable = index <= self.step and not self.busy", source)
        self.assertIn("self._jump_to_step(target)", source)
        self.assertIn("if self.busy or target < 0 or target > self.step:", source)

    def test_keyboard_navigation_shortcuts_are_registered(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('self.root.bind("<Alt-Left>", self._shortcut_back)', source)
        self.assertIn('self.root.bind("<Alt-Right>", self._shortcut_next)', source)
        self.assertIn('self.root.bind("<Control-Left>", self._shortcut_back)', source)
        self.assertIn('self.root.bind("<Control-Right>", self._shortcut_next)', source)
        self.assertIn('self.root.bind("<Escape>", self._shortcut_back)', source)

    def test_file_picker_shows_live_selection_validation(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("def refresh_selection(_event=None):", source)
        self.assertIn("File not found:", source)
        self.assertIn("✓ Selected:", source)
        self.assertIn("Optional · banner audio will be used when available.", source)
        self.assertIn('row, text="Clear", style="Wii.TButton"', source)
        self.assertIn('variable.set(""), refresh_selection()', source)
        self.assertIn("browse_button.configure(command=choose_and_refresh)", source)
        self.assertNotIn("for child in row.winfo_children()", source)

    def test_title_field_has_live_wii_title_length_counter(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("title_counter = tk.StringVar", source)
        self.assertIn("f\"{length}/42 characters\"", source)
        self.assertIn('counter_label.configure(fg=DANGER if length > 42 else MUTED)', source)
        self.assertIn('title_field.entry.bind("<<Paste>>", update_title_counter)', source)
        self.assertIn('title_field.entry.bind("<<Cut>>", update_title_counter)', source)

    def test_build_feedback_names_the_active_processing_stage(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        for stage in (
            "Preparing project folder",
            "Extracting banner frames",
            "Encoding Wii banner animation",
            "Preparing channel icon",
            "Encoding channel sound",
            "Packaging channel banner content",
        ):
            with self.subTest(stage=stage):
                self.assertIn(stage, source)

    def test_build_button_is_reenabled_after_success(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('self.build_button.configure(state="normal")', source)
        self.assertIn('self.status.set("Build complete · " + project.name)', source)

    def test_output_folder_has_live_status_and_file_path_guard(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("def refresh_output_status(_event=None):", source)
        self.assertIn("New output folder will be created when you build.", source)
        self.assertIn("This path exists but is not a folder.", source)
        self.assertIn('output_field.entry.bind("<<Paste>>", refresh_output_status)', source)
        self.assertIn('path_field.entry.bind("<<Paste>>", refresh_selection)', source)
        self.assertIn("The selected output path is a file, not a folder.", source)
        self.assertIn("output_browse.configure(command=choose_output_and_refresh)", source)

    def test_wizard_shortcuts_leave_text_cursor_navigation_alone(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn('isinstance(event.widget, tk.Entry) and event.keysym in ("Left", "Right")', source)

    def test_keyboard_navigation_cannot_bypass_validation_or_busy_state(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("self._next()", source)
        self.assertIn("if self.busy:", source)
        self.assertIn("self._back()", source)


if __name__ == "__main__":
    unittest.main()
