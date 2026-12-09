#pragma once

#include "CommandManager.hpp"
#include "wlroots.hpp"

#include <string>
#include <vector>
#include <xkbcommon/xkbcommon.h>

struct Keybinding
{
    uint32_t modifiers;
    xkb_keysym_t key;
    std::string command;
};

class KeybindingManager
{
public:
    explicit KeybindingManager(const CommandManager &commands)
        : m_commands(commands)
    {
    }

    // Binds a key, replacing an existing binding for the same combination.
    // The command is looked up when the key is pressed, not here.
    void bind(uint32_t modifiers, xkb_keysym_t key, std::string command);

    // Same, from text such as "Mod+Shift+q". Returns false if the
    // combination can't be parsed.
    bool bind(const std::string &combo, std::string command);

    void clear() { m_bindings.clear(); }

    // Runs the bound command. Returns true if the key was bound, so the
    // caller doesn't forward it to the client.
    bool handle(uint32_t modifiers, xkb_keysym_t key) const;

    static bool parse(const std::string &combo, uint32_t &modifiers,
                      xkb_keysym_t &key);

private:
    const CommandManager &m_commands;
    std::vector<Keybinding> m_bindings;
};
