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
