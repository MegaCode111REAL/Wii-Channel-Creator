/*
 * Wii Channel Creator - WiiXplorer GUI framework host.
 *
 * The framework owns the screen and modal keyboard elements. The existing
 * WCC screen renderer is hosted as a GuiElement so the WiiXplorer frame owns
 * its update/draw lifecycle; the pointer remains the final layer in main.c.
 *
 * WiiXplorer GUI portions retain their upstream GPL-3.0-or-later notices.
 */
#include <grrlib.h>
#include <stdio.h>
#include <string.h>
#include "GUI/gui_frame.h"
#include "GUI/gui_trigger.h"
#include "GUI/gui_text.h"
#include "GUI/gui_image.h"
#include "GUI/VideoOperations/video.h"

extern "C" {
void wcc_draw_screen_content(void);
void wcc_draw_header_background(void);
void wcc_draw_home_menu_overlay(void);
void wcc_draw_home_menu_button(int index);
void wcc_draw_home_menu_foreground(void);
int wcc_validate_output_wad_path(const char *path);
}

/* WiiXplorer framework globals supplied by this standalone WCC host. */
u32 frameCount = 0;
int screenwidth = 640;
int screenheight = 480;

static GuiFrame *wccRootFrame = 0;
static GuiTrigger wccInputTrigger;

static void wcc_copy_text(char *destination, size_t capacity, const char *source)
{
    if (!destination || capacity == 0)
        return;
    if (!source)
        source = "";
    snprintf(destination, capacity, "%s", source);
}

static void wcc_draw_raw_texture(const u8 *image, int texWidth, int texHeight,
                                 int format, float x, float y, float z,
                                 float angle, float scaleX, float scaleY,
                                 u8 alpha, int x1, int x2, int y1, int y2)
{
    GRRLIB_texImg texture;
    (void)z;
    if (!image || texWidth <= 0 || texHeight <= 0 ||
        x2 <= x1 || y2 <= y1 || scaleX <= 0.0f || scaleY <= 0.0f ||
        alpha == 0)
        return;

    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > texWidth) x2 = texWidth;
    if (y2 > texHeight) y2 = texHeight;
    if (x2 <= x1 || y2 <= y1)
        return;

    /* CPU-loaded image buffers must be visible to GX before sampling. */
    if (format == GX_TF_RGBA8)
        DCFlushRange((void *)image, (u32)texWidth * (u32)texHeight * 4u);
    else if (format == GX_TF_RGB565 || format == GX_TF_RGB5A3)
        DCFlushRange((void *)image, (u32)texWidth * (u32)texHeight * 2u);
    else if (format == GX_TF_I8 || format == GX_TF_IA4)
        DCFlushRange((void *)image, (u32)texWidth * (u32)texHeight);

    memset(&texture, 0, sizeof(texture));
    texture.w = (u32)texWidth;
    texture.h = (u32)texHeight;
    texture.tilew = (u32)texWidth;
    texture.tileh = (u32)texHeight;
    texture.format = (u32)format;
    texture.data = (void *)image;

    /* Reuse GRRLIB's configured 2D projection and texture state. */
    GRRLIB_DrawPart(x, y, (f32)x1, (f32)y1,
                    (f32)(x2 - x1), (f32)(y2 - y1),
                    &texture, angle, scaleX, scaleY,
                    RGBA(255, 255, 255, alpha));
}

void Menu_DrawImg(const u8 *img, int width, int height, int format,
                  float x, float y, float z, float angle,
                  float scaleX, float scaleY, u8 alpha)
{
    wcc_draw_raw_texture(img, width, height, format, x, y, z, angle,
                         scaleX, scaleY, alpha, 0, width, 0, height);
}

void Menu_DrawImgCut(const u8 *img, int width, int height, int format,
                     float x, float y, float z, float angle,
                     float scaleX, float scaleY, u8 alpha,
                     int x1, int x2, int y1, int y2)
{
    wcc_draw_raw_texture(img, width, height, format, x, y, z, angle,
                         scaleX, scaleY, alpha, x1, x2, y1, y2);
}

extern "C" void wcc_log_render_diagnostic(int severity, const char *message);

