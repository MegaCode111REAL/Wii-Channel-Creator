/*
 * Wii Channel Creator's WiiXplorer GuiTrigger input-state adapter.
 * Handles button edges, held-button repeat and Nunchuk/Classic stick input.
 */
#include "GUI/gui_trigger.h"
#include <math.h>
#include <string.h>

static int repeat_delay[4] = {0, 0, 0, 0};
static const int repeat_initial_delay = 20;
static const int repeat_interval = 3;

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
    memset(&wpad, 0, sizeof(wpad));
    memset(&pad, 0, sizeof(pad));
    wpad.btns_d = wiiButtons;
    pad.btns_d = gcButtons;
}

void GuiTrigger::SetHeldTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_HELD;
    chan = channel;
    memset(&wpad, 0, sizeof(wpad));
    memset(&pad, 0, sizeof(pad));
    wpad.btns_d = wiiButtons;
    wpad.btns_h = wiiButtons;
    pad.btns_d = gcButtons;
    pad.btns_h = gcButtons;
}

void GuiTrigger::SetButtonOnlyTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_BUTTON_ONLY;
    chan = channel;
    memset(&wpad, 0, sizeof(wpad));
    memset(&pad, 0, sizeof(pad));
    wpad.btns_d = wiiButtons;
    pad.btns_d = gcButtons;
}

void GuiTrigger::SetButtonOnlyHeldTrigger(s32 channel, u32 wiiButtons, u16 gcButtons)
{
    type = TRIGGER_BUTTON_ONLY_HELD;
    chan = channel;
    memset(&wpad, 0, sizeof(wpad));
    memset(&pad, 0, sizeof(pad));
    wpad.btns_d = wiiButtons;
    wpad.btns_h = wiiButtons;
    pad.btns_d = gcButtons;
    pad.btns_h = gcButtons;
}

s8 GuiTrigger::WPAD_Stick(u8 right, int axis)
{
    float magnitude = 0.0f;
    float angle = 0.0f;

    switch (wpad.exp.type) {
    case WPAD_EXP_NUNCHUK:
    case WPAD_EXP_GUITARHERO3:
        if (right == 0) {
            magnitude = wpad.exp.nunchuk.js.mag;
            angle = wpad.exp.nunchuk.js.ang;
        }
        break;
    case WPAD_EXP_CLASSIC:
        if (right == 0) {
            magnitude = wpad.exp.classic.ljs.mag;
            angle = wpad.exp.classic.ljs.ang;
        } else {
            magnitude = wpad.exp.classic.rjs.mag;
            angle = wpad.exp.classic.rjs.ang;
        }
        break;
    default:
        break;
    }

    if (magnitude > 1.0f) magnitude = 1.0f;
    if (magnitude < 0.0f) magnitude = 0.0f;
    const double radians = (3.14159265358979323846 * angle) / 180.0;
    const double value = axis == 0
        ? magnitude * sin(radians)
        : magnitude * cos(radians);
    return (s8)(value * 127.0);
}

static bool repeat_direction(int index, bool down, bool held)
{
    if (down) {
        repeat_delay[index] = repeat_initial_delay;
        return true;
    }
    if (!held) {
        repeat_delay[index] = 0;
        return false;
    }
    if (repeat_delay[index] <= 0) {
        repeat_delay[index] = repeat_interval;
        return true;
    }
    --repeat_delay[index];
    return false;
}

bool GuiTrigger::Left()
{
    const bool down = (wpad.btns_d & WPAD_BUTTON_LEFT) ||
                      (pad.btns_d & PAD_BUTTON_LEFT);
    const bool held = (wpad.btns_h & WPAD_BUTTON_LEFT) ||
                      (pad.btns_h & PAD_BUTTON_LEFT);
    return repeat_direction(0, down, held) || WPAD_Stick(0, 0) < -60;
}

bool GuiTrigger::Right()
{
    const bool down = (wpad.btns_d & WPAD_BUTTON_RIGHT) ||
                      (pad.btns_d & PAD_BUTTON_RIGHT);
    const bool held = (wpad.btns_h & WPAD_BUTTON_RIGHT) ||
                      (pad.btns_h & PAD_BUTTON_RIGHT);
    return repeat_direction(1, down, held) || WPAD_Stick(0, 0) > 60;
}

bool GuiTrigger::Up()
{
    const bool down = (wpad.btns_d & WPAD_BUTTON_UP) ||
                      (pad.btns_d & PAD_BUTTON_UP);
    const bool held = (wpad.btns_h & WPAD_BUTTON_UP) ||
                      (pad.btns_h & PAD_BUTTON_UP);
    return repeat_direction(2, down, held) || WPAD_Stick(0, 1) > 60;
}

bool GuiTrigger::Down()
{
    const bool down = (wpad.btns_d & WPAD_BUTTON_DOWN) ||
                      (pad.btns_d & PAD_BUTTON_DOWN);
    const bool held = (wpad.btns_h & WPAD_BUTTON_DOWN) ||
                      (pad.btns_h & PAD_BUTTON_DOWN);
    return repeat_direction(3, down, held) || WPAD_Stick(0, 1) < -60;
}
