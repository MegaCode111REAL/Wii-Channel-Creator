/*
 * Wii Channel Creator - WiiXplorer GUI framework host.
 * The WCC root frame owns the WiiXplorer element tree and runs its update /
 * draw lifecycle. Screen-specific widgets are attached to this frame.
 */
#include <grrlib.h>
#include "GUI/gui_frame.h"
#include "GUI/gui_button.h"
#include "GUI/gui_text.h"
#include "GUI/gui_image.h"
#include "GUI/VideoOperations/video.h"

class WccPathKeyboard;

static GuiFrame *wccRootFrame = 0;
static GuiElement *wccScreenElement = 0;
static GuiElement *wccBaseBackground = 0;
static GuiElement *wccHeaderBackground = 0;
static GuiElement *wccHomeMenuLayer = 0;
static GuiElement *wccHomeMenuForeground = 0;
static GuiElement *wccHomeButtons[3] = { 0, 0, 0 };
static GuiElement *wccCreateButton = 0;
static GuiElement *wccSwitchConsoleButton = 0;
static GuiElement *wccBrowseButton = 0;
static GuiElement *wccAboutButton = 0;
static GuiTrigger wccInputTrigger;
static GuiElement *wccTitleLabel = 0;
static GuiElement *wccSubtitleLabel = 0;
static GuiElement *wccStatusLabel = 0;
static GuiElement *wccHelpLabel = 0;
static GuiElement *wccFooterPanel = 0;
static GuiText *wccTransientTextRenderer = 0;
static GuiElement *wccPreviewImage = 0;
static GuiElement *wccBrowserRows[9] = { 0 };
static GuiElement *wccScrollBar = 0;
static GuiElement *wccBrowserPanel = 0;
static GuiElement *wccContentPanel = 0;
static WccPathKeyboard *wccPathKeyboard = 0;

extern "C" void wcc_draw_screen_content(void);
extern "C" void wcc_draw_home_menu_overlay(void);
extern "C" void wcc_draw_home_menu_button(int index);
extern "C" void wcc_draw_home_menu_foreground(void);
extern "C" void wcc_gui_draw_text(int x, int y, unsigned size, u32 color, const char *text);
extern "C" void wcc_draw_panel(int x, int y, int width, int height);
extern "C" void wcc_draw_header_background(void);



/*
 * WCC's path-entry port of WiiXplorer's GuiKeyboard layout.
 * It uses the imported WiiXplorer GuiFrame/GuiButton/GuiText widgets and
 * the same four-row QWERTY arrangement, shift, backspace and space actions.
 */
class WccKeyboardKeyImage : public GuiImage {
    u32 fill;
public:
    WccKeyboardKeyImage(int w, int h, u32 color) : fill(color) {
        SetSize(w, h);
    }
    void Draw() {
        if (!IsVisible()) return;
        const int x = GetLeft(), y = GetTop();
        GRRLIB_Rectangle(x, y + 1, GetWidth(), GetHeight(),
                         RGBA(135, 184, 211, 255), 1);
        GRRLIB_Rectangle(x + 1, y, GetWidth() - 2, GetHeight() - 1,
                         fill, 1);
        UpdateEffects();
    }
};

class WccPathKeyboard : public GuiFrame, public sigslot::has_slots<> {
    struct Key {
        GuiButton *button;
        GuiText *label;
        WccKeyboardKeyImage *normal;
        WccKeyboardKeyImage *over;
        char value;
        int action;
    };
    Key keys[64];
    int keyCount;
    GuiTrigger *trigger;
    GuiText *heading;
    GuiText *pathText;
    char value[512];
    int result;
    bool shifted;