extern "C" void wcc_gui_draw_texture(GRRLIB_texImg *texture, f32 x, f32 y,
                                      f32 scaleX, f32 scaleY, u8 alpha)
{
    static const GRRLIB_texImg *reported[32];
    static unsigned reported_count = 0;
    if (!texture) {
        static bool null_reported = false;
        if (!null_reported) {
            null_reported = true;
            wcc_log_render_diagnostic(1, "wcc_gui_draw_texture received a NULL texture");
        }
        return;
    }
    if (!texture->data || texture->w == 0 || texture->h == 0 ||
        texture->tilew == 0 || texture->tileh == 0) {
        bool seen = false;
        for (unsigned i = 0; i < reported_count; ++i)
            if (reported[i] == texture) seen = true;
        if (!seen && reported_count < 32) {
            reported[reported_count++] = texture;
            char message[192];
            snprintf(message, sizeof(message),
                     "invalid texture %p data=%p size=%ux%u tile=%ux%u format=%u",
                     (const void *)texture, texture->data,
                     (unsigned)texture->w, (unsigned)texture->h,
                     (unsigned)texture->tilew, (unsigned)texture->tileh,
                     (unsigned)texture->format);
            wcc_log_render_diagnostic(2, message);
        }
        return;
    }
    if (scaleX <= 0.0f || scaleY <= 0.0f || alpha == 0) {
        wcc_log_render_diagnostic(1, "texture draw skipped because scale or alpha is zero");
        return;
    }
    bool seen = false;
    for (unsigned i = 0; i < reported_count; ++i)
        if (reported[i] == texture) seen = true;
    if (!seen) {
        /*
         * PNG/texture decoders write these buffers on the CPU. GX samples them
         * through the data cache, so publish the complete tiled allocation
         * before the first draw. Flushing only w*h can leave the padded tile
         * rows stale (and makes apparently-valid images render blank or partial).
         */
        const u32 pixels = texture->tilew * texture->tileh;
        u32 byte_count = 0;
        switch (texture->format) {
            case GX_TF_RGBA8:
                byte_count = pixels * 4u;
                break;
            case GX_TF_RGB565:
            case GX_TF_RGB5A3:
            case GX_TF_IA8:
            case GX_TF_CI14X2:
                byte_count = pixels * 2u;
                break;
            case GX_TF_I8:
            case GX_TF_IA4:
            case GX_TF_CI8:
                byte_count = pixels;
                break;
            case GX_TF_I4:
            case GX_TF_CI4:
            case GX_TF_CMPR:
                byte_count = (pixels + 1u) / 2u;
                break;
            default:
                wcc_log_render_diagnostic(1, "unknown texture format; cache flush skipped");
                break;
        }
        if (byte_count > 0) {
            DCFlushRange(texture->data, byte_count);
            GX_InvalidateTexAll();
        }
        if (reported_count < 32)
            reported[reported_count++] = texture;
        char message[192];
        snprintf(message, sizeof(message),
                 "texture ready %p size=%ux%u tile=%ux%u format=%u cache=%lu draw=%.1f,%.1f scale=%.2f,%.2f",
                 (const void *)texture, (unsigned)texture->w, (unsigned)texture->h,
                 (unsigned)texture->tilew, (unsigned)texture->tileh,
                 (unsigned)texture->format, (unsigned long)byte_count,
                 x, y, scaleX, scaleY);
        wcc_log_render_diagnostic(0, message);
    }

    /* GRRLIB's 2D renderer supplies the projection/model-view state required
       by the HOME artwork and pointer. */
    GRRLIB_DrawImg(x, y, texture, 0.0f, scaleX, scaleY,
                   RGBA(255, 255, 255, alpha));
}

extern "C" void wcc_gui_draw_rect(float x, float y, float width, float height,
                                  u32 rgba, int filled)
{
    GRRLIB_Rectangle(x, y, width, height, rgba, filled != 0);
}

extern "C" void wcc_gui_draw_circle(float x, float y, float radius, u32 rgba)
{
    GRRLIB_Circle(x, y, radius, rgba, true);
}

extern "C" void wcc_gui_draw_text(int x, int y, unsigned size, u32 rgba,
                                  const char *value)
{
    if (!value || !value[0] || size == 0)
        return;

    /* Avoid allocating/freeing a wide string for every label on every frame.
     * GRRLIB's system-font path is already initialized by GRRLIB_Init(). */
    GRRLIB_PrintfSystemFont(x, y, value, size, rgba);
}

void Menu_DrawRectangle(float x, float y, float z, float width, float height,
                        GXColor *color, bool gradient, bool filled)
{
    (void)z;
    (void)gradient;
    if (!color)
        return;
    const u32 rgba = ((u32)color->r << 24) | ((u32)color->g << 16) |
                     ((u32)color->b << 8) | (u32)color->a;
    wcc_gui_draw_rect(x, y, width, height, rgba, filled ? 1 : 0);
}

