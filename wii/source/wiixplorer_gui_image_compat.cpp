/*
 * WiiXplorer GuiImage compatibility layer backed by the WCC GX renderer.
 * The public widget API follows the imported WiiXplorer GUI framework.
 */
#include "GUI/gui_image.h"
#include "GUI/VideoOperations/video.h"
#include <string.h>

GuiImage::GuiImage()
{
    image = 0;
    width = 0;
    height = 0;
    imageangle = 0;
    tileHorizontal = 1;
    tileVertical = 1;
    stripe = 0;
    format = GX_TF_RGBA8;
    color[0] = (GXColor){0, 0, 0, 255};
    AnimGif = 0;
    imgType = IMAGE_DATA;
}

GuiImage::GuiImage(u8 *img, int w, int h) : GuiImage()
{
    SetImage(img, w, h, GX_TF_RGBA8);
}

GuiImage::GuiImage(int w, int h, GXColor c) : GuiImage()
{
    width = w;
    height = h;
    color[0] = c;
    imgType = IMAGE_COLOR;
}

GuiImage::GuiImage(int w, int h, GXColor *c) : GuiImage()
{
    width = w;
    height = h;
    if (c) memcpy(color, c, sizeof(GXColor) * 5);
    imgType = IMAGE_MULTICOLOR;
}

GuiImage::GuiImage(GuiImageData *img) : GuiImage()
{
    SetImage(img);
}

GuiImage::~GuiImage()
{
}

float GuiImage::GetAngle() { return imageangle; }
void GuiImage::SetAngle(float a) { imageangle = a; }
void GuiImage::SetTileHorizontal(int t) { tileHorizontal = t > 0 ? t : 1; }
void GuiImage::SetTileVertical(int t) { tileVertical = t > 0 ? t : 1; }

void GuiImage::SetImage(GuiImageData *img)
{
    (void)img;
    image = 0;
    imgType = IMAGE_DATA;
}

void GuiImage::SetImage(u8 *img, int w, int h, int f)
{
    image = img;
    width = w;
    height = h;
    format = (u8)f;
    imgType = IMAGE_TEXTURE;
}

u8 *GuiImage::GetImage() { return image; }

GXColor GuiImage::GetPixel(int x, int y)
{
    (void)x;
    (void)y;
    return color[0];
}

void GuiImage::SetPixel(int x, int y, GXColor c)
{
    (void)x;
    (void)y;
    color[0] = c;
}

void GuiImage::ColorStripe(int s) { stripe = s; }
void GuiImage::SetStripe(int s) { stripe = s; }

void GuiImage::SetImageColor(GXColor *c, int colorCount)
{
    if (!c || colorCount <= 0) return;
    const int count = colorCount > 5 ? 5 : colorCount;
    memcpy(color, c, sizeof(GXColor) * count);
}

void GuiImage::SetSize(int w, int h)
{
    width = w;
    height = h;
}

void GuiImage::Draw()
{
    if (!IsVisible()) return;
    if (imgType == IMAGE_TEXTURE && image) {
        Menu_DrawImg(image, width, height, format, (float)GetLeft(),
                     (float)GetTop(), (float)GetZPosition(), imageangle,
                     GetScaleX(), GetScaleY(), (u8)GetAlpha());
    } else if (imgType == IMAGE_COLOR || imgType == IMAGE_MULTICOLOR) {
        Menu_DrawRectangle((float)GetLeft(), (float)GetTop(),
                           (float)GetZPosition(),
                           (float)GetWidth() * GetScaleX(),
                           (float)GetHeight() * GetScaleY(),
                           &color[0], false, true);
    }
    UpdateEffects();
}
