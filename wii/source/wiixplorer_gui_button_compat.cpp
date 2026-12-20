/*
 * Wii Channel Creator compatibility implementation for WiiXplorer GuiButton.
 * The class retains the original widget API while drawing through the WCC
 * GRRLIB-backed GuiImage/GuiText adapters.
 */
#include "GUI/gui_button.h"
#include "GUI/gui_image.h"
#include "GUI/gui_text.h"
#include <string.h>

GuiButton::GuiButton(int w, int h)
{
    width = w > 0 ? w : 0;
    height = h > 0 ? h : 0;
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

static void attach_image(GuiImage *image, GuiElement *parent, int width, int height)
{
    if (!image)
        return;
    image->SetParent(parent);
    image->SetPosition(0, 0);
    image->SetSize(width, height);
}

void GuiButton::SetImage(GuiImage *img)
{
    image = img;
    attach_image(img, this, width, height);
}

void GuiButton::SetImageOver(GuiImage *img)
{
    imageOver = img;
    attach_image(img, this, width, height);
}

void GuiButton::SetImageHold(GuiImage *img)
{
    imageHold = img;
    attach_image(img, this, width, height);
}

void GuiButton::SetImageClick(GuiImage *img)
{
    imageClick = img;
    attach_image(img, this, width, height);
}

void GuiButton::SetIcon(GuiImage *img)
{
    icon = img;
    if (img) img->SetParent(this);
}

void GuiButton::SetIconOver(GuiImage *img)
{
    iconOver = img;
    if (img) img->SetParent(this);
}

void GuiButton::SetIconHold(GuiImage *img)
{
    iconHold = img;
    if (img) img->SetParent(this);
}

void GuiButton::SetIconClick(GuiImage *img)
{
    iconClick = img;
    if (img) img->SetParent(this);
}

static void attach_label(GuiText *label, GuiElement *parent)
{
    if (label)
        label->SetParent(parent);
}

void GuiButton::SetLabel(GuiText *txt, int index)
{
    if (index < 0 || index >= 3) return;
    label[index] = txt;
    attach_label(txt, this);
}

void GuiButton::SetLabelOver(GuiText *txt, int index)
{
    if (index < 0 || index >= 3) return;
    labelOver[index] = txt;
    attach_label(txt, this);
}

void GuiButton::SetLabelHold(GuiText *txt, int index)
{
    if (index < 0 || index >= 3) return;
    labelHold[index] = txt;
    attach_label(txt, this);
}

void GuiButton::SetLabelClick(GuiText *txt, int index)
{
    if (index < 0 || index >= 3) return;
    labelClick[index] = txt;
    attach_label(txt, this);
}

void GuiButton::SetSoundOver(GuiSound *sound) { soundOver = sound; }
void GuiButton::SetSoundHold(GuiSound *sound) { soundHold = sound; }
void GuiButton::SetSoundClick(GuiSound *sound) { soundClick = sound; }
void GuiButton::SetTooltip(GuiTooltip *tip) { tooltip = tip; }

void GuiButton::SetTrigger(GuiTrigger *t)
{
    for (u8 i = 0; i < 4; ++i) {
        if (!trigger[i]) {
            trigger[i] = t;
            return;
        }
    }
    trigger[0] = t;
}

void GuiButton::SetTrigger(u8 index, GuiTrigger *t)
{
    if (index < 4)
        trigger[index] = t;
}

void GuiButton::SetBounds(iRect bounds)
{
    GuiElement::SetBounds(bounds);
    if (image) image->SetBounds(bounds);
    if (imageOver) imageOver->SetBounds(bounds);
    if (imageHold) imageHold->SetBounds(bounds);
    if (imageClick) imageClick->SetBounds(bounds);
    if (icon) icon->SetBounds(bounds);
    if (iconOver) iconOver->SetBounds(bounds);
    if (iconHold) iconHold->SetBounds(bounds);
    if (iconClick) iconClick->SetBounds(bounds);
}

void GuiButton::Draw()
{
    if (!IsVisible())
        return;

    GuiImage *background = image;
    GuiImage *foreground = icon;
    GuiText **captions = label;

    if (state == STATE_CLICKED) {
        if (imageClick) background = imageClick;
        if (iconClick) foreground = iconClick;
        captions = labelClick;
    } else if (state == STATE_HELD) {
        if (imageHold) background = imageHold;
        if (iconHold) foreground = iconHold;
        captions = labelHold;
    } else if (state == STATE_SELECTED) {
        if (imageOver) background = imageOver;
        if (iconOver) foreground = iconOver;
        captions = labelOver;
    }

    if (background) background->Draw();
    if (foreground) foreground->Draw();
    for (int i = 0; i < 3; ++i) {
        GuiText *caption = captions[i] ? captions[i] : label[i];
        if (caption) caption->Draw();
    }
    UpdateEffects();
}

void GuiButton::Update(GuiTrigger *t)
{
    if (!t || !IsVisible() || state == STATE_DISABLED)
        return;

    const bool pointerValid = t->wpad.ir.valid != 0;
    const int pointerX = pointerValid ? (int)t->wpad.ir.x : GetLeft() + width / 2;
    const int pointerY = pointerValid ? (int)t->wpad.ir.y : GetTop() + height / 2;
    const bool inside = pointerValid && IsInside(pointerX, pointerY);
    const int previousState = state;

    if (pointerValid) {
        if (inside && IsSelectable())
            SetState(STATE_SELECTED, t->chan);
        else if (state == STATE_SELECTED)
            ResetState();
    }

    bool pressed = false;
    bool held = false;
    bool released = false;
    bool buttonOnly = false;

    for (int i = 0; i < 4; ++i) {
        GuiTrigger *configured = trigger[i];
        if (!configured ||
            (configured->chan >= 0 && configured->chan != t->chan))
            continue;

        const bool down =
            ((configured->wpad.btns_d & t->wpad.btns_d) != 0) ||
            ((configured->pad.btns_d & t->pad.btns_d) != 0);
        const bool isHeld =
            ((configured->wpad.btns_h & (t->wpad.btns_h | t->wpad.btns_d)) != 0) ||
            ((configured->pad.btns_h & (t->pad.btns_h | t->pad.btns_d)) != 0);
        const bool up =
            ((configured->wpad.btns_d & t->wpad.btns_u) != 0) ||
            ((configured->pad.btns_d & t->pad.btns_u) != 0);

        switch (configured->type) {
        case TRIGGER_SIMPLE:
            pressed = pressed || (down && (inside || state == STATE_SELECTED));
            break;
        case TRIGGER_HELD:
            pressed = pressed || (down && (inside || state == STATE_SELECTED));
            held = held || isHeld;
            break;
        case TRIGGER_BUTTON_ONLY:
            pressed = pressed || down;
            buttonOnly = true;
            break;
        case TRIGGER_BUTTON_ONLY_HELD:
            pressed = pressed || down;
            held = held || isHeld;
            buttonOnly = true;
            break;
        default:
            break;
        }
        released = released || up;
    }

    /* A pointer A-click remains available even when no explicit trigger was set. */
    if (pointerValid && inside && (t->wpad.btns_d & WPAD_BUTTON_A))
        pressed = true;
    if (!pointerValid && state == STATE_SELECTED &&
        ((t->wpad.btns_d & WPAD_BUTTON_A) || (t->pad.btns_d & PAD_BUTTON_A)))
        pressed = true;

    POINT point = {pointerX, pointerY};
    if (pressed && (inside || state == STATE_SELECTED || buttonOnly)) {
        if (ClickAndHold && held && IsHoldable()) {
            SetState(STATE_HELD, t->chan);
            Held(this, t->chan, point);
        } else {
            SetState(STATE_CLICKED, t->chan);
            Clicked(this, t->chan, point);
        }
    } else if ((previousState == STATE_CLICKED || previousState == STATE_HELD) &&
               (released || (!held && !pressed))) {
        SetState(inside ? STATE_SELECTED : STATE_DEFAULT, t->chan);
        Released(this, t->chan, point);
    } else if (held && (state == STATE_CLICKED || state == STATE_HELD)) {
        SetState(STATE_HELD, t->chan);
        Held(this, t->chan, point);
    }
    UpdateEffects();
}
