#pragma once

#include "wlroots.hpp"

#include <functional>
#include <vector>
#include <xkbcommon/xkbcommon.h>

struct Keybinding
{
    uint32_t modifiers;
    xkb_keysym_t key;
    std::function<void()> action;
};

class KeybindingManager
{
public:
    void add(uint32_t modifiers, xkb_keysym_t key,
             std::function<void()> action);
    bool handle(uint32_t modifiers, xkb_keysym_t key) const;

private:
    std::vector<Keybinding> m_bindings;
};
