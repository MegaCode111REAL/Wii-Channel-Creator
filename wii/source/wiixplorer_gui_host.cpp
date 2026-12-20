/*
 * Wii Channel Creator - WiiXplorer GUI framework host.
 * The WCC root frame owns the WiiXplorer element tree and runs its update /
 * draw lifecycle. Screen-specific widgets are attached to this frame.
 */
#include <grrlib.h>
#include <math.h>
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
extern "C" extern "C" void wcc_gui_draw_rect(float x, float y, float width, float height, u32 rgba, int filled);
extern "C" void wcc_gui_draw_circle(float x, float y, float radius, u32 rgba);
extern "C" extern "C" void wcc_gui_draw_texture(GRRLIB_texImg *texture, f32 x, f32 y, f32 scaleX, f32 scaleY, u8 alpha);
extern "C" void wcc_draw_panel(int x, int y, int width, int height);
extern "C" void wcc_draw_header_background(void);



/*
 * WCC's path-entry port of WiiXplorer's GuiKeyboard layout.
 * It uses a modal WCC-owned input layer with WiiXplorer-style key layout.
 * Input is handled directly so the modal cannot be blocked by the parent GUI.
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
        wcc_gui_draw_rect(x, y + 1, GetWidth(), GetHeight(),
                         RGBA(135, 184, 211, 255), 1);
        wcc_gui_draw_rect(x + 1, y, GetWidth() - 2, GetHeight() - 1,
                         fill, 1);
        UpdateEffects();
    }
};

class WccPathKeyboard {
    char value[512];
    int result;
    bool visible;
    bool shifted;
    int focus;

    struct KeyDef {
        int x, y, w, h;
        const char *caption;
        char character;
        int action;
    };

    static const KeyDef *layout(int &count) {
        static const KeyDef keys[] = {
            {30,88,38,36,"1",'1',0},{71,88,38,36,"2",'2',0},{112,88,38,36,"3",'3',0},
            {153,88,38,36,"4",'4',0},{194,88,38,36,"5",'5',0},{235,88,38,36,"6",'6',0},
            {276,88,38,36,"7",'7',0},{317,88,38,36,"8",'8',0},{358,88,38,36,"9",'9',0},
            {399,88,38,36,"0",'0',0},{440,88,38,36,"- ",'-',0},{481,88,38,36,":",':',0},
            {30,131,38,36,"q",'q',0},{71,131,38,36,"w",'w',0},{112,131,38,36,"e",'e',0},
            {153,131,38,36,"r",'r',0},{194,131,38,36,"t",'t',0},{235,131,38,36,"y",'y',0},
            {276,131,38,36,"u",'u',0},{317,131,38,36,"i",'i',0},{358,131,38,36,"o",'o',0},
            {399,131,38,36,"p",'p',0},{440,131,38,36,"[",'[',0},{481,131,38,36,"]",']',0},
            {52,174,38,36,"a",'a',0},{93,174,38,36,"s",'s',0},{134,174,38,36,"d",'d',0},
            {175,174,38,36,"f",'f',0},{216,174,38,36,"g",'g',0},{257,174,38,36,"h",'h',0},
            {298,174,38,36,"j",'j',0},{339,174,38,36,"k",'k',0},{380,174,38,36,"l",'l',0},
            {421,174,38,36,";",';',0},{462,174,38,36,"'",'\'',0},
            {74,217,38,36,"z",'z',0},{115,217,38,36,"x",'x',0},{156,217,38,36,"c",'c',0},
            {197,217,38,36,"v",'v',0},{238,217,38,36,"b",'b',0},{279,217,38,36,"n",'n',0},
            {320,217,38,36,"m",'m',0},{361,217,38,36,",",',',0},{402,217,38,36,".",'.',0},
            {443,217,38,36,"/",'/',0},
            {520,88,82,36,"Backspace",0,1},
            {14,260,58,36,"Shift",0,2},{80,260,350,36,"Space",0,4},
            {438,260,82,36,"Cancel",0,6},{528,260,78,36,"OK",0,5},
            {14,217,58,36,"Clear",0,3}
        };
        count = sizeof(keys) / sizeof(keys[0]);
        return keys;
    }

    void refresh() {
        char visibleText[128];
        size_t n = strlen(value);
        if (n > 76) snprintf(visibleText, sizeof(visibleText), "...%s", value + n - 73);
        else snprintf(visibleText, sizeof(visibleText), "%s", value);
        (void)visibleText;
    }

    void activate(int index) {
        int count = 0;
        const KeyDef *keys = layout(count);
        if (index < 0 || index >= count) return;
        const KeyDef &key = keys[index];
        size_t n = strlen(value);
        if (key.action == 1) {
            if (n) value[n - 1] = 0;
        } else if (key.action == 2) {
            shifted = !shifted;
        } else if (key.action == 3) {
            value[0] = 0;
        } else if (key.action == 4) {
            if (n + 1 < sizeof(value)) { value[n] = ' '; value[n + 1] = 0; }
        } else if (key.action == 5) {
            result = 1;
            visible = false;
        } else if (key.action == 6) {
            result = -1;
            visible = false;
        } else if (key.character && n + 1 < sizeof(value)) {
            char ch = key.character;
            if (shifted && ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
            else if (shifted && ch == '-') ch = '_';
            else if (shifted && ch == '[') ch = '{';
            else if (shifted && ch == ']') ch = '}';
            else if (shifted && ch == ';') ch = ':';
            else if (shifted && ch == '\'') ch = '"';
            else if (shifted && ch == ',') ch = '<';
            else if (shifted && ch == '.') ch = '>';
            else if (shifted && ch == '/') ch = '?';
            value[n] = ch;
            value[n + 1] = 0;
            if (shifted) shifted = false;
        }
        focus = index;
    }

public:
    WccPathKeyboard() : result(0), visible(false), shifted(false), focus(0) {
        value[0] = 0;
    }

    void open(const char *initial) {
        snprintf(value, sizeof(value), "%s", initial ? initial : "");
        result = 0;
        shifted = false;
        focus = 0;
        visible = true;
    }

    bool active() const { return visible || result != 0; }

    int poll(char *out, size_t outSize) {
        if (!result) return 0;
        int completed = result;
        if (completed > 0 && out && outSize) snprintf(out, outSize, "%s", value);
        result = 0;
        return completed;
    }

    void update(WPADData *remote, u16 padDown) {
        if (!visible) return;
        if ((remote && (remote->btns_d & WPAD_BUTTON_B)) || (padDown & PAD_BUTTON_B)) {
            result = -1;
            visible = false;
            return;
        }
        int count = 0;
        const KeyDef *keys = layout(count);
        if (remote && remote->ir.valid) {
            if (!(remote->btns_d & WPAD_BUTTON_A)) return;
            const int px = (int)remote->ir.x;
            const int py = (int)remote->ir.y;
            for (int i = 0; i < count; ++i) {
                const int x = 10 + keys[i].x;
                const int y = 55 + keys[i].y;
                if (px >= x && px < x + keys[i].w &&
                    py >= y && py < y + keys[i].h) {
                    activate(i);
                    return;
                }
            }
            return;
        }

        if (remote && (remote->btns_d & WPAD_BUTTON_LEFT)) focus = (focus + count - 1) % count;
        if (remote && (remote->btns_d & WPAD_BUTTON_RIGHT)) focus = (focus + 1) % count;
        if (remote && (remote->btns_d & WPAD_BUTTON_UP)) focus = (focus + count - 10) % count;
        if (remote && (remote->btns_d & WPAD_BUTTON_DOWN)) focus = (focus + 10) % count;
        if ((remote && (remote->btns_d & WPAD_BUTTON_A)) || (padDown & PAD_BUTTON_A))
            activate(focus);
    }

    void draw() {
        if (!visible) return;
        int count = 0;
        const KeyDef *keys = layout(count);
        wcc_gui_draw_rect(10, 55, 620, 365, RGBA(160,207,231,255), 1);
        wcc_gui_draw_rect(12, 57, 616, 361, RGBA(255,255,255,255), 1);
        wcc_gui_draw_text(28, 68, 18, RGBA(0,75,125,255), "Export project to");
        char shown[128];
        size_t n = strlen(value);
        if (n > 76) snprintf(shown, sizeof(shown), "...%s", value + n - 73);
        else snprintf(shown, sizeof(shown), "%s", value);
        wcc_gui_draw_text(28, 94, 13, RGBA(34,67,88,255), shown);
        for (int i = 0; i < count; ++i) {
            const int x = 10 + keys[i].x;
            const int y = 55 + keys[i].y;
            const bool selected = i == focus;
            const u32 fill = selected ? RGBA(205,235,250,255) : RGBA(247,253,255,255);
            wcc_gui_draw_rect(x, y + 1, keys[i].w, keys[i].h, RGBA(135,184,211,255), 1);
            wcc_gui_draw_rect(x + 1, y, keys[i].w - 2, keys[i].h - 1, fill, 1);
            const char *caption = keys[i].caption;
            char upper[2] = {0,0};
            if (shifted && keys[i].character >= 'a' && keys[i].character <= 'z') {
                upper[0] = (char)(keys[i].character - 'a' + 'A');
                caption = upper;
            }
            wcc_gui_draw_text(x + 5, y + 10, keys[i].action ? 10 : 14,
                              RGBA(0,75,125,255), caption);
        }
        wcc_gui_draw_text(28, 385, 10, RGBA(91,123,142,255),
                          "Point and press A, or use D-pad and A. B cancels.");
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
        wcc_gui_draw_rect(left, top, w, h, RGBA(160, 207, 231, 255), 1);
        wcc_gui_draw_rect(left + 1, top + 1, w - 2, h - 2, fill, 1);
        wcc_gui_draw_text(left + 10, top + 8, 12, ink, label);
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
            wcc_gui_draw_text(x + 18, y + 6, 14,
                              RGBA(91, 123, 142, 255), label);
            return;
        }
        if (selected) {
            wcc_gui_draw_rect(x, y, GetWidth(), GetHeight(),
                             RGBA(213, 239, 251, 255), 1);
            wcc_gui_draw_rect(x, y, 4, GetHeight(),
                             RGBA(0, 139, 205, 255), 1);
        }
        if (kind == 0 || kind == 1 || kind == 2) {
            wcc_gui_draw_rect(x + 16, y + 7, 17, 12,
                             RGBA(241, 190, 78, 255), 1);
            wcc_gui_draw_rect(x + 16, y + 5, 9, 4,
                             RGBA(241, 190, 78, 255), 1);
        } else {
            wcc_gui_draw_rect(x + 18, y + 5, 13, 17,
                             RGBA(232, 247, 253, 255), 1);
            wcc_gui_draw_rect(x + 18, y + 5, 13, 17,
                             RGBA(160, 207, 231, 255), 0);
        }
        wcc_gui_draw_text(x + 43, y + 6, 13,
                          RGBA(34, 67, 88, 255), label);
        if (kind == 2)
            wcc_gui_draw_text(x + 465, y + 7, 10,
                              RGBA(43, 139, 102, 255), "PROJECT");
        else if (kind == 1)
            wcc_gui_draw_text(x + 473, y + 7, 10,
                              RGBA(0, 139, 205, 255), "APP");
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
            wcc_gui_draw_rect(GetLeft(), GetTop(), GetWidth(), GetHeight(),
                             RGBA(255, 255, 255, 255), 1);
            wcc_gui_draw_rect(GetLeft(), GetTop(), GetWidth(), GetHeight(),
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
        wcc_gui_draw_rect(22, 91, 596, 48, RGBA(255, 255, 255, 255), 1);
        wcc_gui_draw_rect(22, 91, 596, 48, RGBA(160, 207, 231, 255), 0);
        wcc_gui_draw_text(36, 101, 13, RGBA(0, 75, 125, 255), device);
        wcc_gui_draw_text(36, 119, 11, RGBA(91, 123, 142, 255), path);
        wcc_gui_draw_text(470, 106, 12, RGBA(0, 139, 205, 255), "A  OPEN");
        wcc_gui_draw_text(548, 106, 12, RGBA(0, 139, 205, 255), "B  BACK");
        wcc_gui_draw_rect(22, 149, 596, 266, RGBA(160, 207, 231, 255), 1);
        wcc_gui_draw_rect(24, 151, 592, 262, RGBA(255, 255, 255, 255), 1);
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
        wcc_gui_draw_rect(610, 158, 3, 235, RGBA(232, 247, 253, 255), 1);
        wcc_gui_draw_rect(609, barY, 5, barHeight, RGBA(0, 139, 205, 255), 1);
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
        wcc_gui_draw_texture(texture,
            GetLeft() + (GetWidth() - drawWidth) / 2.0f,
            GetTop() + (GetHeight() - drawHeight) / 2.0f,
            scale, scale, 255);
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
        wcc_gui_draw_rect(0, 430, 640, 50, RGBA(255, 255, 255, 255), 1);
        wcc_gui_draw_rect(0, 430, 640, 2, RGBA(160, 207, 231, 255), 1);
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
        wcc_gui_draw_rect(x, y + 1, GetWidth(), GetHeight(),
                         RGBA(160, 207, 231, 255), 1);
        wcc_gui_draw_rect(x + 1, y, GetWidth() - 2, GetHeight() - 1,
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
    wccCreateButton = new WccActionButton(430, 382, 180, "EXPORT PROJECT (A)", true);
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
        if (wccPathKeyboard && wccPathKeyboard->active())
            wccPathKeyboard->update(remote, PAD_ButtonsDown(0));
        else
            wccRootFrame->Update(&wccInputTrigger);
    }
}

void wcc_gui_draw(void)
{
    if (!wccRootFrame)
        return;
    wccRootFrame->Draw();
    if (wccPathKeyboard) wccPathKeyboard->draw();
    ++frameCount;
}

void wcc_gui_shutdown(void)
{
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
void wcc_gui_draw_rect(float x, float y, float width, float height,
                        u32 rgba, int filled)
{
    if (width <= 0 || height <= 0)
        return;
    GXColor color = {
        (u8)((rgba >> 24) & 0xFF), (u8)((rgba >> 16) & 0xFF),
        (u8)((rgba >> 8) & 0xFF), (u8)(rgba & 0xFF)
    };
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    const f32 right = x + width;
    const f32 bottom = y + height;
    if (filled) {
        GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, 4);
        GX_Position3f32(x, y, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(right, y, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(right, bottom, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(x, bottom, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_End();
    } else {
        GX_Begin(GX_LINESTRIP, GX_VTXFMT0, 5);
        GX_Position3f32(x, y, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(right, y, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(right, bottom, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(x, bottom, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_Position3f32(x, y, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
        GX_End();
    }
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
}

extern "C" void wcc_gui_draw_circle(float cx, float cy, float radius, u32 rgba)
{
    if (radius <= 0)
        return;
    GXColor color = {
        (u8)((rgba >> 24) & 0xFF), (u8)((rgba >> 16) & 0xFF),
        (u8)((rgba >> 8) & 0xFF), (u8)(rgba & 0xFF)
    };
    GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
    GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, 20);
    GX_Position3f32(cx, cy, 0); GX_Color4u8(color.r,color.g,color.b,color.a);
    for (int i = 0; i <= 18; ++i) {
        const f32 angle = (f32)i * 6.28318530718f / 18.0f;
        GX_Position3f32(cx + cosf(angle) * radius,
                        cy + sinf(angle) * radius, 0);
        GX_Color4u8(color.r,color.g,color.b,color.a);
    }
    GX_End();
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
}

void wcc_gui_draw_texture(GRRLIB_texImg *texture, f32 x, f32 y,
                          f32 scaleX, f32 scaleY, u8 alpha)
{
    if (!texture || !texture->data || !texture->w || !texture->h ||
        !texture->tilew || !texture->tileh)
        return;
    GXTexObj tex;
    GX_InitTexObj(&tex, texture->data, texture->tilew, texture->tileh,
                  GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GX_LoadTexObj(&tex, GX_TEXMAP0);
    GX_InvalidateTexAll();
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    const f32 w = (f32)texture->w * scaleX;
    const f32 h = (f32)texture->h * scaleY;
    const f32 u = (f32)texture->w / (f32)texture->tilew;
    const f32 v = (f32)texture->h / (f32)texture->tileh;
    GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
    GX_Position3f32(x, y, 0); GX_Color4u8(255,255,255,alpha); GX_TexCoord2f32(0,0);
    GX_Position3f32(x+w, y, 0); GX_Color4u8(255,255,255,alpha); GX_TexCoord2f32(u,0);
    GX_Position3f32(x+w, y+h, 0); GX_Color4u8(255,255,255,alpha); GX_TexCoord2f32(u,v);
    GX_Position3f32(x, y+h, 0); GX_Color4u8(255,255,255,alpha); GX_TexCoord2f32(0,v);
    GX_End();
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
}

void Menu_DrawRectangle(float x, float y, float z, float width, float height,
                        GXColor *color, bool gradient, bool filled)
{
    (void)z;
    (void)gradient;
    if (!color) return;
    wcc_gui_draw_rect(x, y, width, height,
        RGBA(color->r, color->g, color->b, color->a), filled ? 1 : 0);
}
