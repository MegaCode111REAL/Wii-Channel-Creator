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
#include <math.h>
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
}

/* WiiXplorer framework globals supplied by this standalone WCC host. */
u32 frameCount = 0;
int screenwidth = 640;
int screenheight = 480;
Mtx GXmodelView2D;

static GuiFrame *wccRootFrame = 0;
static GuiText *wccTransientTextRenderer = 0;
static GuiTrigger wccInputTrigger;

struct WccGuiState {
    int activeTab;
    int itemCount;
    int scrollOffset;
    int homeMenuOpen;
    int homeMenuSelection;
    int creationMode;
    int contentPanel;
    int browserVisible;
    char device[32];
    char path[512];
    char footerStatus[192];
    char footerHelp[192];
    char rows[9][256];
    int rowKind[9];
    int rowSelected[9];
    int rowVisible[9];
    GRRLIB_texImg *preview;
};

static WccGuiState wccState = {};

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
    if (!image || texWidth <= 0 || texHeight <= 0 ||
        x2 <= x1 || y2 <= y1 || scaleX <= 0 || scaleY <= 0)
        return;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > texWidth) x2 = texWidth;
    if (y2 > texHeight) y2 = texHeight;
    if (x2 <= x1 || y2 <= y1)
        return;

    if (format == GX_TF_RGBA8)
        DCFlushRange((void *)image, (u32)texWidth * (u32)texHeight * 4u);
    GX_InvalidateTexAll();
    GXTexObj tex;
    GX_InitTexObj(&tex, (void *)image, texWidth, texHeight,
                  format, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_LoadTexObj(&tex, GX_TEXMAP0);
    GX_SetNumChans(1);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

    const float cropW = (float)(x2 - x1);
    const float cropH = (float)(y2 - y1);
    const float drawW = cropW * scaleX;
    const float drawH = cropH * scaleY;
    const float centerX = x + drawW * 0.5f;
    const float centerY = y + drawH * 0.5f;
    const float radians = angle * 0.017453292519943295f;
    const float cs = cosf(radians);
    const float sn = sinf(radians);
    const float u0 = (float)x1 / (float)texWidth;
    const float u1 = (float)x2 / (float)texWidth;
    const float v0 = (float)y1 / (float)texHeight;
    const float v1 = (float)y2 / (float)texHeight;
    const float px[4] = {-drawW * 0.5f, drawW * 0.5f, drawW * 0.5f, -drawW * 0.5f};
    const float py[4] = {-drawH * 0.5f, -drawH * 0.5f, drawH * 0.5f, drawH * 0.5f};
    const float tu[4] = {u0, u1, u1, u0};
    const float tv[4] = {v0, v0, v1, v1};

    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    for (int i = 0; i < 4; ++i) {
        const float rx = px[i] * cs - py[i] * sn;
        const float ry = px[i] * sn + py[i] * cs;
        GX_Position3f32(centerX + rx, centerY + ry, z);
        GX_Color4u8(255, 255, 255, alpha);
        GX_TexCoord2f32(tu[i], tv[i]);
    }
    GX_End();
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

extern "C" void wcc_gui_draw_texture(GRRLIB_texImg *texture, f32 x, f32 y,
                                     f32 scaleX, f32 scaleY, u8 alpha)
{
    if (!texture || !texture->data || !texture->tilew || !texture->tileh)
        return;
    Menu_DrawImgCut((const u8 *)texture->data, texture->tilew, texture->tileh,
                    GX_TF_RGBA8, x, y, 0, 0, scaleX, scaleY, alpha,
                    0, texture->w, 0, texture->h);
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
    GXColor color = (GXColor){
        (u8)((rgba >> 24) & 0xff),
        (u8)((rgba >> 16) & 0xff),
        (u8)((rgba >> 8) & 0xff),
        (u8)(rgba & 0xff)
    };
    if (!wccTransientTextRenderer)
        wccTransientTextRenderer = new GuiText("", (int)size, color);
    if (!wccTransientTextRenderer)
        return;
    wccTransientTextRenderer->SetPosition(x, y);
    wccTransientTextRenderer->SetFontSize((int)size);
    wccTransientTextRenderer->SetColor(color);
    wccTransientTextRenderer->SetText(value ? value : "");
    wccTransientTextRenderer->Draw();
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
        : active(false), result(0), selectedRow(0), selectedColumn(0)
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

    void Update(GuiTrigger *trigger)
    {
        if (!active || !trigger)
            return;

        const bool pointerValid = trigger->wpad.ir.valid != 0;
        if (pointerValid) {
            int row = -1;
            int column = -1;
            if (FindKey((int)trigger->wpad.ir.x, (int)trigger->wpad.ir.y,
                        row, column)) {
                selectedRow = row;
                selectedColumn = column;
                if (trigger->wpad.btns_d & WPAD_BUTTON_A)
                    ActivateSelected();
            }
        } else {
            if (trigger->wpad.btns_d & WPAD_BUTTON_LEFT) {
                if (selectedColumn > 0) --selectedColumn;
            }
            if (trigger->wpad.btns_d & WPAD_BUTTON_RIGHT) {
                if (selectedColumn < RowLength(selectedRow) - 1) ++selectedColumn;
            }
            if (trigger->wpad.btns_d & WPAD_BUTTON_UP) {
                if (selectedRow > 0) --selectedRow;
                ClampColumn();
            }
            if (trigger->wpad.btns_d & WPAD_BUTTON_DOWN) {
                if (selectedRow < 4) ++selectedRow;
                ClampColumn();
            }
            if (trigger->wpad.btns_d & WPAD_BUTTON_A)
                ActivateSelected();
        }

        if (trigger->wpad.btns_d & WPAD_BUTTON_B)
            result = -1;
        UpdateEffects();
    }

    void Draw()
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
            snprintf(display, sizeof(display), "...%s", value + length - sizeof(display) + 4);
        else
            snprintf(display, sizeof(display), "%s", value);
        wcc_gui_draw_text(34, 108, 13, 0x174f79ffu, display);

        static const char *const rows[] = {
            "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"
        };
        static const int starts[] = {28, 42, 66, 112};
        static const int widths[] = {54, 54, 56, 59};
        static const int yPositions[] = {151, 198, 245, 292};

        for (int row = 0; row < 4; ++row) {
            const int count = RowLength(row);
            for (int column = 0; column < count; ++column) {
                const int x = starts[row] + column * widths[row];
                char keyLabel[2] = { rows[row][column], 0 };
                DrawKey(x, yPositions[row], widths[row] - 5, 38,
                        keyLabel, row == selectedRow &&
                        column == selectedColumn);
            }
        }

        static const char *const actions[] = {
            "BACKSPACE", "SPACE", "CLEAR", "CANCEL", "OK"
        };
        static const int actionX[] = {24, 142, 338, 432, 524};
        static const int actionW[] = {112, 188, 88, 86, 88};
        for (int column = 0; column < 5; ++column)
            DrawKey(actionX[column], 345, actionW[column], 42,
                    actions[column], selectedRow == 4 &&
                    selectedColumn == column);

        wcc_gui_draw_text(28, 402, 10, 0x52748affu,
                          "A Select   B Cancel   D-Pad Navigate");
        UpdateEffects();
    }

private:
    bool active;
    int result;
    int selectedRow;
    int selectedColumn;
    char value[512];

    static int RowLength(int row)
    {
        static const int lengths[] = {10, 10, 9, 7, 5};
        return row >= 0 && row < 5 ? lengths[row] : 1;
    }

    void ClampColumn()
    {
        const int maximum = RowLength(selectedRow) - 1;
        if (selectedColumn > maximum)
            selectedColumn = maximum;
    }

    static void DrawKey(int x, int y, int width, int height,
                        const char *label, bool selected)
    {
        const u32 border = selected ? 0x168bcfff : 0x9abed2ff;
        const u32 fill = selected ? 0xc6eaffff : 0xf7fbffff;
        wcc_gui_draw_rect(x, y, width, height, border, 1);
        wcc_gui_draw_rect(x + 2, y + 2, width - 4, height - 4, fill, 1);
        const unsigned fontSize = strlen(label) > 6 ? 10u : 16u;
        const int textX = x + (width - (int)(strlen(label) * fontSize * 3 / 5)) / 2;
        wcc_gui_draw_text(textX, y + (height - (int)fontSize) / 2,
                          fontSize, 0x17415fff, label);
    }

    bool FindKey(int x, int y, int &row, int &column) const
    {
        static const int starts[] = {28, 42, 66, 112};
        static const int widths[] = {54, 54, 56, 59};
        static const int yPositions[] = {151, 198, 245, 292};
        for (int r = 0; r < 4; ++r) {
            if (y < yPositions[r] || y >= yPositions[r] + 38)
                continue;
            const int c = (x - starts[r]) / widths[r];
            if (x >= starts[r] && c >= 0 && c < RowLength(r) &&
                x < starts[r] + c * widths[r] + widths[r] - 5) {
                row = r;
                column = c;
                return true;
            }
        }
        if (y >= 345 && y < 387) {
            static const int actionX[] = {24, 142, 338, 432, 524};
            static const int actionW[] = {112, 188, 88, 86, 88};
            for (int c = 0; c < 5; ++c) {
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
            "1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"
        };
        if (selectedRow < 4) {
            const size_t length = strlen(value);
            if (length + 1 < sizeof(value)) {
                value[length] = rows[selectedRow][selectedColumn];
                value[length + 1] = 0;
            }
            return;
        }

        switch (selectedColumn) {
        case 0: {
            const size_t length = strlen(value);
            if (length > 0)
                value[length - 1] = 0;
            break;
        }
        case 1: {
            const size_t length = strlen(value);
            if (length + 1 < sizeof(value)) {
                value[length] = ' ';
                value[length + 1] = 0;
            }
            break;
        }
        case 2:
            value[0] = 0;
            break;
        case 3:
            result = -1;
            break;
        case 4:
            result = 1;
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
    wccRootFrame = new GuiFrame(640, 480);
    if (!wccRootFrame)
        return;
    wccScreen = new WccScreenElement();
    wccKeyboard = new WccKeyboardElement();
    if (wccScreen)
        wccRootFrame->Append(wccScreen);
    if (wccKeyboard)
        wccRootFrame->Append(wccKeyboard);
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
    if (wccRootFrame)
        wccRootFrame->Draw();
}

extern "C" void wcc_gui_shutdown(void)
{
    if (wccRootFrame) {
        delete wccRootFrame;
        wccRootFrame = 0;
    }
    wccScreen = 0;
    wccKeyboard = 0;
    delete wccTransientTextRenderer;
    wccTransientTextRenderer = 0;
}

extern "C" void wcc_gui_set_active_tab(int tab)
{
    wccState.activeTab = tab;
}

extern "C" void wcc_gui_set_footer(const char *status, const char *help)
{
    wcc_copy_text(wccState.footerStatus, sizeof(wccState.footerStatus), status);
    wcc_copy_text(wccState.footerHelp, sizeof(wccState.footerHelp), help);
}

extern "C" void wcc_gui_set_browser_row(int slot, const char *label,
                                         int kind, int selected, int visible)
{
    if (slot < 0 || slot >= 9)
        return;
    wcc_copy_text(wccState.rows[slot], sizeof(wccState.rows[slot]), label);
    wccState.rowKind[slot] = kind;
    wccState.rowSelected[slot] = selected;
    wccState.rowVisible[slot] = visible;
}

extern "C" void wcc_gui_set_scrollbar(int count, int offset)
{
    wccState.itemCount = count;
    wccState.scrollOffset = offset;
}

extern "C" void wcc_gui_set_browser_screen(int visible, const char *device,
                                            const char *path)
{
    wccState.browserVisible = visible;
    wcc_copy_text(wccState.device, sizeof(wccState.device), device);
    wcc_copy_text(wccState.path, sizeof(wccState.path), path);
}

extern "C" void wcc_gui_set_preview_texture(void *texture)
{
    wccState.preview = (GRRLIB_texImg *)texture;
}

extern "C" void wcc_gui_set_home_menu_state(int open, int selection)
{
    wccState.homeMenuOpen = open;
    wccState.homeMenuSelection = selection;
}

extern "C" void wcc_gui_set_creation_mode(int visible)
{
    wccState.creationMode = visible;
}

extern "C" void wcc_gui_set_content_panel(int mode)
{
    wccState.contentPanel = mode;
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
