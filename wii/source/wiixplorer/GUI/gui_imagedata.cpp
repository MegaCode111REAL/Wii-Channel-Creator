/****************************************************************************
 * Copyright (C) 2009-2011 Dimok
 * WiiXplorer GUI framework component, GPL-3.0-or-later.
 ****************************************************************************/
#include <malloc.h>
#include <string.h>
#include "gui_imagedata.h"
#include "ImageOperations/TextureConverter.h"
#include "ImageOperations/TplImage.h"
#include "Tools/tools.h"
GuiImageData::GuiImageData() : data(NULL), height(0), width(0), format(GX_TF_RGBA8), AnimGif(NULL) {}
GuiImageData::GuiImageData(const u8 *img, int imgSize) : data(NULL), height(0), width(0), format(GX_TF_RGBA8), AnimGif(NULL) { LoadImage(img, imgSize); }
GuiImageData::~GuiImageData() { if(data) free(data); if(AnimGif) delete AnimGif; }
void GuiImageData::LoadImage(const u8 *img, int imgSize) {
    if(!img || imgSize < 8) return;
    if(data) { free(data); data = NULL; }
    gdImagePtr gdImg = 0;
    if(img[0] == 0xFF && img[1] == 0xD8) gdImg = gdImageCreateFromJpegPtr(imgSize, (u8*)img);
    else if((img[0] == 0x49 && img[1] == 0x49) || (img[0] == 0x4D && img[1] == 0x4D)) gdImg = gdImageCreateFromTiffPtr(imgSize, (u8*)img);
    else if(img[0] == 'B' && img[1] == 'M') gdImg = gdImageCreateFromBmpPtr(imgSize, (u8*)img);
    else if(img[0] == 'G' && img[1] == 'I' && img[2] == 'F') {
        AnimGif = new GifImage(img, imgSize);
        if(AnimGif->GetFrameCount() > 1) return;
        delete AnimGif; AnimGif = NULL;
        gdImg = gdImageCreateFromGifPtr(imgSize, (u8*)img);
    } else if(img[0] == 0x89 && img[1] == 'P' && img[2] == 'N' && img[3] == 'G') gdImg = gdImageCreateFromPngPtr(imgSize, (u8*)img);
    else if((img[0] == 0xFF && img[1] == 0xFF) || (img[0] == 0xFF && img[1] == 0xFE)) gdImg = gdImageCreateFromGdPtr(imgSize, (u8*)img);
    else if(img[0] == 0x67 && img[1] == 0x64 && img[2] == 0x32 && img[3] == 0x00) gdImg = gdImageCreateFromGd2Ptr(imgSize, (u8*)img);
    else if(img[0] == 0x00 && img[1] == 0x20 && img[2] == 0xAF && img[3] == 0x30) { LoadTPL(img, imgSize); return; }
    else if(img[0] == 0x00) gdImg = gdImageCreateFromTgaPtr(imgSize, (u8*)img);
    if(!gdImg) return;
    data = GDImageToRGBA8(&gdImg, &width, &height);
    gdImageDestroy(gdImg);
}
void GuiImageData::LoadTPL(const u8 *img, int imgSize) {
    TplImage tpl(img, imgSize);
    width = tpl.GetWidth(0); height = tpl.GetHeight(0); format = (u8)tpl.GetFormat(0);
    const u8 *src = tpl.GetTextureBuffer(0);
    if(!src) return;
    int len = ALIGN32(tpl.GetTextureSize(0));
    data = (u8*)memalign(32, len);
    if(!data) return;
    memcpy(data, src, len);
    DCFlushRange(data, len);
}
