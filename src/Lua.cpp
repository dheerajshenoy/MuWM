#include "Cursor.hpp"
#include "Decoration.hpp"
#include "Keyboard.hpp"
#include "MuWM.hpp"
#include "Output.hpp"
#include "Pointer.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"
#include "util.hpp"

// clang-format off
#include <lua.hpp>
#include <LuaBridge/LuaBridge.h> // order is important: must be after lua.hpp
// clang-format on

#include <algorithm>
#include <array>
#include <cmath>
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

// Accepts "#rrggbb", "#rrggbbaa" or a table {r, g, b[, a]} of floats in [0, 1]
static void
set_color(float (&dst)[4], luabridge::LuaRef v)
{
    if (v.isTable())
    {
        for (int i = 0; i < 4; ++i)
            if (auto c = v[i + 1].cast<float>())
                dst[i] = *c;
        return;
    }

    if (!v.isString())
        return;

    const std::string hex = v.cast<std::string>().value();
    const bool valid = (hex.size() == 7 || hex.size() == 9) && hex[0] == '#'
                       && hex.find_first_not_of("0123456789abcdefABCDEF", 1)
                              == std::string::npos;
    if (!valid)
    {
        wlr_log(WLR_ERROR, "Invalid color '%s': expected #rrggbb or #rrggbbaa",
                hex.c_str());
        return;
    }

    float rgba[4] = {0, 0, 0, 1};
    for (size_t i = 0; i < (hex.size() - 1) / 2; ++i)
        rgba[i] = std::stoi(hex.substr(1 + i * 2, 2), nullptr, 16) / 255.0f;
    std::copy(std::begin(rgba), std::end(rgba), dst);
}

static std::array<float, 4>
get_color(const float (&c)[4])
{
    return {c[0], c[1], c[2], c[3]};
}

static int
normalize_rotation(int degrees)
{
    // libinput takes an angle in [0, 360)
    return ((degrees % 360) + 360) % 360;
}

// A master column needs at least one window, so anything below 1 falls back
// to 1 instead of leaving the layout without a master
static void
set_master_count(Config::Layout::MasterStack &ms, int count)
{
    if (count < 1)
    {
        wlr_log(WLR_ERROR, "master_count must be at least 1, got %d; using 1",
                count);
        count = 1;
    }
    ms.master_count = count;
}

// Stores table[key] in dst if it holds a T. A missing key, or a value of
// another type, leaves dst unchanged
template <typename T>
static void
read_field(const luabridge::LuaRef &table, const char *key, T &dst)
{
    const luabridge::LuaRef v = table[key];
    if (v.isInstance<T>())
        dst = v.cast<T>().value();
}

static void
read_master_stack(const luabridge::LuaRef &t, Config::Layout::MasterStack &ms)
{
    if (!t.isTable())
        return;

    read_field(t, "master_ratio", ms.master_ratio);

    const luabridge::LuaRef count = t["master_count"];
    if (count.isInstance<int>())
        set_master_count(ms, count.cast<int>().value());
}

static std::string
layout_to_string(LayoutType layout)
{
    switch (layout)
    {
        case LayoutType::Floating:
            return "floating";
        case LayoutType::Monocle:
            return "monocle";
        default:
            return "master_stack";
    }
}

static void
set_default_layout(Config &c, const luabridge::LuaRef &v)
{
    if (v.isString())
        if (auto layout
            = util::layout_from_string(v.cast<std::string>().value()))
        {
            c.default_layout = *layout;
            return;
        }

    wlr_log(WLR_ERROR, "default_layout must be \"master_stack\", "
                       "\"monocle\" or \"floating\"");
}

static std::string
focus_on_activation_to_string(FocusOnActivation value)
{
    switch (value)
    {
        case FocusOnActivation::Smart:
            return "smart";
        case FocusOnActivation::Urgent:
            return "urgent";
        case FocusOnActivation::Focus:
            return "focus";
        case FocusOnActivation::None:
            return "none";
    }
    return "urgent";
}

