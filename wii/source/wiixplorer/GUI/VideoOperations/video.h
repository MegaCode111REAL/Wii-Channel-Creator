/****************************************************************************
 * Wii Channel Creator renderer interface for WiiXplorer GUI components.
 * Rendering implementation is supplied by the WCC GX backend.
 ****************************************************************************/
#ifndef WCC_WIIXPLORER_VIDEO_H
#define WCC_WIIXPLORER_VIDEO_H
#include <gccore.h>
extern int screenwidth;
extern int screenheight;
extern Mtx GXmodelView2D;
extern u32 frameCount;
class FreeTypeGX;
extern FreeTypeGX *fontSystem;
void Menu_DrawImg(const u8 *img, int width, int height, int format,
                  float x, float y, float z, float angle,
                  float scaleX, float scaleY, u8 alpha);
void Menu_DrawImgCut(const u8 *img, int width, int height, int format,
                     float x, float y, float z, float angle,
                     float scaleX, float scaleY, u8 alpha,
                     int x1, int x2, int y1, int y2);
void Menu_DrawRectangle(float x, float y, float z, float width, float height,
                        GXColor *color, bool gradient, bool filled);
#endif
