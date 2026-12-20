/****************************************************************************
 * Copyright (C) 2009-2011 Dimok
 * WiiXplorer GUI framework component, GPL-3.0-or-later.
 ****************************************************************************/
#ifndef GUI_IMAGEDATA_H_
#define GUI_IMAGEDATA_H_
#include <gctypes.h>
#include <gd.h>
#include "ImageOperations/GifImage.hpp"
class GuiImageData {
public:
    GuiImageData();
    GuiImageData(const u8 *img, int imgSize);
    virtual ~GuiImageData();
    void LoadImage(const u8 *img, int imgSize);
    u8 *GetImage() { return data ? data : AnimGif ? AnimGif->GetFrameImage(0) : NULL; }
    int GetWidth() { return width; }
    int GetHeight() { return height; }
    u8 GetTextureFormat() { return format; }
    GifImage *GetAnimGif() { return AnimGif; }
protected:
    void LoadTPL(const u8 *img, int imgSize);
    u8 *data;
    int height, width;
    u8 format;
    GifImage *AnimGif;
};
#endif