static void
set_focus_on_activation(Config &c, const luabridge::LuaRef &v)
{
    const std::string name
        = v.isString() ? v.cast<std::string>().value() : std::string{};

    for (auto value : {FocusOnActivation::Smart, FocusOnActivation::Urgent,
                       FocusOnActivation::Focus, FocusOnActivation::None})
        if (name == focus_on_activation_to_string(value))
        {
            c.focus_on_activation = value;
            return;
        }

    wlr_log(WLR_ERROR, "focus_on_activation must be \"smart\", "
                       "\"urgent\", \"focus\" or \"none\"");
}

static std::string
icon_position_to_string(TitleBarIconPosition value)
{
    return value == TitleBarIconPosition::Right ? "right" : "left";
}

static void
set_icon_position(TitleBarIconPosition &dst, const luabridge::LuaRef &v)
{
    const std::string name
        = v.isString() ? v.cast<std::string>().value() : std::string{};

    for (auto value : {TitleBarIconPosition::Left, TitleBarIconPosition::Right})
        if (name == icon_position_to_string(value))
        {
            dst = value;
            return;
        }

    wlr_log(WLR_ERROR, "titlebar.icon.position must be \"left\" or \"right\"");
}

// Reads one entry of muwm.opt.outputs. Invalid fields are logged and left
// unset, so the rest of the entry still applies.
static Config::OutputConfig
parse_output(const std::string &name, const luabridge::LuaRef &t)
{
    Config::OutputConfig out;
    const char *n = name.c_str();

    if (t["scale"].isNumber())
    {
        const float scale = t["scale"].cast<float>().value();
        if (scale > 0)
            out.scale = scale;
        else
            wlr_log(WLR_ERROR, "outputs[%s].scale must be > 0", n);
    }

    if (t["transform"].isString())
    {
        const std::string tr = t["transform"].cast<std::string>().value();
        if (tr == "normal")
            out.rotation = 0;
        else if (tr == "90" || tr == "180" || tr == "270" || tr == "-1"
                 || tr == "-90" || tr == "-180" || tr == "-270")
            out.rotation = std::stoi(tr);
        else
            wlr_log(WLR_ERROR,
                    "outputs[%s].transform must be \"normal\", \"90\", "
                    "\"180\" or \"270\" or \"-1\", \"-90\", \"-180\" or "
                    "\"-270\", got '%s'",
                    n, tr.c_str());
    }

    if (const luabridge::LuaRef m = t["mode"]; m.isTable())
    {
        if (m["width"].isNumber() && m["height"].isNumber())
        {
            Config::OutputConfig::Mode mode;
            mode.width  = m["width"].cast<int>().value();
            mode.height = m["height"].cast<int>().value();
            if (m["refresh"].isNumber()) // Hz in Lua, mHz in wlroots
                mode.refresh = static_cast<int>(
                    std::lround(m["refresh"].cast<double>().value() * 1000));
            out.mode = mode;
        }
        else
            wlr_log(WLR_ERROR, "outputs[%s].mode needs a width and a height",
                    n);
    }

    const bool has_x = t["x"].isNumber(), has_y = t["y"].isNumber();
    if (has_x && has_y)
        out.position = Config::OutputConfig::Position{
            t["x"].cast<int>().value(), t["y"].cast<int>().value()};
    else if (has_x || has_y)
        wlr_log(WLR_ERROR, "outputs[%s] needs both x and y to be positioned",
                n);

    read_field(t, "enabled", out.enabled);

    read_field(t, "adaptive_sync", out.adaptive_sync);

    return out;
}

