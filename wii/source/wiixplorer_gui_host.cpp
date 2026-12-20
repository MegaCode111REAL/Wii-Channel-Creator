/*
 * Wii Channel Creator - WiiXplorer GUI framework host.
 *
 * This starts the original WiiXplorer GuiFrame/GuiElement lifecycle and
 * provides the renderer symbols expected by GuiFrame. WCC's current screen
 * content remains owned by the WCC screen while widgets are migrated into
 * this root frame incrementally.
 */
#include <grrlib.h>
#include "GUI/gui_frame.h"
#include "GUI/VideoOperations/video.h"

extern "C" {
static GuiFrame *wccRootFrame = 0;
int screenwidth = 640;
int screenheight = 480;
u32 frameCount = 0;
Mtx GXmodelView2D;
class FreeTypeGX;
FreeTypeGX *fontSystem = 0;

void wcc_gui_init(void)
{
    if (wccRootFrame)
        return;
    wccRootFrame = new GuiFrame(screenwidth, screenheight);
    wccRootFrame->SetPosition(0, 0);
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
    delete wccRootFrame;
    wccRootFrame = 0;
}

/* The frame's dim-layer primitive is mapped to WCC's existing GX renderer. */
void Menu_DrawRectangle(float x, float y, float z, float width, float height,
                        GXColor *color, bool gradient, bool filled)
{
    (void)z;
    (void)gradient;
    if (!color || width <= 0 || height <= 0)
        return;
    u32 rgba = RGBA(color->r, color->g, color->b, color->a);
    GRRLIB_Rectangle(x, y, width, height, rgba, filled ? 1 : 0);
}
}