class WccScreenElement : public GuiElement
{
public:
    WccScreenElement()
    {
        SetPosition(0, 0);
        SetSize(640, 480);
        SetSelectable(false);
        SetClickable(false);
    }

    void Draw()
    {
        if (!IsVisible())
            return;
        /* GRRLIB starts with a black framebuffer. Establish the light WCC
         * canvas every frame so dark body text is readable on every screen. */
        wcc_gui_draw_rect(0, 0, 640, 480, RGBA(255, 255, 255, 255), 1);
        wcc_draw_header_background();
        wcc_draw_screen_content();
        wcc_draw_home_menu_overlay();
        wcc_draw_home_menu_button(0);
        wcc_draw_home_menu_button(1);
        wcc_draw_home_menu_button(2);
        wcc_draw_home_menu_foreground();
        UpdateEffects();
    }
};

class WccKeyboardElement : public GuiElement
{
public:
    WccKeyboardElement()
        : active(false), result(0), selectedRow(0), selectedColumn(0), shifted(false)
    {
        value[0] = 0;
        SetPosition(0, 0);
        SetSize(640, 480);
        SetVisible(false);
        SetSelectable(false);
        SetClickable(false);
    }

    void Open(const char *initial)
    {
        wcc_copy_text(value, sizeof(value), initial);
        result = 0;
        selectedRow = 0;
        selectedColumn = 0;
        shifted = false;
        active = true;
        SetVisible(true);
    }

    bool IsActive() const { return active; }

    int Poll(char *out, unsigned outSize)
    {
        if (!active || result == 0)
            return 0;
        const int completed = result;
        if (completed > 0 && out && outSize > 0)
            wcc_copy_text(out, outSize, value);
        active = false;
        result = 0;
        SetVisible(false);
        return completed;
    }

    void Update(GuiTrigger *trigger) override
    {
        if (!active || result != 0 || !trigger)
            return;

        const u32 wpadDown = trigger->wpad.btns_d;
        const u16 padDown = trigger->pad.btns_d;
        const bool pointerValid = trigger->wpad.ir.valid != 0;
        bool pointerHit = false;
        bool moved = false;
        int pointerRow = -1;
        int pointerColumn = -1;

        if (pointerValid &&
            FindKey((int)trigger->wpad.ir.x, (int)trigger->wpad.ir.y,
                    pointerRow, pointerColumn)) {
            pointerHit = true;
            selectedRow = pointerRow;
            selectedColumn = pointerColumn;
        }

        if ((wpadDown & WPAD_BUTTON_LEFT) || (padDown & PAD_BUTTON_LEFT)) {
            if (selectedColumn > 0) --selectedColumn;
            moved = true;
        }
        if ((wpadDown & WPAD_BUTTON_RIGHT) || (padDown & PAD_BUTTON_RIGHT)) {
            if (selectedColumn < RowLength(selectedRow) - 1) ++selectedColumn;
            moved = true;
        }
        if ((wpadDown & WPAD_BUTTON_UP) || (padDown & PAD_BUTTON_UP)) {
            if (selectedRow > 0) --selectedRow;
            ClampColumn();
            moved = true;
        }
        if ((wpadDown & WPAD_BUTTON_DOWN) || (padDown & PAD_BUTTON_DOWN)) {
            if (selectedRow < 4) ++selectedRow;
            ClampColumn();
            moved = true;
        }

        if ((wpadDown & WPAD_BUTTON_B) || (padDown & PAD_BUTTON_B)) {
            result = -1;
            UpdateEffects();
            return;
        }

        if ((wpadDown & WPAD_BUTTON_A) || (padDown & PAD_BUTTON_A)) {
            if (!pointerValid || pointerHit || moved)
                ActivateSelected();
        }
        UpdateEffects();
    }

