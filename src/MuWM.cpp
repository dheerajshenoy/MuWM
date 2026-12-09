#include "MuWM.hpp"

#include "Decoration.hpp"
#include "Keyboard.hpp"
#include "LayerSurface.hpp"
#include "Mouse.hpp"
#include "Output.hpp"
#include "Popup.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"

#include <csignal>

extern "C"
{
#include <unistd.h>
}

MuWM::MuWM() {}

MuWM::~MuWM()
{
    m_new_output_listener.disconnect();
    m_new_xdg_toplevel_listener.disconnect();
    m_new_input_listener.disconnect();
    m_selection_listener.disconnect();
    m_primary_selection_listener.disconnect();
    m_new_popup_listener.disconnect();
    m_new_decoration_listener.disconnect();

    // init() may have failed part way, so anything here can be null
    if (!m_display)
        return;

    wl_display_destroy_clients(m_display);

    m_mouse.reset(); // important to destroy the mouse before the seat, since it
                     // uses the seat

    // Destroys the remaining outputs, so the scene must still be alive
    if (m_backend)
        wlr_backend_destroy(m_backend);
    if (m_scene)
        wlr_scene_node_destroy(&m_scene->tree.node);
    if (m_output_layout)
        wlr_output_layout_destroy(m_output_layout);
    if (m_allocator)
        wlr_allocator_destroy(m_allocator);
    if (m_renderer)
        wlr_renderer_destroy(m_renderer);

    if (m_sigint)
        wl_event_source_remove(m_sigint);
    if (m_sigterm)
        wl_event_source_remove(m_sigterm);

    wl_display_destroy(m_display);
}

bool
MuWM::init()
{
    // Let the kernel reap spawned programs, so they don't linger as zombies
    ::signal(SIGCHLD, SIG_IGN);

    m_display = wl_display_create();
    if (!m_display)
    {
        wlr_log(WLR_ERROR, "Failed to create Wayland display");
        return false;
    }

    m_event_loop = wl_display_get_event_loop(m_display);
    if (!m_event_loop)
    {
        wlr_log(WLR_ERROR, "Failed to get Wayland event loop");
        return false;
    }

    auto quit = [](int, void *data)
    {
        wl_display_terminate(static_cast<wl_display *>(data));
        return 0;
    };

    m_sigint = wl_event_loop_add_signal(m_event_loop, SIGINT, quit, m_display);
    m_sigterm
        = wl_event_loop_add_signal(m_event_loop, SIGTERM, quit, m_display);

    m_backend = wlr_backend_autocreate(m_event_loop, nullptr);
    if (!m_backend)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_backend");
        return false;
    }

    m_renderer = wlr_renderer_autocreate(m_backend);
    if (!m_renderer)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_renderer");
        return false;
    }

    m_allocator = wlr_allocator_autocreate(m_backend, m_renderer);
    if (!m_allocator)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_allocator");
        return false;
    }

    m_compositor = wlr_compositor_create(m_display, 6, m_renderer);
    if (!m_compositor)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_compositor");
        return false;
    }

    wlr_subcompositor_create(m_display);
    wlr_data_device_manager_create(m_display);

    m_output_layout = wlr_output_layout_create(m_display);
    if (!m_output_layout)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_output_layout");
        return false;
    }

    m_scene = wlr_scene_create();
    if (!m_scene)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_scene");
        return false;
    }

    m_scene_output_layout
        = wlr_scene_attach_output_layout(m_scene, m_output_layout);
    if (!m_scene_output_layout)
    {
        wlr_log(WLR_ERROR, "Failed to attach wlr_scene to wlr_output_layout");
        return false;
    }

    m_xdg_shell = wlr_xdg_shell_create(m_display, 3);
    if (!m_xdg_shell)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_xdg_shell");
        return false;
    }

    auto *decorations = wlr_xdg_decoration_manager_v1_create(m_display);
    m_new_decoration_listener.connect(
        &decorations->events.new_toplevel_decoration, this,
        &MuWM::on_new_decoration);

    if (!wlr_renderer_init_wl_display(m_renderer, m_display))
    {
        wlr_log(WLR_ERROR, "Failed to initialize wl_display for wlr_renderer");
        return false;
    }

    const auto *socket = wl_display_add_socket_auto(m_display);
    if (!socket)
    {
        wlr_log(WLR_ERROR, "Failed to add socket to Wayland display");
        return false;
    }

    m_layer_shell = wlr_layer_shell_v1_create(m_display, 4);
    m_new_layer_surface_listener.connect(&m_layer_shell->events.new_surface,
                                         this, &MuWM::on_new_layer_surface);

    m_socket_name = socket;

    setenv("WAYLAND_DISPLAY", socket, true);
    setenv("XDG_SESSION_TYPE", "wayland", true);
    setenv("XDG_CURRENT_DESKTOP", "MuWM", true);
    setenv("XDG_SESSION_DESKTOP", "MuWM", true);
    setenv("MUWM_SOCKET", socket, true);

    m_new_output_listener.connect(&m_backend->events.new_output, this,
                                  &MuWM::on_new_output);

    m_new_xdg_toplevel_listener.connect(&m_xdg_shell->events.new_toplevel, this,
                                        &MuWM::on_new_xdg_toplevel);

    m_new_popup_listener.connect(&m_xdg_shell->events.new_popup, this,
                                 &MuWM::on_new_popup);

    m_seat = wlr_seat_create(m_display, "seat0");
    if (!m_seat)
    {
        wlr_log(WLR_ERROR, "Failed to create wlr_seat");
        return false;
    }

    m_new_input_listener.connect(&m_backend->events.new_input, this,
                                 &MuWM::on_new_input_device);

    wlr_primary_selection_v1_device_manager_create(m_display);

    m_selection_listener.connect(&m_seat->events.request_set_selection, this,
                                 &MuWM::on_request_set_selection);
    m_primary_selection_listener.connect(
        &m_seat->events.request_set_primary_selection, this,
        &MuWM::on_request_set_primary_selection);

    m_mouse = std::make_unique<Mouse>(*this);

    setup_keybindings();
    return true;
}

