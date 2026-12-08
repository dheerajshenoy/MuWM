#include "Keyboard.hpp"

#include "Output.hpp"

Keyboard::Keyboard(MuWM &muwm, wlr_input_device *device)
    : muwm(muwm), keyboard(wlr_keyboard_from_input_device(device))
{
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    xkb_keymap *keymap = xkb_keymap_new_from_names(context, nullptr,
                                                   XKB_KEYMAP_COMPILE_NO_FLAGS);
    wlr_keyboard_set_keymap(keyboard, keymap);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);

    // TODO: Make these configurable
    wlr_keyboard_set_repeat_info(keyboard, 25, 600); // 25 keys/s, 600ms delay

    key.connect(&keyboard->events.key, this, &Keyboard::on_key);
    modifiers.connect(&keyboard->events.modifiers, this,
                      &Keyboard::on_modifiers);
    destroy.connect(&device->events.destroy, this, &Keyboard::on_destroy);

    wlr_seat_set_keyboard(muwm.seat(), keyboard);
}

void
Keyboard::on_key(wlr_keyboard_key_event *event)
{
    const xkb_keycode_t code = event->keycode + 8;
    const xkb_keysym_t *syms;
    const int n
        = xkb_keymap_key_get_syms_by_level(keyboard->keymap, code, 0, 0, &syms);

    if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED
        && (wlr_keyboard_get_modifiers(keyboard) & WLR_MODIFIER_ALT) && n > 0
        && syms[0] >= XKB_KEY_1 && syms[0] <= XKB_KEY_4)
    {
        if (Output *o = muwm.current_output())
            o->show(syms[0] - XKB_KEY_1);
        return; // don't pass it to the window
    }

    wlr_seat_set_keyboard(muwm.seat(), keyboard);
    wlr_seat_keyboard_notify_key(muwm.seat(), event->time_msec, event->keycode,
                                 event->state);
}

void
Keyboard::on_modifiers(void *)
{
    wlr_seat_set_keyboard(muwm.seat(), keyboard);
    wlr_seat_keyboard_notify_modifiers(muwm.seat(), &keyboard->modifiers);
}

void
Keyboard::on_destroy(void *)
{
    muwm.remove_keyboard(this); // deletes this, so it must be last
}
