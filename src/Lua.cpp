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

static EventType
get_event_type_from_string(const std::string &event_name)
{
    if (event_name == "startup")
        return EventType::Startup;
    else if (event_name == "config_reload")
        return EventType::ConfigReload;
    else if (event_name == "shutdown")
        return EventType::Shutdown;
    else
        throw std::invalid_argument("Unknown event name: " + event_name);
}

static void
set_color(float (&dst)[4], luabridge::LuaRef t)
{
    if (!t.isTable())
        return;
    for (int i = 0; i < 4; ++i)
        if (auto v = t[i + 1].cast<float>())
            dst[i] = *v;
}

float *
parse_color(const std::string &color)
{
    static float rgba[4] = {0, 0, 0, 1};
    if (color.size() != 7 || color[0] != '#')
        return rgba;

    for (int i = 0; i < 3; ++i)
    {
        std::string hex = color.substr(1 + i * 2, 2);
        rgba[i] = static_cast<float>(std::stoi(hex, nullptr, 16)) / 255.0f;
    }
    return rgba;
}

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

const char *default_keybindings = R"lua(
local set = muwm.keymap.set
local function cmd(c) return function() muwm.cmd(c) end end

set("Mod+Shift+Return", cmd("spawn $TERMINAL"))
set("Mod+Shift+c", cmd("quit"))
set("Mod+Shift+q", cmd("kill"))
set("Mod+j", cmd("focus-next"))
set("Mod+k", cmd("focus-prev"))
set("Mod+f", cmd("toggle-fullscreen"))
set("Mod+m", cmd("toggle-maximize"))
set("Mod+t", cmd("toggle-floating"))
for i = 1, 4 do
    set("Mod+" .. i, cmd("workspace " .. i))
    set("Mod+Shift+" .. i, cmd("move-to-workspace " .. i))
end
)lua";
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

    // clang-format off
    luabridge::getGlobalNamespace(L)
        .beginNamespace("muwm")

            .beginClass<Config>("Config")
                .addProperty("border",
                        +[](const Config* c) { return const_cast<Config::Border*>(&c->border); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        if (t["smart"].isBool())   c->border.smart = t["smart"].cast<bool>().value();
                        if (t["width"].isNumber()) c->border.width = t["width"].cast<int>().value();
                        if (t["focused_color"].isTable())   set_color(c->border.focused_color,   t["focused_color"]);
                        if (t["unfocused_color"].isTable()) set_color(c->border.unfocused_color, t["unfocused_color"]);
                        })

                .addProperty("gaps",
                        +[](const Config* c) { return const_cast<Config::Gaps*>(&c->gaps); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        if (t["smart"].isBool())   c->gaps.smart = t["smart"].cast<bool>().value();
                        if (t["inner"].isNumber()) c->gaps.inner = t["inner"].cast<int>().value();
                        if (t["outer"].isNumber()) c->gaps.outer = t["outer"].cast<int>().value();
                        })

                .addProperty("keyboard",
                        +[](const Config* c) { return const_cast<Config::Keyboard*>(&c->keyboard); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        if (t["repeat_rate"].isNumber())  c->keyboard.repeat_rate  = t["repeat_rate"].cast<int>().value();
                        if (t["repeat_delay"].isNumber()) c->keyboard.repeat_delay = t["repeat_delay"].cast<int>().value();
                        if (t["model"].isString())        c->keyboard.model        = t["model"].cast<std::string>().value();
                        if (t["layout"].isString())       c->keyboard.layout       = t["layout"].cast<std::string>().value();
                        if (t["variant"].isString())      c->keyboard.variant      = t["variant"].cast<std::string>().value();
                        if (t["options"].isString())      c->keyboard.options      = t["options"].cast<std::string>().value();
                        if (t["options_file"].isString()) c->keyboard.options_file = t["options_file"].cast<std::string>().value();
                        })

                .addProperty("mouse",
                        +[](const Config* c) { return const_cast<Config::Mouse*>(&c->mouse); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        if (t["theme"].isString()) c->mouse.theme = t["theme"].cast<std::string>().value();
                        if (t["size"].isNumber())   c->mouse.size  = t["size"].cast<int>().value();
                        })

                .addProperty("layout",
                        +[](const Config* c) { return c->layout; },
                        +[](Config* c, const std::string &layout) { c->layout = layout; })
            .endClass()

            .addFunction("on", [this](const std::string &event_name, luabridge::LuaRef func) {
                    EventType event_type = get_event_type_from_string(event_name);
                    m_event_dispatcher.add(event_type, func);
                })
            .addFunction("off", [this](const std::string &event_name, luabridge::LuaRef func) {
                    EventType event_type = get_event_type_from_string(event_name);
                    m_event_dispatcher.remove(event_type, func);
                })
            .addFunction("once", [this](const std::string &event_name, luabridge::LuaRef func) {
                    EventType event_type = get_event_type_from_string(event_name);
                    m_event_dispatcher.add(event_type, func, true);
                })
            .addFunction("quit", [this]() { quit(); })
            .addFunction("reload", [this]() { reload(); })
            .addFunction("spawn", [this](const std::string &command) {
                    spawn(command);
                })
            .beginNamespace("win")
                .addFunction("kill", [this]() { kill_focused(); })
                .addFunction("toggle_fullscreen", [this]() { toggle_fullscreen(); })
                .addFunction("toggle_maximize", [this]() { toggle_maximize(); })
                // .addFunction("toggle_minimize", [this]() { toggle_minimize(); }) TODO
                .addFunction("toggle_floating", [this]() { toggle_floating(); })
                .addFunction("focus", [this](const char* direction) {
                        focus(direction);
                        })
            .endNamespace()
            .beginNamespace("keymap")
                .addFunction("set", [this](const std::string &key,
                            luabridge::LuaRef func)
                    {
                        if (!func.isFunction())
                        {
                            wlr_log(WLR_ERROR, "keymap.set: second argument is not a function");
                            return;
                        }

                        m_keybindings.bind(key, func);
                    })
            .endNamespace()

        .endNamespace();
    // clang-format on

    lua_getglobal(L, "muwm");
    lua_pushstring(L, "opt");

    if (!luabridge::push(L, &config))
    {
        wlr_log(WLR_ERROR, "Failed to push config to Lua: %s",
                lua_tostring(L, -1));
    }

    lua_rawset(L, -3);
    lua_pop(L, 1); // pop muwm

    // Defaults. Anything bound in init.lua replaces these.
    if (luaL_dostring(L, default_keybindings) != 0)
    {
        wlr_log(WLR_ERROR, "Failed to set the default keybindings: %s",
                lua_tostring(L, -1));
        lua_pop(L, 1);
    }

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

void
MuWM::reload()
{
    if (m_reload_pending || !m_event_loop)
        return;

    m_reload_pending = true;
    wl_event_loop_add_idle(m_event_loop, [](void *data)
    { static_cast<MuWM *>(data)->do_reload(); }, this);
}

void
MuWM::do_reload()
{
    m_reload_pending = false;

    m_keybindings.clear(); // before lua_close: it holds Lua references

    if (L)
    {
        lua_close(L);
        L = nullptr;
    }
    init_lua();

    for (auto &o : m_outputs)
        for (auto &ws : o->workspaces)
            ws.arrange();

    m_event_dispatcher.dispatch(EventType::ConfigReload);
}
