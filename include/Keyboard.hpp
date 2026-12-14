#pragma once

#include "MuWM.hpp"
#include "wlroots.hpp"

class Keyboard
{
public:
    Keyboard(MuWM &muwm, wlr_input_device *device, bool is_virtual = false);

    wlr_keyboard *keyboard() const
    {
        return m_keyboard;
    }

    bool is_virtual() const
    {
        return m_is_virtual;
    }
    void apply_config(const Config::Keyboard &cfg);

    static xkb_keymap *compile_keymap(const Config::Keyboard &cfg);

private:
    void on_key(wlr_keyboard_key_event *event);
    void on_modifiers(void *);
    void on_destroy(void *);

    MuWM &m_muwm;
    wlr_keyboard *m_keyboard;

    bool m_is_virtual{false};

    Listener<Keyboard, wlr_keyboard_key_event> m_key;
    Listener<Keyboard> m_modifiers, m_destroy;
};
