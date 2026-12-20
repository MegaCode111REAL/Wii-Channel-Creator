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
void GuiImage::SetTileHorizontal(int t) { tileHorizontal = t > 0 ? (t > 64 ? 64 : t) : 1; }
void GuiImage::SetTileVertical(int t) { tileVertical = t > 0 ? (t > 64 ? 64 : t) : 1; }

void GuiImage::SetImage(GuiImageData *img)
{
    (void)img;
    image = 0;
    imgType = IMAGE_DATA;
}

void GuiImage::SetImage(u8 *img, int w, int h, int f)
{
    if (!img || w <= 0 || h <= 0) {
        image = 0;
        width = height = 0;
        imgType = IMAGE_DATA;
        return;
    }
    image = img;
    width = w;
    height = h;
    format = (u8)f;
    imgType = IMAGE_TEXTURE;
}

u8 *GuiImage::GetImage() { return image; }

GXColor GuiImage::GetPixel(int x, int y)
{
    GXColor result = color[0];
    if (!image || imgType != IMAGE_TEXTURE ||
        x < 0 || y < 0 || x >= width || y >= height)
        return result;

    const u32 tileX = (u32)x / 4u;
    const u32 tileY = (u32)y / 4u;
    const u32 pixel = ((u32)y & 3u) * 4u + ((u32)x & 3u);
    const u32 tilesPerRow = ((u32)width + 3u) / 4u;
    const u32 tileIndex = tileY * tilesPerRow + tileX;

    if (format == GX_TF_RGBA8) {
        const u8 *tile = image + tileIndex * 64u;
        const u32 pair = pixel * 2u;
        result.a = tile[pair];
        result.r = tile[pair + 1u];
        result.g = tile[32u + pair];
        result.b = tile[33u + pair];
    } else if (format == GX_TF_RGB565 || format == GX_TF_RGB5A3) {
        const u8 *tile = image + tileIndex * 32u + pixel * 2u;
        const u16 packed = (u16)(((u16)tile[0] << 8) | tile[1]);
        if (format == GX_TF_RGB565) {
            const u8 r5 = (u8)((packed >> 11) & 31u);
            const u8 g6 = (u8)((packed >> 5) & 63u);
            const u8 b5 = (u8)(packed & 31u);
            result.r = (u8)((r5 << 3) | (r5 >> 2));
            result.g = (u8)((g6 << 2) | (g6 >> 4));
            result.b = (u8)((b5 << 3) | (b5 >> 2));
            result.a = 255;
        } else if (packed & 0x8000u) {
            const u8 r5 = (u8)((packed >> 10) & 31u);
            const u8 g5 = (u8)((packed >> 5) & 31u);
            const u8 b5 = (u8)(packed & 31u);
            result.r = (u8)((r5 << 3) | (r5 >> 2));
            result.g = (u8)((g5 << 3) | (g5 >> 2));
            result.b = (u8)((b5 << 3) | (b5 >> 2));
            result.a = 255;
        } else {
            result.a = (u8)(((packed >> 12) & 7u) * 255u / 7u);
            result.r = (u8)(((packed >> 8) & 15u) * 17u);
            result.g = (u8)(((packed >> 4) & 15u) * 17u);
            result.b = (u8)((packed & 15u) * 17u);
        }
    }
    return result;
}

void GuiImage::SetPixel(int x, int y, GXColor c)
{
    if (!image || imgType != IMAGE_TEXTURE ||
        x < 0 || y < 0 || x >= width || y >= height) {
        color[0] = c;
        return;
    }

    const u32 tileX = (u32)x / 4u;
    const u32 tileY = (u32)y / 4u;
    const u32 pixel = ((u32)y & 3u) * 4u + ((u32)x & 3u);
    const u32 tilesPerRow = ((u32)width + 3u) / 4u;
    const u32 tileIndex = tileY * tilesPerRow + tileX;

    if (format == GX_TF_RGBA8) {
        u8 *tile = image + tileIndex * 64u;
        const u32 pair = pixel * 2u;
        tile[pair] = c.a;
        tile[pair + 1u] = c.r;
        tile[32u + pair] = c.g;
        tile[33u + pair] = c.b;
    } else if (format == GX_TF_RGB565) {
        const u16 packed = (u16)(((u16)(c.r >> 3) << 11) |
                                 ((u16)(c.g >> 2) << 5) |
                                 (u16)(c.b >> 3));
        u8 *tile = image + tileIndex * 32u + pixel * 2u;
        tile[0] = (u8)(packed >> 8);
        tile[1] = (u8)packed;
    } else if (format == GX_TF_RGB5A3) {
        u16 packed;
        if (c.a >= 224) {
            packed = (u16)(0x8000u | ((u16)(c.r >> 3) << 10) |
                           ((u16)(c.g >> 3) << 5) | (u16)(c.b >> 3));
        } else {
            packed = (u16)(((u16)(c.a >> 5) << 12) |
                           ((u16)(c.r >> 4) << 8) |
                           ((u16)(c.g >> 4) << 4) | (u16)(c.b >> 4));
        }
        u8 *tile = image + tileIndex * 32u + pixel * 2u;
        tile[0] = (u8)(packed >> 8);
        tile[1] = (u8)packed;
    } else {
        color[0] = c;
    }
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
    width = w > 0 ? w : 0;
    height = h > 0 ? h : 0;
}

void GuiImage::Draw()
{
    if (!IsVisible()) return;
    if (imgType == IMAGE_TEXTURE && image) {
        for (int ty = 0; ty < tileVertical; ++ty) {
            for (int tx = 0; tx < tileHorizontal; ++tx) {
                Menu_DrawImg(image, width, height, format,
                             (float)(GetLeft() + tx * width),
                             (float)(GetTop() + ty * height),
                             (float)GetZPosition(), imageangle,
                             GetScaleX(), GetScaleY(), (u8)GetAlpha());
            }
        }
    } else if (imgType == IMAGE_COLOR || imgType == IMAGE_MULTICOLOR) {
        Menu_DrawRectangle((float)GetLeft(), (float)GetTop(),
                           (float)GetZPosition(),
                           (float)GetWidth() * GetScaleX(),
                           (float)GetHeight() * GetScaleY(),
                           &color[0], false, true);
    }
    UpdateEffects();
}
