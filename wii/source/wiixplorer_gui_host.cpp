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

extern "C" void wcc_draw_screen_content(void);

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