    void Draw() override
    {
        if (!active || !IsVisible())
            return;

        wcc_gui_draw_rect(8, 48, 624, 384, 0x163b55f0u, 1);
        wcc_gui_draw_rect(12, 52, 616, 376, 0xe8f5ffffu, 1);
        wcc_gui_draw_text(28, 62, 20, 0x164c78ffu, "Choose output path");
        wcc_gui_draw_rect(24, 94, 592, 42, 0xb8d9eaffu, 1);
        wcc_gui_draw_rect(27, 97, 586, 36, 0xffffffffu, 1);

        char display[96];
        const size_t length = strlen(value);
        if (length >= sizeof(display))
            snprintf(display, sizeof(display), "...%s",
                     value + length - sizeof(display) + 4);
        else
            snprintf(display, sizeof(display), "%s", value);
        wcc_gui_draw_text(34, 108, 13, 0x174f79ffu, display);
        if (!value[0]) {
            wcc_gui_draw_text(28, 139, 9, 0x52748affu,
                              "Use sd:/ or usb1:/ and finish the filename with .wad");
        } else if (wcc_validate_output_wad_path(value)) {
            wcc_gui_draw_text(28, 139, 9, 0x23845bffu,
                              "Path format looks valid.");
        } else {
            wcc_gui_draw_text(28, 139, 9, 0xb04444ffu,
                              "Expected sd:/... or usb1:/... ending in .wad.");
        }

        static const char *const rows[] = {
            "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm./:"
        };
        static const int starts[] = {28, 42, 28, 28};
        static const int widths[] = {54, 54, 54, 54};
        static const int yPositions[] = {153, 198, 243, 288};

        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < RowLength(row); ++column) {
                const int x = starts[row] + column * widths[row];
                char keyLabel[2] = { rows[row][column], 0 };
                if (shifted && row > 0 && keyLabel[0] >= 'a' &&
                    keyLabel[0] <= 'z')
                    keyLabel[0] = (char)(keyLabel[0] - 'a' + 'A');
                else if (shifted && row == 2 && keyLabel[0] == '-')
                    keyLabel[0] = '_';
                DrawKey(x, yPositions[row], widths[row] - 5, 37,
                        keyLabel, row == selectedRow &&
                        column == selectedColumn);
            }
        }

        static const char *const actions[] = {
            "SHIFT", "BACK", "SPACE", "CLEAR", "CANCEL", "OK"
        };
        static const int actionX[] = {18, 112, 206, 350, 440, 530};
        static const int actionW[] = {90, 90, 138, 86, 86, 90};
        for (int column = 0; column < 6; ++column) {
            const char *label = actions[column];
            if (column == 0 && shifted)
                label = "SHIFT ON";
            if (column == 5 && !wcc_validate_output_wad_path(value))
                label = "FIX PATH";
            DrawKey(actionX[column], 338, actionW[column], 42,
                    label, selectedRow == 4 && selectedColumn == column);
        }

        wcc_gui_draw_text(28, 398, 10, 0x52748affu,
                          "A Select   B Cancel   D-Pad Navigate   SHIFT for capitals");
        UpdateEffects();
    }

private:
    bool active;
    int result;
    int selectedRow;
    int selectedColumn;
    bool shifted;
    char value[512];

    static int RowLength(int row)
    {
        static const int lengths[] = {10, 10, 10, 10, 6};
        return row >= 0 && row < 5 ? lengths[row] : 1;
    }

    void ClampColumn()
    {
        if (selectedRow < 0) selectedRow = 0;
        if (selectedRow > 4) selectedRow = 4;
        const int maximum = RowLength(selectedRow) - 1;
        if (selectedColumn < 0) selectedColumn = 0;
        if (selectedColumn > maximum) selectedColumn = maximum;
    }

    static void DrawKey(int x, int y, int width, int height,
                        const char *label, bool selected)
    {
        const u32 border = selected ? 0x168bcfffu : 0x9abed2ffu;
        const u32 fill = selected ? 0xc6eaffffu : 0xf7fbffffu;
        wcc_gui_draw_rect(x, y, width, height, border, 1);
        wcc_gui_draw_rect(x + 2, y + 2, width - 4, height - 4, fill, 1);
        const size_t labelLength = strlen(label);
        const unsigned fontSize = labelLength > 5 ? 9u : 14u;
        const int textX = x + (width - (int)(labelLength * fontSize * 3 / 5)) / 2;
        wcc_gui_draw_text(textX, y + (height - (int)fontSize) / 2,
                          fontSize, 0x17415fffu, label);
    }

    bool FindKey(int x, int y, int &row, int &column) const
    {
        static const int starts[] = {28, 42, 28, 28};
        static const int widths[] = {54, 54, 54, 54};
        static const int yPositions[] = {153, 198, 243, 288};
        for (int r = 0; r < 4; ++r) {
            if (y < yPositions[r] || y >= yPositions[r] + 37)
                continue;
            const int c = (x - starts[r]) / widths[r];
            if (x >= starts[r] && c >= 0 && c < RowLength(r) &&
                x < starts[r] + c * widths[r] + widths[r] - 5) {
                row = r;
                column = c;
                return true;
            }
        }
        if (y >= 338 && y < 380) {
            static const int actionX[] = {18, 112, 206, 350, 440, 530};
            static const int actionW[] = {90, 90, 138, 86, 86, 90};
            for (int c = 0; c < 6; ++c) {
                if (x >= actionX[c] && x < actionX[c] + actionW[c]) {
                    row = 4;
                    column = c;
                    return true;
                }
            }
        }
        return false;
    }

    void ActivateSelected()
    {
        static const char *const rows[] = {
            "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm./:"
        };
        if (selectedRow < 4) {
            char ch = rows[selectedRow][selectedColumn];
            if (shifted && ch >= 'a' && ch <= 'z')
                ch = (char)(ch - 'a' + 'A');
            else if (shifted && selectedRow == 2 && ch == '-')
                ch = '_';
            const size_t length = strlen(value);
            if (length + 1 < sizeof(value)) {
                value[length] = ch;
                value[length + 1] = 0;
            }
            return;
        }

        switch (selectedColumn) {
        case 0:
            shifted = !shifted;
            break;
        case 1: {
            const size_t length = strlen(value);
            if (length > 0)
                value[length - 1] = 0;
            break;
        }
        case 2: {
            const size_t length = strlen(value);
            if (length + 1 < sizeof(value)) {
                value[length] = ' ';
                value[length + 1] = 0;
            }
            break;
        }
        case 3:
            value[0] = 0;
            break;
        case 4:
            result = -1;
            break;
        case 5:
            /* Do not close the keyboard with a malformed destination. */
            if (wcc_validate_output_wad_path(value))
                result = 1;
            else {
                result = 0;
                selectedRow = 4;
                selectedColumn = 5;
            }
            break;
        default:
            break;
        }
    }
};

