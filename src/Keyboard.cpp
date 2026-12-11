#include "Keyboard.hpp"

#include "Output.hpp"

Keyboard::Keyboard(MuWM &muwm, wlr_input_device *device)
    : muwm(muwm), keyboard(wlr_keyboard_from_input_device(device))
{
    const auto &cfg = muwm.config.keyboard;

    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    xkb_keymap *keymap{nullptr};

    if (!cfg.options_file.empty())
    {
        if (FILE *file = fopen(cfg.options_file.c_str(), "r"))
        {
            keymap = xkb_keymap_new_from_file(context, file,
                                              XKB_KEYMAP_FORMAT_TEXT_V1,
                                              XKB_KEYMAP_COMPILE_NO_FLAGS);
            fclose(file);
            if (!keymap)
                wlr_log(WLR_ERROR, "Failed to parse keyboard file '%s'",
                        cfg.options_file.c_str());
        }
        else
        {
            wlr_log(WLR_ERROR, "Failed to open keyboard file '%s': %s",
                    cfg.options_file.c_str(), strerror(errno));
        }
    }

    if (!keymap)
    {
        xkb_rule_names rules{};
        if (!cfg.layout.empty())
            rules.layout = cfg.layout.c_str();
        if (!cfg.variant.empty())
            rules.variant = cfg.variant.c_str();
        if (!cfg.options.empty())
            rules.options = cfg.options.c_str();
        if (!cfg.model.empty())
            rules.model = cfg.model.c_str();

        keymap = xkb_keymap_new_from_names(context, &rules,
                                           XKB_KEYMAP_COMPILE_NO_FLAGS);
    }

    if (!keymap)
    {
        wlr_log(WLR_ERROR, "Invalid keyboard config, using system defaults");
        xkb_rule_names defaults{};
        keymap = xkb_keymap_new_from_names(context, &defaults,
                                           XKB_KEYMAP_COMPILE_NO_FLAGS);
    }

    if (keymap)
    {
        wlr_keyboard_set_keymap(keyboard, keymap);
        xkb_keymap_unref(keymap);
    }
    xkb_context_unref(context);

    wlr_keyboard_set_repeat_info(keyboard, cfg.repeat_rate, cfg.repeat_delay);

    key.connect(&keyboard->events.key, this, &Keyboard::on_key);
    modifiers.connect(&keyboard->events.modifiers, this,
                      &Keyboard::on_modifiers);
    destroy.connect(&device->events.destroy, this, &Keyboard::on_destroy);

    wlr_seat_set_keyboard(muwm.seat(), keyboard);
}

void
Keyboard::on_key(wlr_keyboard_key_event *event)
{
    const bool pressed = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;

    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
    // VT switch: needs the modifier-aware lookup (Ctrl+Alt+F1 becomes
    // XF86Switch_VT_1). Works even while locked.
    const xkb_keysym_t *vt_syms{nullptr};
    const int vn = xkb_state_key_get_syms(keyboard->xkb_state,
                                          event->keycode + 8, &vt_syms);
    if (pressed && vn > 0 && vt_syms[0] >= XKB_KEY_XF86Switch_VT_1
        && vt_syms[0] <= XKB_KEY_XF86Switch_VT_12)
    {
        muwm.change_vt(vt_syms[0] - XKB_KEY_XF86Switch_VT_1 + 1);
        return;
    }

    // Bindings match the base (level 0) symbol, so Mod+Shift+q stays 'q'
    const xkb_keysym_t *syms{nullptr};
    const int n = xkb_keymap_key_get_syms_by_level(
        keyboard->keymap, event->keycode + 8, 0, 0, &syms);

    // Compositor bindings are disabled while the session is locked
    if (!muwm.locked() && pressed && n > 0
        && muwm.keybindings().handle(wlr_keyboard_get_modifiers(keyboard),
                                     syms[0]))
    {
        return;
    }

    // While locked the seat focus is the lock surface, so this is safe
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
