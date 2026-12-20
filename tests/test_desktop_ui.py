import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class DesktopUiRegressionTests(unittest.TestCase):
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

    def test_keyboard_navigation_cannot_bypass_validation_or_busy_state(self):
        source = (ROOT / "desktop" / "main.py").read_text(encoding="utf-8")
        self.assertIn("self._next()", source)
        self.assertIn("if self.busy:", source)
        self.assertIn("self._back()", source)


if __name__ == "__main__":
    unittest.main()