static WccScreenElement *wccScreen = 0;
static WccKeyboardElement *wccKeyboard = 0;

extern "C" void wcc_gui_init(void)
{
    if (wccRootFrame)
        return;

    GuiFrame *frame = new (std::nothrow) GuiFrame(640, 480);
    WccScreenElement *screen = new (std::nothrow) WccScreenElement();
    WccKeyboardElement *keyboard = new (std::nothrow) WccKeyboardElement();
    if (!frame || !screen || !keyboard) {
        delete keyboard;
        delete screen;
        delete frame;
        return;
    }

    frame->Append(screen);
    frame->Append(keyboard);
    wccRootFrame = frame;
    wccScreen = screen;
    wccKeyboard = keyboard;
}

extern "C" void wcc_gui_update(void)
{
    if (!wccRootFrame)
        return;
    ++frameCount;
    WPADData *remote = WPAD_Data(0);
    memset(&wccInputTrigger.wpad, 0, sizeof(wccInputTrigger.wpad));
    memset(&wccInputTrigger.pad, 0, sizeof(wccInputTrigger.pad));
    if (remote)
        wccInputTrigger.wpad = *remote;
    wccInputTrigger.wpad.btns_d = WPAD_ButtonsDown(0);
    wccInputTrigger.pad.btns_d = PAD_ButtonsDown(0);
    wccInputTrigger.chan = 0;
    wccRootFrame->Update(&wccInputTrigger);
}

extern "C" void wcc_gui_draw(void)
{
    if (wccRootFrame) {
        wccRootFrame->Draw();
        return;
    }

    /* Keep the application usable if allocating the GUI frame failed. */
    wcc_gui_draw_rect(0, 0, 640, 480, RGBA(255, 255, 255, 255), 1);
    wcc_draw_header_background();
    wcc_draw_screen_content();
    wcc_draw_home_menu_overlay();
    wcc_draw_home_menu_button(0);
    wcc_draw_home_menu_button(1);
    wcc_draw_home_menu_button(2);
    wcc_draw_home_menu_foreground();
}

extern "C" void wcc_gui_shutdown(void)
{
    if (wccRootFrame)
        wccRootFrame->RemoveAll();
    delete wccKeyboard;
    delete wccScreen;
    delete wccRootFrame;
    wccKeyboard = 0;
    wccScreen = 0;
    wccRootFrame = 0;
}

extern "C" void wcc_gui_keyboard_open(const char *initial)
{
    if (!wccRootFrame)
        wcc_gui_init();
    if (wccKeyboard)
        wccKeyboard->Open(initial);
}

extern "C" int wcc_gui_keyboard_active(void)
{
    return wccKeyboard && wccKeyboard->IsActive() ? 1 : 0;
}

extern "C" int wcc_gui_keyboard_poll(char *out, unsigned size)
{
    return wccKeyboard ? wccKeyboard->Poll(out, size) : 0;
}
