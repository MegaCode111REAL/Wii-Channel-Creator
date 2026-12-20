import struct
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def png_dimensions(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:24]
    if len(data) != 24 or data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise AssertionError(f"Invalid PNG header: {path}")
    return struct.unpack(">II", data[16:24])


class WiiUiRegressionTests(unittest.TestCase):
    def test_wii_screen_is_painted_white_before_content(self):
        host = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        white = "wcc_gui_draw_rect(0, 0, 640, 480, RGBA(255, 255, 255, 255), 1);"
        self.assertGreaterEqual(host.count(white), 2)
        self.assertLess(host.index(white), host.index("wcc_draw_screen_content();"))

    def test_pointer_and_dpad_share_wrapping_selection(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("selected = selected <= 0 ? entry_count - 1 : selected - 1;", main)
        self.assertIn("selected = selected + 1 >= entry_count ? 0 : selected + 1;", main)
        self.assertIn("Pointer hover and D-pad operate on the same persistent selection.", main)
        self.assertIn("pointer_moved_this_frame && wd && wd->ir.valid", main)
        self.assertIn("wcc_last_pointer_x + 2.0f", main)
        self.assertIn("A always activates the highlighted item, independent of IR position.", main)
        self.assertIn("if (hover_row >= 0 && hover_row < entry_count) selected = hover_row;", main)

    def test_scrollbar_can_be_dragged_and_reports_warnings(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        host = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        self.assertIn("static bool scrollbar_dragging = false;", main)
        self.assertIn("WPAD_ButtonsHeld(0)", main)
        self.assertIn('wcc_log("scrollbar drag start:', main)
        self.assertIn('wcc_log("scrollbar drag end:', main)
        self.assertIn("wcc_log_warning(", main)
        self.assertIn("wcc_log_error(", main)
        self.assertIn("invalid texture %p", host)
        self.assertIn("texture ready %p", host)
        self.assertIn("wcc_log_render_diagnostic(2, message)", host)

    def test_normal_wii_pointer_is_not_obscured_by_fallback_crosshair(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        start = main.index("static void draw_wii_pointer_overlay(void)")
        end = main.index("static void draw_update_popup", start)
        pointer = main[start:end]
        self.assertIn("if (wii_cursor && wii_cursor->data)", pointer)
        self.assertIn("} else {", pointer)
        self.assertIn("wcc_gui_draw_texture(wii_cursor, x - 20.0f, y - 6.0f", pointer)
        self.assertIn("0.5f, 0.5f, 255", pointer)
        self.assertIn("RGBA(70, 220, 255, 255)", pointer)
        self.assertEqual(png_dimensions(ROOT / "wii" / "data" / "wii_pointer.png"), (96, 96))

    def test_diagnostics_and_high_contrast_pointer_exist(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn('fopen("sd:/wcc.log", "a")', main)
        self.assertIn('fopen("usb1:/wcc.log", "a")', main)
        self.assertIn('wcc_log("HOME opened:', main)
        self.assertIn("RGBA(70, 220, 255, 255)", main)
        self.assertIn("wcc_log(\"scan complete:", main)

    def test_workflow_stepper_and_file_icons_are_rendered(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("draw_workflow_stepper(creation_mode ? (output_path_confirmed ? 4 : 3)", main)
        self.assertIn("static void draw_file_icon(", main)
        self.assertIn("draw_file_icon(38, y + 2, icon_kind", main)
        self.assertIn("has_suffix(entries[index].name, \".dol\")", main)
        self.assertIn("entries[index].is_homebrew ? 6", main)
        self.assertIn("entries[index].is_project ? 7", main)
        self.assertIn(" +hidden", main)
        self.assertIn('snprintf(label, sizeof(label), "%.69s...", entries[index].name);', main)
        self.assertIn("if (hm_button && hm_button->data)", main)
        self.assertIn("if (hm_wiimote && hm_wiimote->data)", main)
        self.assertIn("if (hm_battery_bar && hm_battery && hm_battery_bar->data && hm_battery->data)", main)

    def test_png_preview_is_actually_drawn_and_has_back_hint(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        preview_start = main.index("} else if (preview_active && preview_texture) {")
        preview_end = main.index("} else if (active_tab == 1)", preview_start)
        preview = main[preview_start:preview_end]
        self.assertIn("wcc_gui_draw_texture(preview_texture", preview)
        self.assertIn("preview_texture->data && preview_texture->w > 0", preview)
        self.assertIn("Preview could not be rendered.", preview)
        self.assertIn("scale_x", preview)
        self.assertIn("scale_y", preview)
        self.assertIn('"B BACK"', preview)

    def test_about_screen_is_reachable_and_explains_controls(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("down & WPAD_BUTTON_2", main)
        self.assertIn("2 ABOUT", main)
        self.assertIn("Return to browser", main)
        self.assertIn("WAD still requires a supported template", main)
        self.assertIn("2 Toggle About", main)
        self.assertIn("else if (!preview_active && active_tab == 1)", main)
        self.assertIn("if (down & WPAD_BUTTON_PLUS)", main)
        self.assertIn("if (down & WPAD_BUTTON_MINUS)", main)
        self.assertIn("!detail_mode && !preview_active", main)

    def test_stepper_is_visible_for_target_banner_output_and_create_steps(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("if (!preview_active && active_tab == 0)", main)
        self.assertIn("app_picker_mode ? 2 : 1", main)
        self.assertIn("draw_workflow_stepper(creation_mode ? (output_path_confirmed ? 4 : 3)", main)
        self.assertIn('{"TARGET", "BANNER", "OUTPUT", "CREATE"}', main)
        background = main.index("wcc_gui_draw_rect(0, 72, 640, 72")
        stepper = main.index("draw_workflow_stepper(creation_mode")
        self.assertLess(background, stepper)

    def test_wii_output_keyboard_shows_live_path_validation(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        host = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        self.assertIn("int wcc_validate_output_wad_path(const char *path)", main)
        self.assertIn("wcc_validate_output_wad_path(const char *path)", host)
        self.assertIn("Path format looks valid.", host)
        self.assertIn("Expected sd:/... or usb1:/... ending in .wad.", host)
        self.assertIn("if (wcc_validate_output_wad_path(value))", host)
        self.assertIn('if (column == 5 && !wcc_validate_output_wad_path(value))', host)
        self.assertIn('label = "FIX PATH";', host)
        self.assertIn("Do not close the keyboard with a malformed destination.", host)
        self.assertIn("static const int yPositions[] = {153, 198, 243, 288};", host)
        self.assertIn("if (y >= 338 && y < 380)", host)

    def test_banner_picker_can_switch_storage_and_toggle_hidden_files(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn('app_picker_mode ? "A SELECT  B BACK  + HIDDEN"', main)
        self.assertIn("else if (!detail_mode && !preview_active)", main)
        self.assertIn("if (down & WPAD_BUTTON_PLUS)", main)
        self.assertIn('draw_text(530, 132, 9, C_BLUE, "1 DEVICE")', main)

    def test_browser_header_matches_the_active_screen(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn('preview_active ? "PREVIEW"', main)
        self.assertIn('app_picker_mode ? "A SELECT  B BACK  + HIDDEN"', main)
        self.assertIn('"This folder could not be opened."', main)
        self.assertIn('"Check that SD/USB storage is connected and FAT32 formatted."', main)

    def test_export_ui_does_not_promise_unavailable_wad_creation(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("WAD EXPORT NOT AVAILABLE YET", main)
        self.assertIn("No file will be written", main)
        self.assertNotIn("Press A to create the forwarder WAD.", main)

    def test_pointer_is_the_final_draw_layer(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        start = main.index("static void draw_ui(void)")
        end = main.index("int main(int argc, char **argv)", start)
        draw = main[start:end]
        self.assertLess(draw.index("wcc_gui_draw();"), draw.index("draw_wii_pointer_overlay();"))
        self.assertLess(draw.index("draw_wii_pointer_overlay();"), draw.index("GRRLIB_Render();"))

    def test_home_artwork_is_not_covered_by_opaque_fallbacks(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        button_start = main.index("static void draw_home_menu_button(int index)")
        button_end = main.index("void wcc_draw_home_menu_overlay", button_start)
        buttons = main[button_start:button_end]
        self.assertIn("if (hm_button && hm_button->data)", buttons)
        self.assertIn("if (hm_close && hm_close->data)", buttons)
        self.assertIn("if (hm_wiimote && hm_wiimote->data)", main)
        self.assertIn("if (hm_battery_bar && hm_battery && hm_battery_bar->data && hm_battery->data)", main)
        self.assertIn("if (top && top->data)", main)
        self.assertIn("if (bottom && bottom->data)", main)
        self.assertIn("top_hover && hm_top_over && hm_top_over->data", main)
        self.assertIn("bottom_hover && hm_bottom_over && hm_bottom_over->data", main)
        self.assertNotIn("wcc_gui_draw_rect(left_x, button_y, HOME_BUTTON_W, HOME_BUTTON_H, RGBA(250, 253, 255, alpha), 1);\n        wcc_gui_draw_rect(left_x", buttons)

    def test_home_strips_use_original_wiixplorer_left_alignment(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("draw_home_texture_alpha(top, 0.0f, top_y", main)
        self.assertIn("draw_home_texture_alpha(bottom, 0.0f, bottom_y", main)

    def test_wiimote_uses_original_wiixplorer_bottom_alignment(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("const int remote_y = 368 + (int)(112.0f * (1.0f - t));", main)
        self.assertNotIn("120.0f + 112.0f * (1.0f - t)", main)
        self.assertEqual(png_dimensions(ROOT / "wii" / "data" / "wiixplorer" / "wiimote.png"), (88, 344))

    def test_home_strip_assets_match_original_768_by_112_layout(self):
        assets = ROOT / "wii" / "data" / "wiixplorer"
        for name in ("homemenu_top.png", "homemenu_top_over.png",
                     "homemenu_bottom.png", "homemenu_bottom_over.png"):
            with self.subTest(asset=name):
                self.assertEqual(png_dimensions(assets / name), (768, 112))


if __name__ == "__main__":
    unittest.main()