// The reverse of parse_output, so muwm.opt.outputs can be read back
static luabridge::LuaRef
output_to_table(lua_State *L, const Config::OutputConfig &o)
{
    luabridge::LuaRef t = luabridge::newTable(L);

    if (o.scale)
        t["scale"] = *o.scale;
    if (o.rotation)
        t["transform"] = *o.rotation == 0 ? std::string("normal")
                                          : std::to_string(*o.rotation);
    if (o.mode)
    {
        luabridge::LuaRef m = luabridge::newTable(L);
        m["width"]          = o.mode->width;
        m["height"]         = o.mode->height;
        if (o.mode->refresh)
            m["refresh"] = o.mode->refresh / 1000.0;
        t["mode"] = m;
    }
    if (o.position)
    {
        t["x"] = o.position->x;
        t["y"] = o.position->y;
    }
    if (o.enabled)
        t["enabled"] = *o.enabled;
    if (o.adaptive_sync)
        t["adaptive_sync"] = *o.adaptive_sync;

    return t;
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

set("Mod+Shift+Return", function() muwm.spawn("$TERMINAL") end)
set("Mod+Shift+c", muwm.quit)
set("Mod+Shift+q", muwm.win.kill)
set("Mod+j", muwm.win.focus_next)
set("Mod+k", muwm.win.focus_prev)
set("Mod+f", muwm.win.toggle_fullscreen)
set("Mod+m", muwm.win.toggle_maximize)
set("Mod+t", muwm.win.toggle_floating)
for i = 1, 4 do
    set("Mod+" .. i, function() muwm.workspace.show(i) end)
    set("Mod+Shift+" .. i, function() muwm.win.move_to_workspace(i) end)
end
)lua";
} // namespace

