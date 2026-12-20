/*
 * Minimal WiiXplorer GuiImage compatibility constructor for WCC.
 * WCC texture widgets retain GRRLIB texture ownership and implement their
 * rendering in derived GuiImage elements.
 */
#include "GUI/gui_image.h"

GuiImage::GuiImage()
{
    image = 0;
    width = 0;
    height = 0;
    imageangle = 0;
    tileHorizontal = -1;
    tileVertical = -1;
    stripe = 0;
    format = GX_TF_RGBA8;
    color[0] = (GXColor){0, 0, 0, 255};
    AnimGif = 0;
    imgType = IMAGE_DATA;
}

GuiImage::~GuiImage()
{
}

void GuiImage::SetSize(int w, int h)
{
    width = w;
    height = h;
}

void GuiImage::Draw()
{
    if (IsVisible())
        UpdateEffects();
}
