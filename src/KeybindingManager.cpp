#include "KeybindingManager.hpp"

void
KeybindingManager::add(uint32_t modifiers, xkb_keysym_t key,
                       std::function<void()> action)
{
    m_bindings.push_back({modifiers, key, std::move(action)});
}

bool
KeybindingManager::handle(uint32_t modifiers, xkb_keysym_t key) const
{
    // Ignore Caps Lock, Num Lock and so on
    modifiers &= WLR_MODIFIER_SHIFT | WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT
                 | WLR_MODIFIER_LOGO;

    for (const auto &b : m_bindings)
    {
        if (b.modifiers == modifiers && b.key == key)
        {
            b.action();
            return true;
        }
    }
    return false;
}
