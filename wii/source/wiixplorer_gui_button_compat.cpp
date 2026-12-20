/*
 * Wii Channel Creator compatibility implementation for the WiiXplorer
 * GuiButton class. The screen uses its real GuiButton type and inherited
 * GuiElement state/layout API; WCC supplies its renderer-specific Draw and
 * Update overrides. Image, sound, tooltip and trigger helpers are not enabled
 * by this minimal constructor layer yet.
 *
 * Original GuiButton interface: WiiXplorer / customized libwiigui, GPL-3.0.
 */
#include "GUI/gui_button.h"
#include <string.h>

GuiButton::GuiButton(int w, int h)
{
    width = w;
    height = h;
    Init();
}

GuiButton::~GuiButton()
{
}

void GuiButton::Init()
{
    ClickAndHold = false;
    image = imageOver = imageHold = imageClick = 0;
    icon = iconOver = iconHold = iconClick = 0;
    tooltip = 0;
    for (int i = 0; i < 3; ++i) {
        label[i] = 0;
        labelOver[i] = 0;
        labelHold[i] = 0;
        labelClick[i] = 0;
    }
    soundOver = soundHold = soundClick = 0;
    for (int i = 0; i < 4; ++i)
        trigger[i] = 0;
    selectable = true;
    holdable = false;
    clickable = true;
}

/*
 * WiiXplorer button ownership/configuration helpers. The WCC renderer keeps
 * its own Draw/Update overrides, but these setters retain the normal
 * WiiXplorer parent-child relationships so the keyboard can use GuiButton.
 */
#include "GUI/gui_image.h"
#include "GUI/gui_text.h"

void GuiButton::SetImage(GuiImage *img)
{
    image = img;
    if (img) img->SetParent(this);
}

void GuiButton::SetImageOver(GuiImage *img)
{
    imageOver = img;
    if (img) img->SetParent(this);
}

void GuiButton::SetLabel(GuiText *txt, int index)
{
    if (index < 0 || index >= 3)
        return;
    label[index] = txt;
    if (txt) txt->SetParent(this);
}

void GuiButton::SetTrigger(GuiTrigger *t)
{
    if (!trigger[0]) trigger[0] = t;
    else if (!trigger[1]) trigger[1] = t;
    else if (!trigger[2]) trigger[2] = t;
    else if (!trigger[3]) trigger[3] = t;
    else trigger[0] = t;
}

/* Safe defaults for the base vtable; screen-specific widgets override these. */
void GuiButton::SetBounds(iRect bounds)
{
    GuiElement::SetBounds(bounds);
}

void GuiButton::Draw()
{
    if (IsVisible())
        UpdateEffects();
}

void GuiButton::Update(GuiTrigger *t)
{
    (void)t;
}