bool
MuWM::run()
{
    if (!wlr_backend_start(m_backend))
    {
        wlr_log(WLR_ERROR, "Failed to start wlr_backend");
        return false;
    }

    // Clients are served once the event loop below is running
    wl_display_run(m_display);
    return true;
}

void
MuWM::on_new_output(wlr_output *output)
{
    if (!wlr_output_init_render(output, m_allocator, m_renderer))
    {
        wlr_log(WLR_ERROR, "Failed to initialize output rendering");
        return;
    }

    auto new_output = std::make_unique<Output>(this, output);

    if (new_output->init())
    {
        m_outputs.push_back(std::move(new_output));
    }
}

void
MuWM::remove_decoration(Decoration *decoration)
{
    std::erase_if(m_decorations, [decoration](const auto &d)
    { return d.get() == decoration; });
}

void
MuWM::remove_output(Output *output)
{
    std::erase_if(m_outputs,
                  [output](const auto &o) { return o.get() == output; });
}

void
MuWM::remove_popup(Popup *popup)
{
    std::erase_if(m_popups,
                  [popup](const auto &p) { return p.get() == popup; });
}

void
MuWM::remove_layer_surface(LayerSurface *layer_surface)
{
    std::erase_if(m_layer_surfaces, [layer_surface](const auto &ls)
    { return ls.get() == layer_surface; });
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
        // An ignored signal survives exec, so give the program the default
        ::signal(SIGCHLD, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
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

    if (m_exclusive_layer
        && surface != m_exclusive_layer->layer_surface->surface)
        return;

    if (auto *layer = wlr_layer_surface_v1_try_from_wlr_surface(surface))
    {
        if (layer->current.keyboard_interactive
            == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE)
            return;

        if (old)
            if (auto *prev = wlr_xdg_toplevel_try_from_wlr_surface(old))
                wlr_xdg_toplevel_set_activated(prev, false);

        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
            wlr_seat_keyboard_notify_enter(m_seat, surface, kb->keycodes,
                                           kb->num_keycodes, &kb->modifiers);
        return;
    }

    for (auto &t : m_toplevels)
    {
        if (t->xdg_toplevel->base->surface != surface)
            continue;

        if (t->workspace)
        {
            t->workspace->focused = t.get();
        }

        if (auto *prev = old_toplevel())
            wlr_xdg_toplevel_set_activated(prev->xdg_toplevel, false);

        raise(*t);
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
    if (auto *prev = old_toplevel())
        wlr_xdg_toplevel_set_activated(prev->xdg_toplevel, false);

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

    m_keybindings.add(mod | shift, XKB_KEY_Return,
                      [this] { spawn("$TERMINAL"); });
    m_keybindings.add(mod | shift, XKB_KEY_c, [this] { quit(); });
    m_keybindings.add(mod | shift, XKB_KEY_q, [this] { kill_focused(); });

    m_keybindings.add(mod, XKB_KEY_j, [this] { cycle_focus(1); });
    m_keybindings.add(mod, XKB_KEY_k, [this] { cycle_focus(-1); });
    m_keybindings.add(mod, XKB_KEY_f, [this]
    {
        if (wlr_surface *s = m_seat->keyboard_state.focused_surface)
            if (Toplevel *t = toplevel_for(s))
                t->set_fullscreen(!t->xdg_toplevel->scheduled.fullscreen);
    });

    m_keybindings.add(mod, XKB_KEY_m, [this]
    {
        if (wlr_surface *s = m_seat->keyboard_state.focused_surface)
            if (Toplevel *t = toplevel_for(s))
                t->set_maximized(!t->xdg_toplevel->scheduled.maximized);
    });

    m_keybindings.add(mod, XKB_KEY_t, [this]
    {
        if (wlr_surface *s = m_seat->keyboard_state.focused_surface)
            if (Toplevel *t = toplevel_for(s))
                t->set_floating(!t->floating);
    });

    for (int i = 0; i < 4; ++i)
    {
        m_keybindings.add(mod, XKB_KEY_1 + i, [this, i]
        {
            if (Output *o = current_output())
                o->show(i);
        });

        m_keybindings.add(mod | shift, XKB_KEY_1 + i, [this, i]
        {
            if (wlr_surface *s = m_seat->keyboard_state.focused_surface)
                if (Toplevel *t = toplevel_for(s))
                    if (Output *o = t->workspace->output)
                        o->move_to_workspace(*t, i);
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

void
MuWM::on_request_set_selection(wlr_seat_request_set_selection_event *event)
{
    wlr_seat_set_selection(m_seat, event->source, event->serial);
}

void
MuWM::on_request_set_primary_selection(
    wlr_seat_request_set_primary_selection_event *event)
{
    wlr_seat_set_primary_selection(m_seat, event->source, event->serial);
}

void
MuWM::on_new_popup(wlr_xdg_popup *popup)
{
    m_popups.push_back(std::make_unique<Popup>(*this, popup));
}

bool
MuWM::is_dragging(Toplevel &t)
{
    wlr_surface *s = m_seat->pointer_state.focused_surface;
    return s && m_seat->pointer_state.button_count > 0 && toplevel_for(s) == &t;
}

Toplevel *
MuWM::toplevel_for(wlr_surface *surface)
{
    surface = wlr_surface_get_root_surface(surface);
    for (auto &t : m_toplevels)
        if (t->xdg_toplevel->base->surface == surface)
            return t.get();
    return nullptr;
}

void
MuWM::raise(Toplevel &toplevel)
{
    wlr_scene_node_raise_to_top(&toplevel.tree->node);

    for (auto &child : m_toplevels)
        if (child->xdg_toplevel->parent == toplevel.xdg_toplevel)
            raise(*child); // dialogs can have their own dialogs
}

void
MuWM::on_new_decoration(wlr_xdg_toplevel_decoration_v1 *decoration)
{
    m_decorations.push_back(std::make_unique<Decoration>(*this, decoration));
}

void
MuWM::quit()
{
    wl_display_terminate(m_display);
}

// Recursively collects a toplevel and all of its children into the given vector
void
MuWM::collect_family(Toplevel &root, std::vector<Toplevel *> &out)
{
    out.push_back(&root);

    for (auto &child : m_toplevels)
        if (child->xdg_toplevel->parent == root.xdg_toplevel)
            collect_family(*child, out);
}

void
MuWM::on_new_layer_surface(wlr_layer_surface_v1 *layer_surface)
{
    Output *out = nullptr;
    if (layer_surface->output)
        for (auto &o : m_outputs)
            if (o->output == layer_surface->output)
                out = o.get();
    if (!out)
        out = current_output();
    if (!out)
    {
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }

    auto ls = std::make_unique<LayerSurface>(*this, *out, layer_surface);
    if (!ls->scene_ls)
    {
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }
    m_layer_surfaces.push_back(std::move(ls));
}

void
MuWM::set_exclusive_layer(LayerSurface *ls)
{
    if (m_exclusive_layer == ls)
        return;
    m_exclusive_layer = ls;

    if (ls)
    {
        if (auto *prev = old_toplevel())
            wlr_xdg_toplevel_set_activated(prev->xdg_toplevel, false);
        wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat);
        if (kb)
            wlr_seat_keyboard_notify_enter(m_seat, ls->layer_surface->surface,
                                           kb->keycodes, kb->num_keycodes,
                                           &kb->modifiers);
        return;
    }

    // Released: give focus back to the workspace's window
    Output *o = current_output();
    if (o && o->workspaces[o->active].focused)
        focus(o->workspaces[o->active].focused->xdg_toplevel->base->surface);
    else
        clear_focus();
}

Toplevel *
MuWM::old_toplevel()
{
    wlr_surface *focused = m_seat->keyboard_state.focused_surface;
    return focused ? toplevel_for(focused) : nullptr;
}
