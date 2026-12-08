#include "MuWM.hpp"

#include "Keyboard.hpp"
#include "Mouse.hpp"
#include "Output.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"

#include <stdexcept>

extern "C"
{
#include <unistd.h>
}

MuWM::MuWM()
{
    init();
}

MuWM::~MuWM()
{
    m_new_output_listener.disconnect();
    m_new_xdg_toplevel_listener.disconnect();
    m_new_input_listener.disconnect();

    m_mouse.reset();
    wl_display_destroy_clients(m_display);
    // Destroys the remaining outputs, so the scene must still be alive
    wlr_backend_destroy(m_backend);
    wlr_scene_node_destroy(&m_scene->tree.node);
    wlr_output_layout_destroy(m_output_layout);
    wlr_allocator_destroy(m_allocator);
    wlr_renderer_destroy(m_renderer);
    wl_display_destroy(m_display);
}

void
MuWM::init()
{
    m_display = wl_display_create();
    if (!m_display)
    {
        throw std::runtime_error("Failed to create Wayland display");
    }

    m_event_loop = wl_display_get_event_loop(m_display);
    if (!m_event_loop)
    {
        throw std::runtime_error("Failed to get Wayland event loop");
    }

    m_backend = wlr_backend_autocreate(m_event_loop, nullptr);
    if (!m_backend)
    {
        throw std::runtime_error("Failed to create wlr_backend");
    }

    m_renderer = wlr_renderer_autocreate(m_backend);
    if (!m_renderer)
    {
        throw std::runtime_error("Failed to create wlr_renderer");
    }

    m_allocator = wlr_allocator_autocreate(m_backend, m_renderer);
    if (!m_allocator)
    {
        throw std::runtime_error("Failed to create wlr_allocator");
    }

    m_compositor = wlr_compositor_create(m_display, 6, m_renderer);
    if (!m_compositor)
    {
        throw std::runtime_error("Failed to create wlr_compositor");
    }

    wlr_subcompositor_create(m_display);
    wlr_data_device_manager_create(m_display);

    m_output_layout = wlr_output_layout_create(m_display);
    if (!m_output_layout)
    {
        throw std::runtime_error("Failed to create wlr_output_layout");
    }

    m_scene = wlr_scene_create();
    if (!m_scene)
    {
        throw std::runtime_error("Failed to create wlr_scene");
    }

    m_scene_output_layout
        = wlr_scene_attach_output_layout(m_scene, m_output_layout);
    if (!m_scene_output_layout)
    {
        throw std::runtime_error(
            "Failed to attach wlr_scene to wlr_output_layout");
    }

    m_xdg_shell = wlr_xdg_shell_create(m_display, 3);
    if (!m_xdg_shell)
    {
        throw std::runtime_error("Failed to create wlr_xdg_shell");
    }

    if (!wlr_renderer_init_wl_display(m_renderer, m_display))
    {
        throw std::runtime_error(
            "Failed to initialize wl_display for wlr_renderer");
    }

    const auto *socket = wl_display_add_socket_auto(m_display);
    if (!socket)
    {
        throw std::runtime_error("Failed to add socket to Wayland display");
    }

    m_socket_name = socket;

    setenv("WAYLAND_DISPLAY", socket, true);

    m_new_output_listener.connect(&m_backend->events.new_output, this,
                                  &MuWM::on_new_output);

    m_new_xdg_toplevel_listener.connect(&m_xdg_shell->events.new_toplevel, this,
                                        &MuWM::on_new_xdg_toplevel);

    m_seat = wlr_seat_create(m_display, "seat0");
    if (!m_seat)
    {
        throw std::runtime_error("Failed to create wlr_seat");
    }

    m_new_input_listener.connect(&m_backend->events.new_input, this,
                                 &MuWM::on_new_input_device);

    m_mouse = std::make_unique<Mouse>(*this);

    setup_keybindings();
}

void
MuWM::run()
{
    if (!wlr_backend_start(m_backend))
    {
        throw std::runtime_error("Failed to start wlr_backend");
    }

    // Clients are served once the event loop below is running
    spawn("kitty");
    wl_display_run(m_display);
}

void
MuWM::on_new_output(wlr_output *output)
{
    if (!wlr_output_init_render(output, m_allocator, m_renderer))
    {
        throw std::runtime_error("Failed to initialize output rendering");
    }

    auto new_output = std::make_unique<Output>(this, output);

    m_outputs.push_back(std::move(new_output));
}

void
MuWM::remove_output(Output *output)
{
    std::erase_if(m_outputs,
                  [output](const auto &o) { return o.get() == output; });
}

void
MuWM::remove_toplevel(Toplevel *toplevel)
{
    std::erase_if(m_toplevels,
                  [toplevel](const auto &o) { return o.get() == toplevel; });
}

void
MuWM::remove_keyboard(Keyboard *keyboard)
{
    std::erase_if(m_keyboards,
                  [keyboard](const auto &k) { return k.get() == keyboard; });
}

