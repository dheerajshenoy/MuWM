#pragma once

// clang-format off
#include "lua.hpp"
#include "LuaBridge/LuaBridge.h"
// clang-format on
#include "wlroots.hpp"
#include "nlohmann/json.hpp"

#include <string>
#include <vector>
#include <xkbcommon/xkbcommon.h>

struct Keybinding
{
    uint32_t modifiers;
    xkb_keysym_t key;
    luabridge::LuaRef callback;
};

class KeybindingManager
{
public:
    // Binds a Lua function to a combination such as "Mod+Shift+q",
    // replacing any existing binding for it. Returns false if the
    // combination can't be parsed.
    bool bind(const std::string &combo, luabridge::LuaRef callback);

    void clear()
    {
        m_bindings.clear();
    }

    // Runs the bound Lua function. Returns true if the key was bound, so the
    // caller doesn't forward it to the client.
    bool handle(uint32_t modifiers, xkb_keysym_t key) const;

    static bool parse(const std::string &combo, uint32_t &modifiers,
                      xkb_keysym_t &key);

private:
    std::vector<Keybinding> m_bindings;
};
