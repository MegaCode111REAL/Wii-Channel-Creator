/*
 * Wii Channel Creator - WiiXplorer GUI framework host.
 * The WCC root frame owns the WiiXplorer element tree and runs its update /
 * draw lifecycle. Screen-specific widgets are attached to this frame.
 */
#include <grrlib.h>
#include "GUI/gui_frame.h"
#include "GUI/VideoOperations/video.h"

static GuiFrame *wccRootFrame = 0;
static GuiElement *wccScreenElement = 0;
static GuiElement *wccBrowseButton = 0;
static GuiElement *wccAboutButton = 0;
static GuiElement *wccTitleLabel = 0;
static GuiElement *wccSubtitleLabel = 0;
static GuiElement *wccStatusLabel = 0;
static GuiElement *wccHelpLabel = 0;

extern "C" void wcc_draw_screen_content(void);


class WccNavigationButton : public GuiElement {
    const char *label;
public:
    WccNavigationButton(int x, int y, int width, const char *text)
        : label(text) {
        SetPosition(x, y);
        SetSize(width, 30);
        SetSelectable(true);
        SetClickable(true);
    }
    void SetActive(bool active) {
        SetState(active ? STATE_SELECTED : STATE_DEFAULT);
    }
    void Update(GuiTrigger *trigger) {
        (void)trigger;
        WPADData *remote = WPAD_Data(0);
        const bool hovered = remote && remote->ir.valid &&
                             IsInside((int)remote->ir.x, (int)remote->ir.y);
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


class WccTextElement : public GuiElement {
    char text[256];
    u32 color;
    unsigned fontSize;
public:
    WccTextElement(int x, int y, unsigned size, u32 ink, const char *initial)
        : color(ink), fontSize(size) {
        SetPosition(x, y);
        SetSize(600, (int)size + 4);
        SetSelectable(false);
        SetClickable(false);
        SetText(initial);
    }
    void SetText(const char *value) {
        snprintf(text, sizeof(text), "%s", value ? value : "");
    }
    void Draw() {
        if (!IsVisible() || !text[0])
            return;
        GRRLIB_PrintfSystemFont(GetLeft(), GetTop(), text, fontSize, color);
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
Mtx GXmodelView2D;
FreeTypeGX *fontSystem = 0;

extern "C" {
void wcc_gui_init(void)
{
    if (wccRootFrame)
        return;
    wccRootFrame = new GuiFrame(screenwidth, screenheight);
    wccRootFrame->SetPosition(0, 0);
    wccScreenElement = new WccScreenElement();
    wccRootFrame->Append(wccScreenElement);
    wccBrowseButton = new WccNavigationButton(430, 18, 82, "BROWSE");
    wccAboutButton = new WccNavigationButton(520, 18, 96, "ABOUT");
    wccRootFrame->Append(wccBrowseButton);
    wccRootFrame->Append(wccAboutButton);
    wccTitleLabel = new WccTextElement(24, 14, 23, RGBA(255, 255, 255, 255), "Wii Channel Creator");
    wccSubtitleLabel = new WccTextElement(25, 43, 11, RGBA(224, 246, 255, 255), "FORWARDER TARGET SELECT");
    wccStatusLabel = new WccTextElement(24, 444, 12, RGBA(91, 123, 142, 255), "");
    wccHelpLabel = new WccTextElement(24, 463, 10, RGBA(91, 123, 142, 255), "");
    wccRootFrame->Append(wccTitleLabel);
    wccRootFrame->Append(wccSubtitleLabel);
    wccRootFrame->Append(wccStatusLabel);
    wccRootFrame->Append(wccHelpLabel);
}

void wcc_gui_set_active_tab(int tab)
{
    if (wccBrowseButton)
        static_cast<WccNavigationButton *>(wccBrowseButton)->SetActive(tab == 0);
    if (wccAboutButton)
        static_cast<WccNavigationButton *>(wccAboutButton)->SetActive(tab == 1);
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
    if (wccRootFrame)
        wccRootFrame->Update(0);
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
    if (wccRootFrame && wccScreenElement)
        wccRootFrame->Remove(wccScreenElement);
    if (wccRootFrame && wccBrowseButton)
        wccRootFrame->Remove(wccBrowseButton);
    if (wccRootFrame && wccAboutButton)
        wccRootFrame->Remove(wccAboutButton);
    if (wccRootFrame && wccTitleLabel) wccRootFrame->Remove(wccTitleLabel);
    if (wccRootFrame && wccSubtitleLabel) wccRootFrame->Remove(wccSubtitleLabel);
    if (wccRootFrame && wccStatusLabel) wccRootFrame->Remove(wccStatusLabel);
    if (wccRootFrame && wccHelpLabel) wccRootFrame->Remove(wccHelpLabel);
    delete wccTitleLabel;
    delete wccSubtitleLabel;
    delete wccStatusLabel;
    delete wccHelpLabel;
    wccTitleLabel = wccSubtitleLabel = wccStatusLabel = wccHelpLabel = 0;
    delete wccBrowseButton;
    delete wccAboutButton;
    wccBrowseButton = 0;
    wccAboutButton = 0;
    delete wccScreenElement;
    wccScreenElement = 0;
    delete wccRootFrame;
    wccRootFrame = 0;
}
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