void
MuWM::on_new_xdg_toplevel(wlr_xdg_toplevel *xdg_toplevel)
{
    m_toplevels.push_back(std::make_unique<Toplevel>(*this, xdg_toplevel));
}

bool
MuWM::spawn(const std::string &cmd, const std::vector<std::string> &args)
{
    if (cmd.empty())
    {
        return false;
    }

    pid_t pid = ::fork();
    if (pid < 0)
    {
        return false;
    }

    if (pid == 0)
    {
        ::setsid();

        // Build the command string with arguments
        std::string command = cmd;
        for (const auto &arg : args)
        {
            command += " " + arg;
        }

        const char *shell  = "/bin/sh";
        const char *flag   = "-c";
        char *const argv[] = {
            const_cast<char *>(shell),
            const_cast<char *>(flag),
            const_cast<char *>(command.c_str()),
            nullptr,
        };

        ::execvp(shell, argv);
        ::_exit(127);
    }

    return true;
}

void
MuWM::on_new_input_device(wlr_input_device *device)
{
    if (device->type == WLR_INPUT_DEVICE_POINTER)
        wlr_cursor_attach_input_device(m_mouse->cursor, device);

    if (device->type == WLR_INPUT_DEVICE_KEYBOARD)
    {
        m_keyboards.push_back(std::make_unique<Keyboard>(*this, device));
    }

    wlr_seat_set_capabilities(m_seat, WL_SEAT_CAPABILITY_KEYBOARD
                                          | WL_SEAT_CAPABILITY_POINTER);
}

void
MuWM::focus(wlr_surface *surface)
{
    surface = wlr_surface_get_root_surface(surface);

    wlr_surface *old = m_seat->keyboard_state.focused_surface;
    if (old == surface)
        return;

    for (auto &t : m_toplevels)
    {
        if (t->xdg_toplevel->base->surface != surface)
            continue;

        if (t->workspace)
        {
            t->workspace->focused = t.get();
        }

        if (old)
        {
            if (auto *prev = wlr_xdg_toplevel_try_from_wlr_surface(old))
                wlr_xdg_toplevel_set_activated(prev, false);
        }

        wlr_scene_node_raise_to_top(&t->tree->node);
        wlr_xdg_toplevel_set_activated(t->xdg_toplevel, true);

        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
        {
            wlr_seat_keyboard_notify_enter(m_seat, surface, kb->keycodes,
                                           kb->num_keycodes, &kb->modifiers);
        }
        return;
    }
}

void
MuWM::clear_focus()
{
    if (wlr_surface *old = m_seat->keyboard_state.focused_surface)
        if (auto *prev = wlr_xdg_toplevel_try_from_wlr_surface(old))
            wlr_xdg_toplevel_set_activated(prev, false);

    wlr_seat_keyboard_notify_clear_focus(m_seat);
}

Output *
MuWM::current_output()
{
    wlr_output *under = wlr_output_layout_output_at(
        m_output_layout, m_mouse->cursor->x, m_mouse->cursor->y);

    for (auto &o : m_outputs)
        if (o->output == under)
            return o.get();

    return m_outputs.empty() ? nullptr : m_outputs.front().get();
}

void
MuWM::setup_keybindings()
{
    constexpr uint32_t mod   = WLR_MODIFIER_LOGO;
    constexpr uint32_t shift = WLR_MODIFIER_SHIFT;

    m_keybindings.add(mod, XKB_KEY_Return, [this] { spawn("kitty"); });
    m_keybindings.add(mod | shift, XKB_KEY_c,
                      [this] { wl_display_terminate(m_display); });
    m_keybindings.add(mod | shift, XKB_KEY_q, [this] { kill_focused(); });

    m_keybindings.add(mod, XKB_KEY_j, [this] { cycle_focus(1); });
    m_keybindings.add(mod, XKB_KEY_k, [this] { cycle_focus(-1); });

    for (int i = 0; i < 4; ++i)
    {
        m_keybindings.add(mod, XKB_KEY_1 + i, [this, i]
        {
            if (Output *o = current_output())
                o->show(i);
        });
    }
}

void
MuWM::kill_focused()
{
    if (wlr_surface *surface = m_seat->keyboard_state.focused_surface)
    {
        if (auto *toplevel = wlr_xdg_toplevel_try_from_wlr_surface(surface))
        {
            wlr_xdg_toplevel_send_close(toplevel);
        }
    }
}

void
MuWM::cycle_focus(int step)
{
    Output *o = current_output();
    if (!o)
        return;

    Workspace &ws   = o->workspaces[o->active];
    const int count = static_cast<int>(ws.toplevels.size());
    if (count == 0)
        return;

    const auto it     = std::ranges::find(ws.toplevels, ws.focused);
    const int current = it == ws.toplevels.end()
                            ? 0
                            : static_cast<int>(it - ws.toplevels.begin());

    Toplevel *next = ws.toplevels[(current + step + count) % count];
    focus(next->xdg_toplevel->base->surface);
}
