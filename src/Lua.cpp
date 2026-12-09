#include "MuWM.hpp"

#include "Output.hpp"

// clang-format off
#include <lua.hpp>
#include <LuaBridge/LuaBridge.h> // order is important: must be after lua.hpp
// clang-format on

#include <cstdlib>
#include <filesystem>

namespace
{
namespace fs = std::filesystem;

// $XDG_CONFIG_HOME/muwm/init.lua, ~/.config/muwm/init.lua, ./init.lua
std::vector<fs::path>
init_lua_candidates()
{
    std::vector<fs::path> out;
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        out.push_back(fs::path(xdg) / "muwm" / "init.lua");
    if (const char *home = std::getenv("HOME"); home && *home)
        out.push_back(fs::path(home) / ".config" / "muwm" / "init.lua");
    out.push_back("init.lua");
    return out;
}
} // namespace

void
MuWM::init_lua()
{
    L = luaL_newstate();
    if (!L)
    {
        wlr_log(WLR_ERROR, "Failed to create the Lua state");
        return;
    }
    luaL_openlibs(L);

    // These match stub.lua. The lambdas run on the compositor thread.
    luabridge::getGlobalNamespace(L)
        .beginNamespace("muwm")
        .addFunction("quit", [this] { quit(); })
        .addFunction("reload", [this] { reload(); })
        .addFunction("spawn",
                     [this](const std::string &command)
    {
        // Run through the shell, so "kitty -e htop" works as one string
        spawn(command);
    })
        .beginNamespace("keymap")
        .addFunction("set",
                     [this](const std::string &key, const std::string &command)
    {
        if (!m_keybindings.bind(key, command))
            wlr_log(WLR_ERROR, "muwm.keymap.set: invalid key '%s'",
                    key.c_str());
    })
        .endNamespace()
        .endNamespace();

    load_init_lua();
}

void
MuWM::load_init_lua()
{
    for (const auto &path : init_lua_candidates())
    {
        if (!fs::exists(path))
            continue;

        wlr_log(WLR_INFO, "Loading %s", path.c_str());
        if (luaL_dofile(L, path.c_str()) != 0)
        {
            wlr_log(WLR_ERROR, "Failed to run %s: %s", path.c_str(),
                    lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        return;
    }

    wlr_log(WLR_INFO, "No init.lua found, using the default configuration");
}

// A script can call muwm.reload(), so the Lua state it runs on must not be
// destroyed from inside the call. Do it once control is back in the event loop.
void
MuWM::reload()
{
    if (m_reload_pending || !m_event_loop)
        return;

    m_reload_pending = true;
    wl_event_loop_add_idle(
        m_event_loop, [](void *data) { static_cast<MuWM *>(data)->do_reload(); },
        this);
}

void
MuWM::do_reload()
{
    m_reload_pending = false;

    // Start from the defaults, then let init.lua override them
    m_keybindings.clear();
    init_default_keybindings();

    if (L)
    {
        lua_close(L);
        L = nullptr;
    }
    init_lua();

    for (auto &o : m_outputs)
        for (auto &ws : o->workspaces)
            ws.arrange();
}
