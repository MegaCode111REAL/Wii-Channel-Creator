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
extern "C" void wcc_gui_draw_rect(float x, float y, float width, float height, u32 rgba, int filled);
extern "C" void wcc_gui_draw_circle(float x, float y, float radius, u32 rgba);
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
    if (x2 <= x1 || y2 <= y1) return;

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

    const float px[4] = {-drawW*0.5f, drawW*0.5f, drawW*0.5f, -drawW*0.5f};
    const float py[4] = {-drawH*0.5f, -drawH*0.5f, drawH*0.5f, drawH*0.5f};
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
    Menu_DrawImgCut((const u8 *)texture->data, texture->tilew, texture->tileh, GX_TF_RGBA8,
                    x, y, 0, 0, scaleX, scaleY, alpha,
                    0, texture->w, 0, texture->h);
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
