#include "Keyboard.hpp"

#include "Output.hpp"

xkb_keymap *
Keyboard::compile_keymap(const Config::Keyboard &cfg)
{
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

    xkb_context_unref(context);

    return keymap;
}

Keyboard::Keyboard(MuWM &muwm, wlr_input_device *device, bool is_virtual)
    : m_muwm(muwm), m_keyboard(wlr_keyboard_from_input_device(device)),
      m_is_virtual(is_virtual)
{
    const auto &cfg = m_muwm.config.keyboard;

    apply_config(cfg);

    m_key.connect(&m_keyboard->events.key, this, &Keyboard::on_key);
    m_modifiers.connect(&m_keyboard->events.modifiers, this,
                        &Keyboard::on_modifiers);
    m_destroy.connect(&device->events.destroy, this, &Keyboard::on_destroy);

    if (!is_virtual)
        wlr_seat_set_keyboard(m_muwm.seat(), m_keyboard);
}

void
Keyboard::on_key(wlr_keyboard_key_event *event)
{
    const bool pressed = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;

    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
    // VT switch: needs the modifier-aware lookup (Ctrl+Alt+F1 becomes
    // XF86Switch_VT_1). Works even while locked.
    const xkb_keysym_t *vt_syms{nullptr};
    const int vn = xkb_state_key_get_syms(m_keyboard->xkb_state,
                                          event->keycode + 8, &vt_syms);
    if (pressed && vn > 0 && vt_syms[0] >= XKB_KEY_XF86Switch_VT_1
        && vt_syms[0] <= XKB_KEY_XF86Switch_VT_12)
    {
        m_muwm.change_vt(vt_syms[0] - XKB_KEY_XF86Switch_VT_1 + 1);
        return;
    }

    // Bindings match the base (level 0) symbol, so Mod+Shift+q stays 'q'
    const xkb_keysym_t *syms{nullptr};
    const int n = xkb_keymap_key_get_syms_by_level(
        m_keyboard->keymap, event->keycode + 8, 0, 0, &syms);

    // The focused client asked to receive the shortcuts: skip our bindings,
    // but still forward the key to it below
    bool inhibited = false;
    wlr_keyboard_shortcuts_inhibitor_v1 *inhibitor;
    wl_list_for_each(inhibitor,
                     &m_muwm.keyboard_shortcuts_inhibit_manager()->inhibitors,
                     link)
    {
        if (inhibitor->active
            && inhibitor->surface
                   == m_muwm.seat()->keyboard_state.focused_surface)
        {
            inhibited = true;
            break;
        }
    }

    // Compositor bindings are disabled while the session is locked
    if (!inhibited && !m_muwm.locked() && pressed && n > 0
        && m_muwm.keybindings().handle(wlr_keyboard_get_modifiers(m_keyboard),
                                       syms[0]))
    {
        return;
    }

    // While locked the seat focus is the lock surface, so this is safe
    wlr_seat_set_keyboard(m_muwm.seat(), m_keyboard);
    wlr_seat_keyboard_notify_key(m_muwm.seat(), event->time_msec,
                                 event->keycode, event->state);
}

void
Keyboard::on_modifiers(void *)
{
    wlr_seat_set_keyboard(m_muwm.seat(), m_keyboard);
    wlr_seat_keyboard_notify_modifiers(m_muwm.seat(), &m_keyboard->modifiers);
}

void
Keyboard::on_destroy(void *)
{
    m_muwm.remove_keyboard(this); // deletes this, so it must be last
}

void
Keyboard::apply_config(const Config::Keyboard &cfg)
{
    if (xkb_keymap *keymap = m_muwm.keymap())
        wlr_keyboard_set_keymap(m_keyboard, keymap);
    wlr_keyboard_set_repeat_info(m_keyboard, cfg.repeat_rate, cfg.repeat_delay);
}