    void addKey(int x, int y, int w, int h, const char *caption,
                char character, int action) {
        if (keyCount >= 64) return;
        Key &key = keys[keyCount++];
        key.normal = new WccKeyboardKeyImage(w, h, RGBA(247, 253, 255, 255));
        key.over = new WccKeyboardKeyImage(w, h, RGBA(205, 235, 250, 255));
        key.label = new GuiText(caption, 14, (GXColor){0, 75, 125, 255});
        key.label->SetAlignment(ALIGN_CENTERED);
        key.button = new GuiButton(w, h);
        key.button->SetPosition(x, y);
        key.button->SetImage(key.normal);
        key.button->SetImageOver(key.over);
        key.button->SetLabel(key.label);
        key.button->SetTrigger(trigger);
        key.button->Clicked.connect(this, &WccPathKeyboard::onKey);
        key.value = character;
        key.action = action;
        Append(key.button);
    }
    void refresh() {
        char visible[128];
        size_t n = strlen(value);
        if (n > 76) {
            snprintf(visible, sizeof(visible), "...%s", value + n - 73);
        } else {
            snprintf(visible, sizeof(visible), "%s", value);
        }
        pathText->SetText(visible);
    }
    void onKey(GuiButton *sender, int, const POINT &) {
        for (int i = 0; i < keyCount; ++i) {
            if (keys[i].button != sender) continue;
            Key &key = keys[i];
            size_t n = strlen(value);
            if (key.action == 1) { // backspace
                if (n) value[n - 1] = 0;
            } else if (key.action == 2) { // shift
                shifted = !shifted;
            } else if (key.action == 3) { // clear
                value[0] = 0;
            } else if (key.action == 4) { // space
                if (n + 1 < sizeof(value)) { value[n] = ' '; value[n+1] = 0; }
            } else if (key.action == 5) { // accept
                result = 1;
                SetVisible(false);
            } else if (key.action == 6) { // cancel
                result = -1;
                SetVisible(false);
            } else if (key.value && n + 1 < sizeof(value)) {
                char ch = key.value;
                if (shifted && ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
                value[n] = ch;
                value[n+1] = 0;
                if (shifted) shifted = false;
            }
            refresh();
            return;
        }
    }
public:
    WccPathKeyboard() : GuiFrame(620, 365), keyCount(0), trigger(0),
                        heading(0), pathText(0), result(0), shifted(false) {
        memset(keys, 0, sizeof(keys));
        value[0] = 0;
        SetPosition(10, 55);
        trigger = new GuiTrigger();
        trigger->SetSimpleTrigger(-1, WPAD_BUTTON_A, PAD_BUTTON_A);
        heading = new GuiText("Save WAD as", 18, (GXColor){0, 75, 125, 255});
        heading->SetPosition(18, 12);
        Append(heading);
        pathText = new GuiText("", 13, (GXColor){34, 67, 88, 255});
        pathText->SetPosition(18, 42);
        Append(pathText);
        const char *rows[4] = {"1234567890-=", "qwertyuiop[]", "asdfghjkl;'", "zxcvbnm,./"};
        const int starts[4] = {30, 30, 52, 74};
        for (int row = 0; row < 4; ++row) {
            int x = starts[row];
            for (int col = 0; rows[row][col]; ++col) {
                char caption[2] = {rows[row][col], 0};
                addKey(x, 88 + row * 43, 38, 36, caption, rows[row][col], 0);
                x += 41;
            }
        }
        addKey(520, 88, 82, 36, "Backspace", 0, 1);
        addKey(14, 217, 58, 36, "Shift", 0, 2);
        addKey(14, 260, 58, 36, "Clear", 0, 3);
        addKey(80, 260, 350, 36, "Space", 0, 4);
        addKey(438, 260, 82, 36, "Cancel", 0, 6);
        addKey(528, 260, 78, 36, "OK", 0, 5);
        SetVisible(false);
    }
    ~WccPathKeyboard() {
        for (int i = 0; i < keyCount; ++i) {
            delete keys[i].button;
            delete keys[i].label;
            delete keys[i].normal;
            delete keys[i].over;
        }
        delete heading;
        delete pathText;
        delete trigger;
    }
    void open(const char *initial) {
        snprintf(value, sizeof(value), "%s", initial ? initial : "");
        result = 0;
        shifted = false;
        refresh();
        SetVisible(true);
    }
    bool active() { return IsVisible() || result != 0; }
    int poll(char *out, size_t outSize) {
        if (result == 0) return 0;
        int completed = result;
        if (completed > 0 && out && outSize)
            snprintf(out, outSize, "%s", value);
        result = 0;
        return completed;
    }
    void Draw() {
        if (!IsVisible()) return;
        GRRLIB_Rectangle(GetLeft(), GetTop(), GetWidth(), GetHeight(),
                         RGBA(160, 207, 231, 255), 1);
        GRRLIB_Rectangle(GetLeft()+2, GetTop()+2, GetWidth()-4, GetHeight()-4,
                         RGBA(255, 255, 255, 255), 1);
        GuiFrame::Draw();
    }
};

class WccNavigationButton : public GuiButton {
    const char *label;
public:
    WccNavigationButton(int x, int y, int width, const char *text)
        : GuiButton(width, 30), label(text) {
        SetPosition(x, y);
        SetSelectable(true);
        SetClickable(true);
    }
    void SetActive(bool active) {
        SetState(active ? STATE_SELECTED : STATE_DEFAULT);
    }
    void Update(GuiTrigger *trigger) {
        const bool hovered = trigger && trigger->wpad.ir.valid &&
                             IsInside((int)trigger->wpad.ir.x,
                                      (int)trigger->wpad.ir.y);
        SetScale(hovered ? 1.05f : 1.0f);
    }
    void Draw() {
        if (!IsVisible())
            return;
        const bool active = (GetState() == STATE_SELECTED);
        const int x = GetLeft();
        const int y = GetTop();
        const float scale = GetScale();
        const int w = (int)(GetWidth() * scale);
        const int h = (int)(GetHeight() * scale);
        const int left = x - (w - GetWidth()) / 2;
        const int top = y - (h - GetHeight()) / 2;
        const u32 fill = active ? RGBA(0, 119, 184, 255) : RGBA(247, 253, 255, 255);
        const u32 ink = active ? RGBA(255, 255, 255, 255) : RGBA(0, 75, 125, 255);
        GRRLIB_Rectangle(left, top, w, h, RGBA(160, 207, 231, 255), 1);
        GRRLIB_Rectangle(left + 1, top + 1, w - 2, h - 2, fill, 1);
        GRRLIB_PrintfSystemFont(left + 10, top + 8, label, 12, ink);
        UpdateEffects();
    }
};



class WccBrowserRow : public GuiElement {
    char label[256];
    int kind;
    bool selected;
public:
    WccBrowserRow(int slot) : kind(0), selected(false) {
        label[0] = 0;
        SetPosition(27, 158 + slot * 27);
        SetSize(586, 26);
        SetSelectable(false);
        SetClickable(false);
        SetVisible(false);
    }
    void SetData(const char *text, int rowKind, bool isSelected, bool shown) {
        snprintf(label, sizeof(label), "%s", text ? text : "");
        kind = rowKind;
        selected = isSelected;
        SetVisible(shown);
    }
    void Draw() {
        if (!IsVisible())
            return;
        const int x = GetLeft();
        const int y = GetTop();
        if (kind == 4) {
            GRRLIB_PrintfSystemFont(x + 18, y + 6, label, 14,
                                    RGBA(91, 123, 142, 255));
            return;
        }
        if (selected) {
            GRRLIB_Rectangle(x, y, GetWidth(), GetHeight(),
                             RGBA(213, 239, 251, 255), 1);
            GRRLIB_Rectangle(x, y, 4, GetHeight(),
                             RGBA(0, 139, 205, 255), 1);
        }
        if (kind == 0 || kind == 1 || kind == 2) {
            GRRLIB_Rectangle(x + 16, y + 7, 17, 12,
                             RGBA(241, 190, 78, 255), 1);
            GRRLIB_Rectangle(x + 16, y + 5, 9, 4,
                             RGBA(241, 190, 78, 255), 1);
        } else {
            GRRLIB_Rectangle(x + 18, y + 5, 13, 17,
                             RGBA(232, 247, 253, 255), 1);
            GRRLIB_Rectangle(x + 18, y + 5, 13, 17,
                             RGBA(160, 207, 231, 255), 0);
        }
        GRRLIB_PrintfSystemFont(x + 43, y + 6, label, 13,
                                RGBA(34, 67, 88, 255));
        if (kind == 2)
            GRRLIB_PrintfSystemFont(x + 465, y + 7, "PROJECT", 10,
                                    RGBA(43, 139, 102, 255));
        else if (kind == 1)
            GRRLIB_PrintfSystemFont(x + 473, y + 7, "APP", 10,
                                    RGBA(0, 139, 205, 255));
        UpdateEffects();
    }
};





class WccContentPanel : public GuiElement {
    int mode;
public:
    WccContentPanel() : mode(0) {
        SetVisible(false);
    }
    void SetMode(int nextMode) {
        mode = nextMode;
        if (mode == 1) {
            SetPosition(22, 91);
            SetSize(596, 324);
            SetVisible(true);
        } else if (mode == 2) {
            SetPosition(22, 94);
            SetSize(596, 300);
            SetVisible(true);
        } else if (mode == 3) {
            SetPosition(22, 91);
            SetSize(596, 324);
            SetVisible(true);
        } else {
            SetVisible(false);
        }
    }
    void Draw() {
        if (!IsVisible())
            return;
        if (mode == 3) {
            GRRLIB_Rectangle(GetLeft(), GetTop(), GetWidth(), GetHeight(),
                             RGBA(255, 255, 255, 255), 1);
            GRRLIB_Rectangle(GetLeft(), GetTop(), GetWidth(), GetHeight(),
                             RGBA(160, 207, 231, 255), 0);
        } else {
            wcc_draw_panel(GetLeft(), GetTop(), GetWidth(), GetHeight());
        }
        UpdateEffects();
    }
};

class WccBrowserPanel : public GuiElement {
    char device[32];
    char path[512];
public:
    WccBrowserPanel() {
        device[0] = path[0] = 0;
        SetPosition(22, 91);
        SetSize(596, 324);
        SetVisible(false);
    }
    void SetData(bool visible, const char *deviceName, const char *currentPath) {
        snprintf(device, sizeof(device), "%s", deviceName ? deviceName : "");
        snprintf(path, sizeof(path), "%s", currentPath ? currentPath : "");
        SetVisible(visible);
    }
    void Draw() {
        if (!IsVisible())
            return;
        GRRLIB_Rectangle(22, 91, 596, 48, RGBA(255, 255, 255, 255), 1);
        GRRLIB_Rectangle(22, 91, 596, 48, RGBA(160, 207, 231, 255), 0);
        wcc_gui_draw_text(36, 101, 13, RGBA(0, 75, 125, 255), device);
        wcc_gui_draw_text(36, 119, 11, RGBA(91, 123, 142, 255), path);
        wcc_gui_draw_text(470, 106, 12, RGBA(0, 139, 205, 255), "A  OPEN");
        wcc_gui_draw_text(548, 106, 12, RGBA(0, 139, 205, 255), "B  BACK");
        GRRLIB_Rectangle(22, 149, 596, 266, RGBA(160, 207, 231, 255), 1);
        GRRLIB_Rectangle(24, 151, 592, 262, RGBA(255, 255, 255, 255), 1);
        UpdateEffects();
    }
};

class WccBrowserScrollBar : public GuiElement {
    int count;
    int offset;
public:
    WccBrowserScrollBar() : count(0), offset(0) {
        SetPosition(609, 158);
        SetSize(5, 235);
        SetVisible(false);
    }
    void SetData(int itemCount, int scrollOffset) {
        count = itemCount;
        offset = scrollOffset;
        SetVisible(count > 9);
    }
    void Draw() {
        if (!IsVisible())
            return;
        const int barHeight = 235 * 9 / count;
        const int barY = 158 + (235 - barHeight) * offset / (count - 9);
        GRRLIB_Rectangle(610, 158, 3, 235, RGBA(232, 247, 253, 255), 1);
        GRRLIB_Rectangle(609, barY, 5, barHeight, RGBA(0, 139, 205, 255), 1);
        UpdateEffects();
    }
};

class WccPreviewImage : public GuiImage {
    GRRLIB_texImg *texture;
public:
    WccPreviewImage() : texture(0) {
        SetPosition(60, 150);
        SetSize(520, 265);
        SetVisible(false);
    }
    void SetTexture(GRRLIB_texImg *image) {
        texture = image;
        SetVisible(texture != 0);
    }
    void Draw() {
        if (!IsVisible() || !texture || texture->w == 0 || texture->h == 0)
            return;
        const f32 sx = (f32)GetWidth() / (f32)texture->w;
        const f32 sy = (f32)GetHeight() / (f32)texture->h;
        const f32 scale = sx < sy ? sx : sy;
        const f32 drawWidth = (f32)texture->w * scale;
        const f32 drawHeight = (f32)texture->h * scale;
        GRRLIB_DrawImg(GetLeft() + (GetWidth() - drawWidth) / 2.0f,
                       GetTop() + (GetHeight() - drawHeight) / 2.0f,
                       texture, 0, scale, scale, RGBA(255, 255, 255, 255));
        UpdateEffects();
    }
};


class WccFooterPanel : public GuiElement {
public:
    WccFooterPanel() {
        SetPosition(0, 430);
        SetSize(640, 50);
    }
    void Draw() {
        if (!IsVisible())
            return;
        GRRLIB_Rectangle(0, 430, 640, 50, RGBA(255, 255, 255, 255), 1);
        GRRLIB_Rectangle(0, 430, 640, 2, RGBA(160, 207, 231, 255), 1);
        UpdateEffects();
    }
};

class WccTextElement : public GuiText {
    char text[256];
    u32 color;
    unsigned fontSize;
public:
    WccTextElement(int x, int y, unsigned size, u32 ink, const char *initial)
        : GuiText(initial, (int)size, (GXColor){255, 255, 255, 255}),
          color(ink), fontSize(size) {
        SetPosition(x, y);
        SetSize(600, (int)size + 4);
        SetSelectable(false);
        SetClickable(false);
        SetText(initial);
    }
    void SetText(const char *value) {
        snprintf(text, sizeof(text), "%s", value ? value : "");
        GuiText::SetText(value ? value : "");
    }
    void Draw() {
        if (!IsVisible() || !text[0])
            return;
        GuiText::SetPosition(GetLeft(), GetTop());
        GuiText::SetFontSize((int)fontSize);
        GuiText::SetColor((GXColor){(u8)((color >> 24) & 0xFF),
                                    (u8)((color >> 16) & 0xFF),
                                    (u8)((color >> 8) & 0xFF),
                                    (u8)(color & 0xFF)});
        GuiText::Draw();
    }
};


class WccHomeMenuElement : public GuiElement {
public:
    WccHomeMenuElement() {
        SetSize(640, 480);
        SetPosition(0, 0);
    }
    void Draw() {
        if (IsVisible())
            wcc_draw_home_menu_overlay();
        UpdateEffects();
    }
};



class WccActionButton : public GuiButton {
    const char *label;
    bool primary;
public:
    WccActionButton(int x, int y, int width, const char *text, bool isPrimary)
        : GuiButton(width, 30), label(text), primary(isPrimary) {
        SetPosition(x, y);
        /* These actions are driven by the Wii A/1 buttons in main.c. Do not
           let the generic GuiButton hit-test consume clicks on nearby text. */
        SetSelectable(false);
        SetClickable(false);
        SetVisible(false);
    }
    void Draw() {
        if (!IsVisible())
            return;
        const int x = GetLeft();
        const int y = GetTop();
        const u32 fill = primary ? RGBA(0, 119, 184, 255) :
                                   RGBA(247, 253, 255, 255);
        const u32 ink = primary ? RGBA(255, 255, 255, 255) :
                                  RGBA(0, 75, 125, 255);
        GRRLIB_Rectangle(x, y + 1, GetWidth(), GetHeight(),
                         RGBA(160, 207, 231, 255), 1);
        GRRLIB_Rectangle(x + 1, y, GetWidth() - 2, GetHeight() - 1,
                         fill, 1);
        wcc_gui_draw_text(x + 10, y + 8, 12, ink, label);
        UpdateEffects();
    }
};


class WccHomeMenuForeground : public GuiElement {
public:
    WccHomeMenuForeground() {
        SetSize(640, 480);
        SetPosition(0, 0);
    }
    void Draw() {
        if (IsVisible())
            wcc_draw_home_menu_foreground();
        UpdateEffects();
    }
};

class WccHomeMenuButton : public GuiButton {
    int index;
public:
    WccHomeMenuButton(int buttonIndex)
        : GuiButton(buttonIndex == 2 ? 184 : 248,
                    buttonIndex == 2 ? 56 : 112),
          index(buttonIndex) {
        SetPosition(buttonIndex == 0 ? 56 : buttonIndex == 1 ? 336 : 436,
                    buttonIndex == 2 ? 30 : 184);
        SetSelectable(true);
        SetClickable(true);
        SetVisible(false);
    }
    void Draw() {
        if (IsVisible())
            wcc_draw_home_menu_button(index);
        UpdateEffects();
    }
    void Update(GuiTrigger *trigger) {
        if (!trigger || !trigger->wpad.ir.valid) {
            SetScale(1.0f);
            return;
        }
        const bool hovered = IsInside((int)trigger->wpad.ir.x,
                                      (int)trigger->wpad.ir.y);
        SetScale(hovered ? 1.04f : 1.0f);
    }
};



class WccBaseBackground : public GuiElement {
public:
    WccBaseBackground() {
        SetPosition(0, 0);
        SetSize(640, 480);
    }
    void Draw() {
        if (IsVisible())
            GRRLIB_FillScreen(RGBA(218, 239, 250, 255));
        UpdateEffects();
    }
};

class WccHeaderBackground : public GuiElement {
public:
    WccHeaderBackground() {
        SetPosition(0, 0);
        SetSize(640, 70);
    }
    void Draw() {
        if (IsVisible())
            wcc_draw_header_background();
        UpdateEffects();
    }
};

class WccScreenElement : public GuiElement {
public:
    WccScreenElement() {
        SetSize(640, 480);
        SetPosition(0, 0);
    }
    void Draw() {
        if (IsVisible())
            wcc_draw_screen_content();
        UpdateEffects();
    }
};

int screenwidth = 640;
int screenheight = 480;
u32 frameCount = 0;
FreeTypeGX *fontSystem = 0;

extern "C" {
void wcc_gui_init(void)
{
    if (wccRootFrame)
        return;
    wccRootFrame = new GuiFrame(screenwidth, screenheight);
    wccPathKeyboard = new WccPathKeyboard();
    wccRootFrame->SetPosition(0, 0);
    wccBaseBackground = new WccBaseBackground();
    wccRootFrame->Append(wccBaseBackground);
    wccHeaderBackground = new WccHeaderBackground();
    wccRootFrame->Append(wccHeaderBackground);
    wccContentPanel = new WccContentPanel();
    wccRootFrame->Append(wccContentPanel);
    wccBrowserPanel = new WccBrowserPanel();
    wccRootFrame->Append(wccBrowserPanel);
    wccScreenElement = new WccScreenElement();
    wccRootFrame->Append(wccScreenElement);
    wccPreviewImage = new WccPreviewImage();
    wccRootFrame->Append(wccPreviewImage);
    for (int i = 0; i < 9; ++i) {
        wccBrowserRows[i] = new WccBrowserRow(i);
        wccRootFrame->Append(wccBrowserRows[i]);
    }
    wccScrollBar = new WccBrowserScrollBar();
    wccRootFrame->Append(wccScrollBar);
    wccBrowseButton = new WccNavigationButton(430, 18, 82, "BROWSE");
    wccAboutButton = new WccNavigationButton(520, 18, 96, "ABOUT");
    wccRootFrame->Append(wccBrowseButton);
    wccRootFrame->Append(wccAboutButton);
    wccCreateButton = new WccActionButton(430, 382, 180, "CREATE WAD  (A)", true);
    wccSwitchConsoleButton = new WccActionButton(430, 344, 180, "SWITCH CONSOLE (1)", false);
    wccRootFrame->Append(wccCreateButton);
    wccRootFrame->Append(wccSwitchConsoleButton);
    wccFooterPanel = new WccFooterPanel();
    wccRootFrame->Append(wccFooterPanel);
    wccTitleLabel = new WccTextElement(24, 14, 23, RGBA(255, 255, 255, 255), "Wii Channel Creator");
    wccSubtitleLabel = new WccTextElement(25, 43, 11, RGBA(224, 246, 255, 255), "FORWARDER TARGET SELECT");
    wccStatusLabel = new WccTextElement(24, 444, 12, RGBA(91, 123, 142, 255), "");
    wccHelpLabel = new WccTextElement(24, 463, 10, RGBA(91, 123, 142, 255), "");
    wccRootFrame->Append(wccTitleLabel);
    wccRootFrame->Append(wccSubtitleLabel);
    wccRootFrame->Append(wccStatusLabel);
    wccRootFrame->Append(wccHelpLabel);
    wccHomeMenuLayer = new WccHomeMenuElement();
    wccRootFrame->Append(wccHomeMenuLayer);
    for (int i = 0; i < 3; ++i) {
        wccHomeButtons[i] = new WccHomeMenuButton(i);
        wccRootFrame->Append(wccHomeButtons[i]);
    }
    wccHomeMenuForeground = new WccHomeMenuForeground();
    wccRootFrame->Append(wccHomeMenuForeground);

    /* Keep modal input UI last: GuiFrame draws and updates children in order,
       so the keyboard must sit above every normal screen and menu element. */
    wccRootFrame->Append(wccPathKeyboard);
}

void wcc_gui_keyboard_open(const char *initial)
{
    if (wccPathKeyboard) wccPathKeyboard->open(initial);
}
int wcc_gui_keyboard_active(void)
{
    return wccPathKeyboard && wccPathKeyboard->active();
}
int wcc_gui_keyboard_poll(char *out, unsigned size)
{
    return wccPathKeyboard ? wccPathKeyboard->poll(out, size) : -1;
}

void wcc_gui_set_creation_mode(int visible)
{
    if (wccCreateButton)
        wccCreateButton->SetVisible(visible != 0);
    if (wccSwitchConsoleButton)
        wccSwitchConsoleButton->SetVisible(visible != 0);
}

void wcc_gui_set_home_menu_state(int open, int selection)
{
    for (int i = 0; i < 3; ++i) {
        if (!wccHomeButtons[i])
            continue;
        wccHomeButtons[i]->SetVisible(open != 0);
        wccHomeButtons[i]->SetState(open && i == selection ?
                                    STATE_SELECTED : STATE_DEFAULT);
    }
}

void wcc_gui_set_active_tab(int tab)
{
    if (wccBrowseButton)
        static_cast<WccNavigationButton *>(wccBrowseButton)->SetActive(tab == 0);
    if (wccAboutButton)
        static_cast<WccNavigationButton *>(wccAboutButton)->SetActive(tab == 1);
}

void wcc_gui_set_content_panel(int mode)
{
    if (wccContentPanel)
        static_cast<WccContentPanel *>(wccContentPanel)->SetMode(mode);
}

void wcc_gui_set_browser_screen(int visible, const char *device, const char *path)
{
    if (wccBrowserPanel)
        static_cast<WccBrowserPanel *>(wccBrowserPanel)->SetData(
            visible != 0, device, path);
}

void wcc_gui_set_scrollbar(int count, int offset)
{
    if (wccScrollBar)
        static_cast<WccBrowserScrollBar *>(wccScrollBar)->SetData(count, offset);
}

void wcc_gui_set_browser_row(int slot, const char *label, int kind,
                             int selected, int visible)
{
    if (slot < 0 || slot >= 9 || !wccBrowserRows[slot])
        return;
    static_cast<WccBrowserRow *>(wccBrowserRows[slot])->SetData(
        label, kind, selected != 0, visible != 0);
}

void wcc_gui_set_preview_texture(void *texture)
{
    if (wccPreviewImage)
        static_cast<WccPreviewImage *>(wccPreviewImage)->SetTexture(
            static_cast<GRRLIB_texImg *>(texture));
}

void wcc_gui_set_footer(const char *status, const char *help)
{
    if (wccStatusLabel)
        static_cast<WccTextElement *>(wccStatusLabel)->SetText(status);
    if (wccHelpLabel)
        static_cast<WccTextElement *>(wccHelpLabel)->SetText(help);
}

void wcc_gui_update(void)
{
    if (wccRootFrame) {
        WPADData *remote = WPAD_Data(0);
        if (remote)
            wccInputTrigger.wpad = *remote;
        wccInputTrigger.pad.btns_d = PAD_ButtonsDown(0);
        wccInputTrigger.pad.btns_h = PAD_ButtonsHeld(0);
        wccInputTrigger.pad.btns_u = PAD_ButtonsUp(0);
        wccRootFrame->Update(&wccInputTrigger);
    }
}

void wcc_gui_draw(void)
{
    if (!wccRootFrame)
        return;
    wccRootFrame->Draw();
    ++frameCount;
}

void wcc_gui_shutdown(void)
{
    if (wccRootFrame && wccPathKeyboard)
        wccRootFrame->Remove(wccPathKeyboard);
    delete wccPathKeyboard;
    wccPathKeyboard = 0;
    if (wccRootFrame && wccBaseBackground)
        wccRootFrame->Remove(wccBaseBackground);
    if (wccRootFrame && wccHeaderBackground)
        wccRootFrame->Remove(wccHeaderBackground);
    if (wccRootFrame && wccScreenElement)
        wccRootFrame->Remove(wccScreenElement);
    if (wccRootFrame && wccFooterPanel)
        wccRootFrame->Remove(wccFooterPanel);
    if (wccRootFrame && wccContentPanel)
        wccRootFrame->Remove(wccContentPanel);
    if (wccRootFrame && wccBrowserPanel)
        wccRootFrame->Remove(wccBrowserPanel);
    if (wccRootFrame && wccScrollBar)
        wccRootFrame->Remove(wccScrollBar);
    if (wccRootFrame && wccPreviewImage)
        wccRootFrame->Remove(wccPreviewImage);
    if (wccRootFrame && wccHomeMenuForeground)
        wccRootFrame->Remove(wccHomeMenuForeground);
    if (wccRootFrame && wccHomeMenuLayer)
        wccRootFrame->Remove(wccHomeMenuLayer);
    for (int i = 0; i < 3; ++i) {
        if (wccRootFrame && wccHomeButtons[i])
            wccRootFrame->Remove(wccHomeButtons[i]);
        delete wccHomeButtons[i];
        wccHomeButtons[i] = 0;
    }
    for (int i = 0; i < 9; ++i) {
        if (wccRootFrame && wccBrowserRows[i])
            wccRootFrame->Remove(wccBrowserRows[i]);
        delete wccBrowserRows[i];
        wccBrowserRows[i] = 0;
    }
    if (wccRootFrame && wccCreateButton)
        wccRootFrame->Remove(wccCreateButton);
    if (wccRootFrame && wccSwitchConsoleButton)
        wccRootFrame->Remove(wccSwitchConsoleButton);
    delete wccCreateButton;
    delete wccSwitchConsoleButton;
    wccCreateButton = wccSwitchConsoleButton = 0;
    if (wccRootFrame && wccBrowseButton)
        wccRootFrame->Remove(wccBrowseButton);
    if (wccRootFrame && wccAboutButton)
        wccRootFrame->Remove(wccAboutButton);
    if (wccRootFrame && wccTitleLabel) wccRootFrame->Remove(wccTitleLabel);
    if (wccRootFrame && wccSubtitleLabel) wccRootFrame->Remove(wccSubtitleLabel);
    if (wccRootFrame && wccStatusLabel) wccRootFrame->Remove(wccStatusLabel);
    if (wccRootFrame && wccHelpLabel) wccRootFrame->Remove(wccHelpLabel);
    delete wccTransientTextRenderer;
    wccTransientTextRenderer = 0;
    delete wccContentPanel;
    wccContentPanel = 0;
    delete wccBrowserPanel;
    wccBrowserPanel = 0;
    delete wccScrollBar;
    wccScrollBar = 0;
    delete wccPreviewImage;
    wccPreviewImage = 0;
    delete wccFooterPanel;
    wccFooterPanel = 0;
    delete wccTitleLabel;
    delete wccSubtitleLabel;
    delete wccStatusLabel;
    delete wccHelpLabel;
    wccTitleLabel = wccSubtitleLabel = wccStatusLabel = wccHelpLabel = 0;
    delete wccBrowseButton;
    delete wccAboutButton;
    wccBrowseButton = 0;
    wccAboutButton = 0;
    delete wccBaseBackground;
    wccBaseBackground = 0;
    delete wccHeaderBackground;
    wccHeaderBackground = 0;
    delete wccScreenElement;
    wccScreenElement = 0;
    delete wccHomeMenuForeground;
    wccHomeMenuForeground = 0;
    delete wccHomeMenuLayer;
    wccHomeMenuLayer = 0;
    delete wccRootFrame;
    wccRootFrame = 0;
}
}


extern "C" void wcc_gui_draw_text(int x, int y, unsigned size, u32 rgba, const char *value)
{
    if (!wccTransientTextRenderer)
        wccTransientTextRenderer = new GuiText("", (int)size,
                                               (GXColor){255, 255, 255, 255});
    if (!wccTransientTextRenderer)
        return;
    wccTransientTextRenderer->SetText(value ? value : "");
    wccTransientTextRenderer->SetFontSize((int)size);
    wccTransientTextRenderer->SetColor((GXColor){(u8)((rgba >> 24) & 0xFF),
                                                 (u8)((rgba >> 16) & 0xFF),
                                                 (u8)((rgba >> 8) & 0xFF),
                                                 (u8)(rgba & 0xFF)});
    wccTransientTextRenderer->SetPosition(x, y);
    wccTransientTextRenderer->Draw();
}

/* The frame's dim-layer primitive is mapped to WCC's existing GX renderer. */
void Menu_DrawRectangle(float x, float y, float z, float width, float height,
                        GXColor *color, bool gradient, bool filled)
{
    (void)z;
    (void)gradient;
    if (!color || width <= 0 || height <= 0)
        return;
    const u32 rgba = RGBA(color->r, color->g, color->b, color->a);
    GRRLIB_Rectangle(x, y, width, height, rgba, filled ? 1 : 0);
}
