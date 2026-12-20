/*
 * Wii Channel Creator's WiiXplorer GuiTrigger input-state adapter.
 * It preserves the original trigger data structure used by GuiButton and
 * lets the GUI frame receive a current Wii Remote snapshot each frame.
 */
#include "GUI/gui_trigger.h"
#include <string.h>

GuiTrigger::GuiTrigger()
{
    type = TRIGGER_SIMPLE;
    chan = -1;
    memset(&wpad, 0, sizeof(wpad));
    memset(&pad, 0, sizeof(pad));
}

GuiTrigger::~GuiTrigger()
{
}

void GuiTrigger::SetSimpleTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_SIMPLE;
    chan = channel;
    wpad.btns_d = wiiButtons;
    pad.btns_d = gcButtons;
}

void GuiTrigger::SetHeldTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_HELD;
    chan = channel;
    wpad.btns_h = wiiButtons;
    pad.btns_h = gcButtons;
}

void GuiTrigger::SetButtonOnlyTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_BUTTON_ONLY;
    chan = channel;
    wpad.btns_d = wiiButtons;
    pad.btns_d = gcButtons;
}

void GuiTrigger::SetButtonOnlyHeldTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_BUTTON_ONLY_HELD;
    chan = channel;
    wpad.btns_h = wiiButtons;
    pad.btns_h = gcButtons;
}

s8 GuiTrigger::WPAD_Stick(u8 right, int axis)
{
    (void)right;
    (void)axis;
    return 0;
}

bool GuiTrigger::Left()
{
    return (wpad.btns_d & WPAD_BUTTON_LEFT) ||
           (pad.btns_d & PAD_BUTTON_LEFT);
}

bool GuiTrigger::Right()
{
    return (wpad.btns_d & WPAD_BUTTON_RIGHT) ||
           (pad.btns_d & PAD_BUTTON_RIGHT);
}

bool GuiTrigger::Up()
{
    return (wpad.btns_d & WPAD_BUTTON_UP) ||
           (pad.btns_d & PAD_BUTTON_UP);
}

bool GuiTrigger::Down()
{
    return (wpad.btns_d & WPAD_BUTTON_DOWN) ||
           (pad.btns_d & PAD_BUTTON_DOWN);
}
