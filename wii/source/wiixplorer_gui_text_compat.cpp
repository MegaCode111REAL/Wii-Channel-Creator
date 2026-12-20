/*
 * Wii Channel Creator compatibility implementation for the WiiXplorer
 * GuiText base class. WCC labels use the original GuiText API and element
 * lifecycle, with GRRLIB's system font as the platform text rasterizer.
 *
 * The full FreeTypeGX font pipeline is not linked into this target yet.
 */
#include <grrlib.h>
#include "GUI/gui_text.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>

static wchar_t *copy_wide(const wchar_t *source)
{
    if (!source) source = L"";
    const size_t length = wcslen(source);
    wchar_t *copy = new wchar_t[length + 1];
    if (copy)
        wmemcpy(copy, source, length + 1);
    return copy;
}

GuiText::GuiText(const char *t, int s, GXColor c)
    : text(0), wrapMode(0), textScrollPos(0), textScrollInitialDelay(8),
      textScrollDelay(5), size(s), maxWidth(0xFFFF), color(c), font(0),
      textWidth(0), currentSize(s), linestodraw(MAX_LINES_TO_DRAW)
{
    SetText(t);
}

GuiText::GuiText(const wchar_t *t, int s, GXColor c)
    : text(0), wrapMode(0), textScrollPos(0), textScrollInitialDelay(8),
      textScrollDelay(5), size(s), maxWidth(0xFFFF), color(c), font(0),
      textWidth(0), currentSize(s), linestodraw(MAX_LINES_TO_DRAW)
{
    SetText(t);
}

GuiText::GuiText(const char *t)
    : GuiText(t, 18, (GXColor){255, 255, 255, 255})
{
}

GuiText::~GuiText()
{
    delete [] text;
    for (size_t i = 0; i < textDyn.size(); ++i)
        delete [] textDyn[i];
}

void GuiText::SetText(const char *t)
{
    if (!t) t = "";
    const size_t needed = mbstowcs(0, t, 0);
    wchar_t *wide = new wchar_t[needed == (size_t)-1 ? 1 : needed + 1];
    if (!wide) return;
    if (needed == (size_t)-1)
        wide[0] = 0;
    else
        mbstowcs(wide, t, needed + 1);
    delete [] text;
    text = wide;
    textWidth = (int)strlen(t) * size * 3 / 5;
}

void GuiText::SetText(const wchar_t *t)
{
    wchar_t *wide = copy_wide(t);
    if (!wide) return;
    delete [] text;
    text = wide;
    textWidth = (int)wcslen(text) * size * 3 / 5;
}

void GuiText::SetTextf(const char *format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format ? format : "", args);
    va_end(args);
    SetText(buffer);
}

void GuiText::SetPresets(int sz, GXColor c, int w, int a)
{
    size = currentSize = sz;
    color = c;
    maxWidth = w;
    SetAlignment(a);
}

void GuiText::SetFontSize(int s)
{
    size = currentSize = s;
    if (text)
        textWidth = (int)wcslen(text) * size * 3 / 5;
}

void GuiText::SetMaxWidth(int w, int m)
{
    maxWidth = w > 0 ? w : 0xFFFF;
    wrapMode = m;
}

void GuiText::SetColor(GXColor c)
{
    color = c;
    SetAlpha(c.a);
}

const wchar_t *GuiText::GetDynText(int ind)
{
    (void)ind;
    return text ? text : L"";
}

int GuiText::GetTextWidth(int ind)
{
    (void)ind;
    return textWidth;
}

bool GuiText::SetFont(const u8 *fontData, const u32 filesize)
{
    (void)fontData;
    (void)filesize;
    return false;
}

std::string GuiText::toUTF8(void) const
{
    if (!text) return std::string();
    const size_t needed = wcstombs(0, text, 0);
    if (needed == (size_t)-1) return std::string();
    std::vector<char> buffer(needed + 1, '\0');
    wcstombs(&buffer[0], text, needed + 1);
    return std::string(&buffer[0]);
}

void GuiText::Draw()
{
    if (!IsVisible() || !text) return;
    const std::string utf8 = toUTF8();
    if (!utf8.empty())
        GRRLIB_PrintfSystemFont(GetLeft(), GetTop(), utf8.c_str(),
                                (unsigned)size,
                                RGBA(color.r, color.g, color.b, GetAlpha()));
    UpdateEffects();
}
