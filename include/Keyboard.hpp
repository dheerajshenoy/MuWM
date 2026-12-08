#pragma once

#include "MuWM.hpp"
#include "wlroots.hpp"

struct Keyboard
{
    Keyboard(MuWM &muwm, wlr_input_device *device);

    MuWM &muwm;
    wlr_keyboard *keyboard;

    Listener<Keyboard, wlr_keyboard_key_event> key;
    Listener<Keyboard> modifiers, destroy;

    void on_key(wlr_keyboard_key_event *event);
    void on_modifiers(void *);
    void on_destroy(void *);
};
