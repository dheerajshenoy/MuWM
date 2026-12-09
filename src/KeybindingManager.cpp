#include "KeybindingManager.hpp"

#include <algorithm>
#include <cctype>

namespace
{
constexpr uint32_t relevant_modifiers = WLR_MODIFIER_SHIFT | WLR_MODIFIER_CTRL
                                        | WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO;

std::string
lower(std::string s)
{
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return std::tolower(c); });
    return s;
}
} // namespace

bool
KeybindingManager::parse(const std::string &combo, uint32_t &modifiers,
                         xkb_keysym_t &key)
{
    modifiers = 0;
    key       = XKB_KEY_NoSymbol;

    // Split on '+'. The last part is the key, the others are modifiers.
    std::vector<std::string> parts;
    size_t start = 0;
    while (true)
    {
        const size_t plus = combo.find('+', start);
        parts.push_back(combo.substr(start, plus - start));
        if (plus == std::string::npos)
            break;
        start = plus + 1;
    }

    // "Mod++" would mean the plus key; not supported, use "plus"
    if (parts.empty() || parts.back().empty())
        return false;

    for (size_t i = 0; i + 1 < parts.size(); ++i)
    {
        const std::string m = lower(parts[i]);
        if (m == "mod" || m == "super" || m == "logo" || m == "win")
            modifiers |= WLR_MODIFIER_LOGO;
        else if (m == "shift")
            modifiers |= WLR_MODIFIER_SHIFT;
        else if (m == "ctrl" || m == "control")
            modifiers |= WLR_MODIFIER_CTRL;
        else if (m == "alt")
            modifiers |= WLR_MODIFIER_ALT;
        else
            return false;
    }

    // Exact name first ("Return", "F1", "q"), then ignoring case
    xkb_keysym_t sym
        = xkb_keysym_from_name(parts.back().c_str(), XKB_KEYSYM_NO_FLAGS);
    if (sym == XKB_KEY_NoSymbol)
        sym = xkb_keysym_from_name(parts.back().c_str(),
                                   XKB_KEYSYM_CASE_INSENSITIVE);
    if (sym == XKB_KEY_NoSymbol)
        return false;

    // Keys are matched on the base (level 0) symbol, so Mod+Shift+q is 'q'
    key = xkb_keysym_to_lower(sym);
    return true;
}

void
KeybindingManager::bind(uint32_t modifiers, xkb_keysym_t key,
                        std::string command)
{
    modifiers &= relevant_modifiers;
    key = xkb_keysym_to_lower(key);

    for (auto &b : m_bindings)
    {
        if (b.modifiers == modifiers && b.key == key)
        {
            b.command = std::move(command);
            return;
        }
    }
    m_bindings.push_back({modifiers, key, std::move(command)});
}

bool
KeybindingManager::bind(const std::string &combo, std::string command)
{
    uint32_t modifiers;
    xkb_keysym_t key;
    if (!parse(combo, modifiers, key))
        return false;

    bind(modifiers, key, std::move(command));
    return true;
}

bool
KeybindingManager::handle(uint32_t modifiers, xkb_keysym_t key) const
{
    // Ignore Caps Lock, Num Lock and so on
    modifiers &= relevant_modifiers;
    key = xkb_keysym_to_lower(key);

    for (const auto &b : m_bindings)
    {
        if (b.modifiers != modifiers || b.key != key)
            continue;

        if (!m_commands.run(b.command))
            wlr_log(WLR_ERROR, "Keybinding runs unknown command '%s'",
                    b.command.c_str());
        return true; // the key is bound either way, don't leak it to clients
    }
    return false;
}