void
MuWM::init_lua()
{
    m_L = luaL_newstate();
    if (!m_L)
    {
        wlr_log(WLR_ERROR, "Failed to create the Lua state");
        return;
    }
    luaL_openlibs(m_L);

    // clang-format off
    luabridge::getGlobalNamespace(m_L)
        .beginNamespace("muwm")

            .beginClass<Config::Border>("BorderOptions")
                .addPropertyReadWrite("width", &Config::Border::width)
                .addPropertyReadWrite("smart", &Config::Border::smart)
                .addProperty("focused_color",
                        +[](const Config::Border* b) { return get_color(b->focused_color); },
                        +[](Config::Border* b, luabridge::LuaRef v) { set_color(b->focused_color, v); })
                .addProperty("unfocused_color",
                        +[](const Config::Border* b) { return get_color(b->unfocused_color); },
                        +[](Config::Border* b, luabridge::LuaRef v) { set_color(b->unfocused_color, v); })
                .addProperty("sticky_focused_color",
                        +[](const Config::Border* b) { return get_color(b->sticky_focused_color); },
                        +[](Config::Border* b, luabridge::LuaRef v) { set_color(b->sticky_focused_color, v); })
                .addProperty("sticky_unfocused_color",
                        +[](const Config::Border* b) { return get_color(b->sticky_unfocused_color); },
                        +[](Config::Border* b, luabridge::LuaRef v) { set_color(b->sticky_unfocused_color, v); })
            .endClass()

            .beginClass<Config::Gaps>("GapsOptions")
                .addPropertyReadWrite("smart", &Config::Gaps::smart)
                .addPropertyReadWrite("inner", &Config::Gaps::inner)
                .addPropertyReadWrite("outer", &Config::Gaps::outer)
            .endClass()

            .beginClass<Config::IPC>("IPCOptions")
                .addPropertyReadWrite("enabled", &Config::IPC::enabled)
                .addPropertyReadWrite("socket_path", &Config::IPC::socket_path)
            .endClass()

            .beginClass<Config::Titlebar::Icon>("TitlebarIconOptions")
                .addPropertyReadWrite("enabled", &Config::Titlebar::Icon::enabled)
                .addPropertyReadWrite("size", &Config::Titlebar::Icon::size)
                .addPropertyReadWrite("theme", &Config::Titlebar::Icon::theme)
                .addProperty("position",
                        +[](const Config::Titlebar::Icon* i) { return icon_position_to_string(i->position); },
                        +[](Config::Titlebar::Icon* i, luabridge::LuaRef v) { set_icon_position(i->position, v); })
            .endClass()

            .beginClass<Config::Titlebar>("TitlebarOptions")
                .addPropertyReadWrite("enabled", &Config::Titlebar::enabled)
                .addPropertyReadWrite("height", &Config::Titlebar::height)
                .addPropertyReadWrite("font_size", &Config::Titlebar::font_size)
                .addPropertyReadWrite("smart", &Config::Titlebar::smart)
                .addPropertyReadWrite("font_family", &Config::Titlebar::font_family)
                .addPropertyReadWrite("floating_only", &Config::Titlebar::floating_only)
                .addProperty("icon",
                        +[](const Config::Titlebar* t) { return const_cast<Config::Titlebar::Icon*>(&t->icon); },
                        +[](Config::Titlebar* t, luabridge::LuaRef v) {
                        if (!v.isTable()) return;
                        read_field(v, "enabled", t->icon.enabled);
                        read_field(v, "size", t->icon.size);
                        read_field(v, "theme", t->icon.theme);
                        set_icon_position(t->icon.position, v["position"]);
                        })
            .endClass()

            .beginClass<Config::Blur>("BlurOptions")
                .addPropertyReadWrite("enabled", &Config::Blur::enabled)
                .addPropertyReadWrite("radius", &Config::Blur::radius)
            .endClass()

            .beginClass<Config::Shadow>("ShadowOptions")
                .addPropertyReadWrite("enabled", &Config::Shadow::enabled)
                .addProperty("color",
                        +[](const Config::Shadow* s) { return get_color(s->color); },
                        +[](Config::Shadow* s, luabridge::LuaRef v) { set_color(s->color, v); })
                .addPropertyReadWrite("blur_radius", &Config::Shadow::blur_radius)
                .addPropertyReadWrite("offset_x", &Config::Shadow::offset_x)
                .addPropertyReadWrite("offset_y", &Config::Shadow::offset_y)
                .addPropertyReadWrite("floating_only", &Config::Shadow::floating_only)
            .endClass()

            .beginClass<Config::Opacity>("OpacityOptions")
                .addPropertyReadWrite("enabled", &Config::Opacity::enabled)
                .addPropertyReadWrite("focused", &Config::Opacity::focused)
                .addPropertyReadWrite("unfocused", &Config::Opacity::unfocused)
            .endClass()

            .beginClass<Config::Layout::MasterStack>("MasterStackLayoutOptions")
                .addPropertyReadWrite("master_ratio", &Config::Layout::MasterStack::master_ratio)
                .addProperty("master_count",
                        +[](const Config::Layout::MasterStack* m) { return m->master_count; },
                        +[](Config::Layout::MasterStack* m, int n) { set_master_count(*m, n); })
            .endClass()

            .beginClass<Config::Layout::Monocle>("MonocleLayoutOptions")
            .endClass()

            .beginClass<Config::Layout>("LayoutOptions")
                .addProperty("master_stack",
                        +[](const Config::Layout* l) { return const_cast<Config::Layout::MasterStack*>(&l->master_stack); },
                        +[](Config::Layout* l, luabridge::LuaRef t) {
                        read_master_stack(t, l->master_stack);
                        })
                .addProperty("monocle",
                        +[](const Config::Layout* l) { return const_cast<Config::Layout::Monocle*>(&l->monocle); })
            .endClass()

            .beginClass<Config::Workspace>("WorkspaceOptions")
                .addPropertyReadWrite("on_demand", &Config::Workspace::on_demand)
                // Read-only: assigning goes through muwm.opt.workspace, which
                // rejects an empty list
                .addProperty("names",
                        +[](const Config::Workspace* w) { return w->names; })
            .endClass()

            .beginClass<Config::Keyboard>("KeyboardOptions")
                .addPropertyReadWrite("repeat_rate",  &Config::Keyboard::repeat_rate)
                .addPropertyReadWrite("repeat_delay", &Config::Keyboard::repeat_delay)
                .addPropertyReadWrite("model",        &Config::Keyboard::model)
                .addPropertyReadWrite("variant",      &Config::Keyboard::variant)
                .addPropertyReadWrite("options",      &Config::Keyboard::options)
                .addPropertyReadWrite("options_file", &Config::Keyboard::options_file)
                .addPropertyReadWrite("layout",       &Config::Keyboard::layout)
            .endClass()

            .beginClass<Config::Mouse>("MouseOptions")
                .addPropertyReadWrite("accel_profile",  &Config::Mouse::accel_profile)
                .addPropertyReadWrite("left_handed",    &Config::Mouse::left_handed)
                .addPropertyReadWrite("natural_scroll", &Config::Mouse::natural_scroll)
                .addPropertyReadWrite("scroll_factor",  &Config::Mouse::scroll_factor)
                .addPropertyReadWrite("sensitivity",    &Config::Mouse::sensitivity)
                .addProperty("rotation",
                        +[](const Config::Mouse* m) { return m->rotation; },
                        +[](Config::Mouse* m, int deg) { m->rotation = normalize_rotation(deg); })
            .endClass()

            .beginClass<Config::Touchpad>("TouchpadOptions")
                .addPropertyReadWrite("drag_lock",      &Config::Touchpad::drag_lock)
                .addPropertyReadWrite("drag",           &Config::Touchpad::drag)
                .addPropertyReadWrite("tap_to_click",   &Config::Touchpad::tap_to_click)
                .addPropertyReadWrite("natural_scroll", &Config::Touchpad::natural_scroll)
                .addPropertyReadWrite("scroll_factor",  &Config::Touchpad::scroll_factor)
                .addPropertyReadWrite("sensitivity",    &Config::Touchpad::sensitivity)
                .addPropertyReadWrite("tap_button_map", &Config::Touchpad::tap_button_map)
                .addPropertyReadWrite("drag_3fg",       &Config::Touchpad::drag_3fg)
                .addPropertyReadWrite("disable_while_typing",  &Config::Touchpad::disable_while_typing)
                .addPropertyReadWrite("middle_emulation",      &Config::Touchpad::middle_emulation)
                .addPropertyReadWrite("accel_profile",  &Config::Touchpad::accel_profile)
            .endClass()

            .beginClass<Config::Cursor>("CursorOptions")
                .addPropertyReadWrite("theme", &Config::Cursor::theme)
                .addPropertyReadWrite("size",  &Config::Cursor::size)
            .endClass()

            .beginClass<Config>("Config")
                .addPropertyReadWrite("follow_moved_window", &Config::follow_moved_window)
                .addPropertyReadWrite("cursor_warp_on_output_switch", &Config::cursor_warp_on_output_switch)
                .addPropertyReadWrite("focus_follows_mouse", &Config::focus_follows_mouse)
                .addPropertyReadWrite("client_side_decorations", &Config::client_side_decorations)
                .addProperty("focus_on_activation",
                        +[](const Config* c) { return focus_on_activation_to_string(c->focus_on_activation); },
                        +[](Config* c, luabridge::LuaRef v) { set_focus_on_activation(*c, v); })
                .addProperty("default_layout",
                        +[](const Config* c) { return layout_to_string(c->default_layout); },
                        +[](Config* c, luabridge::LuaRef v) { set_default_layout(*c, v); })
                .addProperty("border",
                        +[](const Config* c) { return const_cast<Config::Border*>(&c->border); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "smart", c->border.smart);
                        read_field(t, "width", c->border.width);
                        set_color(c->border.focused_color,   t["focused_color"]);
                        set_color(c->border.unfocused_color, t["unfocused_color"]);
                        set_color(c->border.sticky_focused_color, t["sticky_focused_color"]);
                        set_color(c->border.sticky_unfocused_color, t["sticky_unfocused_color"]);
                        })

                .addProperty("titlebar",
                        +[](const Config* c) { return const_cast<Config::Titlebar*>(&c->titlebar); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "enabled", c->titlebar.enabled);
                        read_field(t, "height", c->titlebar.height);
                        read_field(t, "font_size", c->titlebar.font_size);
                        read_field(t, "smart", c->titlebar.smart);
                        read_field(t, "font_family", c->titlebar.font_family);
                        read_field(t, "floating_only", c->titlebar.floating_only);
                        const luabridge::LuaRef icon = t["icon"];
                        if (icon.isTable())
                        {
                            read_field(icon, "enabled", c->titlebar.icon.enabled);
                            read_field(icon, "size", c->titlebar.icon.size);
                            read_field(icon, "theme", c->titlebar.icon.theme);
                            if (!icon["position"].isNil())
                                set_icon_position(c->titlebar.icon.position, icon["position"]);
                        }
                        })

                .addProperty("ipc",
                        +[](const Config* c) { return const_cast<Config::IPC*>(&c->ipc); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "enabled", c->ipc.enabled);
                        read_field(t, "socket_path", c->ipc.socket_path);
                        })

                .addProperty("gaps",
                        +[](const Config* c) { return const_cast<Config::Gaps*>(&c->gaps); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "smart", c->gaps.smart);
                        read_field(t, "inner", c->gaps.inner);
                        read_field(t, "outer", c->gaps.outer);
                        })

                .addProperty("blur",
                        +[](const Config* c) { return const_cast<Config::Blur*>(&c->blur); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "enabled", c->blur.enabled);
                        read_field(t, "radius", c->blur.radius);
                        })

                .addProperty("shadow",
                        +[](const Config* c) { return const_cast<Config::Shadow*>(&c->shadow); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "enabled", c->shadow.enabled);
                        read_field(t, "blur_radius", c->shadow.blur_radius);
                        read_field(t, "offset_x", c->shadow.offset_x);
                        read_field(t, "offset_y", c->shadow.offset_y);
                        read_field(t, "floating_only", c->shadow.floating_only);
                        set_color(c->shadow.color, t["color"]);
                        })

                .addProperty("opacity",
                        +[](const Config* c) { return const_cast<Config::Opacity*>(&c->opacity); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "enabled", c->opacity.enabled);
                        read_field(t, "focused", c->opacity.focused);
                        read_field(t, "unfocused", c->opacity.unfocused);
                        })

                .addProperty("layout",
                        +[](const Config* c) { return const_cast<Config::Layout*>(&c->layout); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_master_stack(t["master_stack"], c->layout.master_stack);
                        })

                .addProperty("workspace",
                        +[](const Config* c) { return const_cast<Config::Workspace*>(&c->workspace); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "on_demand", c->workspace.on_demand);
                        if (t["names"].isTable())
                        {
                            // A Lua list: read it by position, up to the first gap
                            const luabridge::LuaRef names = t["names"];
                            std::vector<std::string> parsed;
                            for (int i = 1;; ++i)
                            {
                                const luabridge::LuaRef v = names[i];
                                if (v.isNil())
                                    break;
                                if (!v.isString())
                                {
                                    wlr_log(WLR_ERROR, "workspace.names: entry %d must be a string", i);
                                    continue;
                                }
                                parsed.push_back(v.cast<std::string>().value());
                            }

                            // The names are the workspaces, so there must be some
                            if (parsed.empty())
                                wlr_log(WLR_ERROR, "workspace.names: needs at least one name, keeping the current list");
                            else
                                c->workspace.names = std::move(parsed);
                        }
                        })

                .addProperty("cursor",
                        +[](const Config* c) { return const_cast<Config::Cursor*>(&c->cursor); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "theme", c->cursor.theme);
                        read_field(t, "size", c->cursor.size);
                        })

                .addProperty("keyboard",
                        +[](const Config* c) { return const_cast<Config::Keyboard*>(&c->keyboard); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "repeat_rate", c->keyboard.repeat_rate);
                        read_field(t, "repeat_delay", c->keyboard.repeat_delay);
                        read_field(t, "model", c->keyboard.model);
                        read_field(t, "layout", c->keyboard.layout);
                        read_field(t, "variant", c->keyboard.variant);
                        read_field(t, "options", c->keyboard.options);
                        read_field(t, "options_file", c->keyboard.options_file);
                        })

                .addProperty("mouse",
                        +[](const Config* c) { return const_cast<Config::Mouse*>(&c->mouse); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "accel_profile", c->mouse.accel_profile);
                        read_field(t, "left_handed", c->mouse.left_handed);
                        read_field(t, "natural_scroll", c->mouse.natural_scroll);
                        read_field(t, "scroll_factor", c->mouse.scroll_factor);
                        read_field(t, "sensitivity", c->mouse.sensitivity);
                        if (t["rotation"].isInstance<int>()) c->mouse.rotation = normalize_rotation(t["rotation"].cast<int>().value());
                        })

                // Assigning replaces every entry. Reading returns a copy, so
                // muwm.opt.outputs["eDP-1"] = {...} on its own has no effect
                .addProperty("outputs",
                        +[](const Config* c, lua_State* L) {
                        luabridge::LuaRef t = luabridge::newTable(L);
                        for (const auto &[name, o] : c->outputs)
                            t[name] = output_to_table(L, o);
                        return t;
                        },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        c->outputs.clear();
                        for (const auto &[key, value] : luabridge::pairs(t))
                        {
                            if (!key.isString() || !value.isTable())
                            {
                                wlr_log(WLR_ERROR, "muwm.opt.outputs: entries must be name = { ... }");
                                continue;
                            }
                            const std::string name = key.cast<std::string>().value();
                            c->outputs[name] = parse_output(name, value);
                        }
                        })

                .addProperty("touchpad",
                        +[](const Config* c) { return const_cast<Config::Touchpad*>(&c->touchpad); },
                        +[](Config* c, luabridge::LuaRef t) {
                        if (!t.isTable()) return;
                        read_field(t, "tap_to_click", c->touchpad.tap_to_click);
                        read_field(t, "drag", c->touchpad.drag);
                        read_field(t, "drag_lock", c->touchpad.drag_lock);
                        read_field(t, "natural_scroll", c->touchpad.natural_scroll);
                        read_field(t, "scroll_factor", c->touchpad.scroll_factor);
                        read_field(t, "sensitivity", c->touchpad.sensitivity);
                        read_field(t, "tap_button_map", c->touchpad.tap_button_map);
                        read_field(t, "drag_3fg", c->touchpad.drag_3fg);
                        read_field(t, "disable_while_typing", c->touchpad.disable_while_typing);
                        read_field(t, "middle_emulation", c->touchpad.middle_emulation);
                        read_field(t, "accel_profile", c->touchpad.accel_profile);
                        })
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
            .beginNamespace("output")
                .addFunction("focus", [this](const char* direction) {
                        focus_output(direction);
                        })
            .addFunction("focus_next", [this]() {
                    focus_next_output();
                })
            .addFunction("focus_prev", [this]() {
                    focus_prev_output();
                })
            .endNamespace()

            .beginNamespace("layout")
                .addFunction("set", [this](const std::string &name) {
                        set_layout(name);
                    })
                .addFunction("next", [this]() {
                        cycle_layout(1);
                    })
                .addFunction("prev", [this]() {
                        cycle_layout(-1);
                    })
            .endNamespace()

            .beginNamespace("win")
                .addFunction("kill", [this]() { kill_focused(); })
                .addFunction("move", [this](const char* direction) { move_focused(direction); })
                .addFunction("swap_master", [this]() { swap_master(); })
                .addFunction("toggle_fullscreen", [this]() { toggle_fullscreen(); })
                .addFunction("toggle_fake_fullscreen", [this]() { toggle_fake_fullscreen(); })
                .addFunction("toggle_maximize", [this]() { toggle_maximize(); })
                .addFunction("toggle_sticky", [this]() { toggle_sticky(); })
                // .addFunction("toggle_minimize", [this]() { toggle_minimize(); }) TODO
                .addFunction("toggle_floating", [this]() { toggle_floating(); })
                .addFunction("focus_next", [this]() { cycle_focus(1); })
                .addFunction("focus_prev", [this]() { cycle_focus(-1); })
                .addFunction("move_to_workspace", [this](int n) {
                        move_to_workspace(n);
                        })
                .addFunction("focus", [this](const char* direction) {
                        focus(direction);
                        })
            .endNamespace()
            .beginNamespace("workspace")
                .addFunction("show", [this](int n) {
                        if (n < 1) return;
                        if (Output *o = current_output())
                            o->show_workspace(n);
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

    lua_getglobal(m_L, "muwm");
    lua_pushstring(m_L, "opt");

    if (!luabridge::push(m_L, &config))
    {
        wlr_log(WLR_ERROR, "Failed to push config to Lua: %s",
                lua_tostring(m_L, -1));
    }

    lua_rawset(m_L, -3);
    lua_pop(m_L, 1); // pop muwm

    // Defaults. Anything bound in init.lua replaces these.
    if (luaL_dostring(m_L, default_keybindings) != 0)
    {
        wlr_log(WLR_ERROR, "Failed to set the default keybindings: %s",
                lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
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
        if (luaL_dofile(m_L, path.c_str()) != 0)
        {
            wlr_log(WLR_ERROR, "Failed to run %s: %s", path.c_str(),
                    lua_tostring(m_L, -1));
            lua_pop(m_L, 1);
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
    { static_cast<MuWM *>(data)->__do_reload(); }, this);
}

void
MuWM::__do_reload()
{
    m_reload_pending = false;

    m_keybindings.clear();
    m_event_dispatcher.clear();

    // Copy, to tell which output entries the reload changed
    const auto old_output_config = config.outputs;

    if (m_L)
    {
        lua_close(m_L);
        m_L = nullptr;
    }
    init_lua();

    apply_cursor_env();
    if (m_cursor)
        m_cursor->reload_theme();

    xkb_keymap_unref(m_keymap);
    m_keymap = nullptr;

    for (const auto &k : m_keyboards)
    {
        if (!k.get()->is_virtual())
        {
            k.get()->apply_config(config.keyboard);
        }
    }

    for (auto &p : m_pointers)
    {
        // Nested (Wayland backend) pointers aren't libinput devices
        if (!wlr_input_device_is_libinput(p->device()))
            continue;

        if (libinput_device *ldev = wlr_libinput_get_device_handle(p->device()))
            apply_input_device_config(ldev);
    }

    for (auto &o : m_outputs)
    {
        o->sync_workspaces();

        // Only touch an output whose entry was added, changed or removed, so
        // state set by other clients (e.g. kanshi) survives a reload
        const std::string &name = o->output()->name;
        const auto old_it       = old_output_config.find(name);
        const auto new_it       = config.outputs.find(name);
        const bool had          = old_it != old_output_config.end();
        const bool has          = new_it != config.outputs.end();

        if (had != has || (has && old_it->second != new_it->second))
        {
            // A removed entry falls back to the defaults
            o->apply_config(has ? new_it->second : Config::OutputConfig{});
        }

        for (auto &[n, ws] : o->workspaces())
            ws.arrange();
    }

    // Windows only refresh their shadow when their client commits, which a
    // reload that changes no sizes never triggers
    for (auto &t : m_toplevels)
    {
        t->update_shadow();
        t->update_blur();
        t->update_border();
        t->update_titlebar_title();
    }

    apply_blur();

    apply_server_decoration_mode();
    for (auto &d : m_decorations)
        d->apply();

    m_event_dispatcher.dispatch(EventType::ConfigReload);
}
