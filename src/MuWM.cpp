#include "MuWM.hpp"

#include "Cursor.hpp"
#include "Decoration.hpp"
#include "IdleInhibitor.hpp"
#include "Keyboard.hpp"
#include "LayerSurface.hpp"
#include "Output.hpp"
#include "Pointer.hpp"
#include "Popup.hpp"
#include "Toplevel.hpp"
#include "Unmanaged.hpp"
#include "Workspace.hpp"
#include "lua.hpp"
#include "nlohmann/json.hpp"
#include "util.hpp"

#include <algorithm>
#include <charconv>
#include <csignal>
#include <sys/wait.h>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <sys/socket.h>
#include <sys/un.h>

extern "C"
{
#include <unistd.h>
}

namespace
{

int
on_ipc_connection(int /*fd*/, unsigned int /*mask*/, void *data)
{
    auto *self = static_cast<MuWM *>(data);
    int client_fd
        = accept(self->ipc_server_fd(), nullptr, nullptr); // TODO: check errors
    if (client_fd < 0)
    {
        wlr_log(WLR_ERROR, "Failed to accept IPC connection: %s",
                strerror(errno));
        return 1;
    }

    char buf[1024];
    ssize_t n = read(client_fd, buf, sizeof(buf));
    if (n > 0)
    {
        auto reply      = self->ipc_handle_message(std::string(buf, n));
        std::string out = reply.dump(-1, ' ', false,
                                     nlohmann::json::error_handler_t::replace);
        out += "\n";
        send(client_fd, out.c_str(), out.size(), MSG_NOSIGNAL);
    }
    else if (n < 0)
    {
        wlr_log(WLR_ERROR, "Failed to read IPC message: %s", strerror(errno));
        close(client_fd);
        return 1;
    }
    else
    {
        close(client_fd);
        return 1;
    }

    close(client_fd);

    return 0;
}

wlr_direction
direction_from_string(const char *direction)
{
    if (strcmp(direction, "up") == 0)
        return WLR_DIRECTION_UP;
    else if (strcmp(direction, "down") == 0)
        return WLR_DIRECTION_DOWN;
    else if (strcmp(direction, "left") == 0)
        return WLR_DIRECTION_LEFT;
    else if (strcmp(direction, "right") == 0)
        return WLR_DIRECTION_RIGHT;
    else
        throw std::invalid_argument("Invalid direction: "
                                    + std::string(direction));
}

// Parses a whole non-negative number; nullopt for "", "2x", "-1" and so on
std::optional<int>
parse_index(const std::string &text)
{
    int value            = 0;
    const char *end      = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (text.empty() || ec != std::errc{} || ptr != end || value < 0)
        return std::nullopt;
    return value;
}

// Logs if a wlroots object could not be created, and says whether it exists
template <typename T>
bool
created(T *object, const char *name)
{
    if (!object)
        wlr_log(WLR_ERROR, "Failed to create %s", name);
    return object != nullptr;
}
} // namespace

MuWM::MuWM()
{
    init_commands();
    init_lua();
}

MuWM::~MuWM()
{
    m_shutting_down = true;
    m_event_dispatcher.dispatch(EventType::Shutdown);
    m_new_output_listener.disconnect();
    m_new_xdg_toplevel_listener.disconnect();
    m_new_input_listener.disconnect();
    m_selection_listener.disconnect();
    m_request_start_drag_listener.disconnect();
    m_start_drag_listener.disconnect();
    m_drag_destroy_listener.disconnect();
    m_primary_selection_listener.disconnect();
    m_new_popup_listener.disconnect();
    m_new_decoration_listener.disconnect();
    m_new_layer_surface_listener.disconnect();
    m_new_lock_listener.disconnect();
    m_lock_new_surface_listener.disconnect();
    m_lock_unlock_listener.disconnect();
    m_lock_destroy_listener.disconnect();
    m_session_active_listener.disconnect();
    m_toplevel_capture_listener.disconnect();
    m_xdg_activation_listener.disconnect();
    m_idle_inhibitor_listener.disconnect();
    m_workspace_commit_listener.disconnect();
    m_output_manager_apply_listener.disconnect();
    m_output_manager_test_listener.disconnect();
    m_output_power_set_mode_listener.disconnect();
    m_xdg_system_bell_ring_listener.disconnect();
    m_pointer_constraints_listener.disconnect();
    m_active_pointer_constraint_destroy_listener.disconnect();
    m_new_xdg_dialog_listener.disconnect();
    m_xdg_toplevel_icon_set_listener.disconnect();
    m_xdg_toplevel_tag_set_listener.disconnect();
    m_xdg_toplevel_tag_set_description_listener.disconnect();
    m_new_virtual_keyboard_listener.disconnect();
    m_new_virtual_pointer_listener.disconnect();
    m_new_keyboard_shortcuts_inhibit_listener.disconnect();

    xkb_keymap_unref(m_keymap);
    m_keybindings.clear();
    m_event_dispatcher.clear();
    if (m_L)
        lua_close(m_L);

    if (!m_display)
        return;

    wl_display_destroy_clients(m_display);

#ifdef WITH_XWAYLAND
    m_xwayland_surface_listener.disconnect();
    if (m_xwayland)
        wlr_xwayland_destroy(m_xwayland);
#endif

    m_cursor.reset(); // important to destroy the cursor before the seat, since
                      // it uses the seat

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

    unlink(m_socket_path.c_str());

    if (m_ipc_source)
        wl_event_source_remove(m_ipc_source);

    if (m_ipc_server_fd >= 0)
    {
        close(m_ipc_server_fd);
        m_ipc_server_fd = -1;
    }

    if (m_sigint)
        wl_event_source_remove(m_sigint);
    if (m_sigterm)
        wl_event_source_remove(m_sigterm);

    wl_display_destroy(m_display);
}

bool
MuWM::init()
{
    // SIGCHLD must stay at its default: an ignored signal survives exec, and
    // Xwayland (started by wlroots) needs to wait for its xkbcomp helper.
    // spawn() double-forks, so spawned programs never become zombies

    m_display = wl_display_create();
    if (!created(m_display, "Wayland display"))
        return false;

    m_pointer_gestures = wlr_pointer_gestures_v1_create(m_display);
    if (!created(m_pointer_gestures, "wlr_pointer_gestures_v1"))
        return false;

    m_keyboard_shortcuts_inhibit_manager
        = wlr_keyboard_shortcuts_inhibit_v1_create(m_display);
    if (!created(m_keyboard_shortcuts_inhibit_manager,
                 "wlr_keyboard_shortcuts_inhibit_v1"))
        return false;

    m_new_keyboard_shortcuts_inhibit_listener.connect(
        &m_keyboard_shortcuts_inhibit_manager->events.new_inhibitor, this,
        &MuWM::on_new_keyboard_shortcuts_inhibit);

    m_xdg_toplevel_icon_manager
        = wlr_xdg_toplevel_icon_manager_v1_create(m_display, 1);
    if (!created(m_xdg_toplevel_icon_manager,
                 "wlr_xdg_toplevel_icon_manager_v1"))
        return false;

    m_xdg_toplevel_icon_set_listener.connect(
        &m_xdg_toplevel_icon_manager->events.set_icon, this,
        &MuWM::on_xdg_toplevel_icon_set);

    m_xdg_toplevel_tag_manager
        = wlr_xdg_toplevel_tag_manager_v1_create(m_display, 1);
    if (!created(m_xdg_toplevel_tag_manager, "wlr_xdg_toplevel_tag_manager_v1"))
        return false;

    m_xdg_toplevel_tag_set_listener.connect(
        &m_xdg_toplevel_tag_manager->events.set_tag, this,
        &MuWM::on_xdg_toplevel_tag_set);

    m_xdg_toplevel_tag_set_description_listener.connect(
        &m_xdg_toplevel_tag_manager->events.set_description, this,
        &MuWM::on_xdg_toplevel_tag_set_description);

    m_xdg_wm_dialog = wlr_xdg_wm_dialog_v1_create(m_display, 1);
    if (!created(m_xdg_wm_dialog, "wlr_xdg_wm_dialog_v1"))
        return false;

    m_new_xdg_dialog_listener.connect(&m_xdg_wm_dialog->events.new_dialog, this,
                                      &MuWM::on_new_xdg_dialog);

    m_relative_pointer_manager
        = wlr_relative_pointer_manager_v1_create(m_display);
    if (!created(m_relative_pointer_manager, "wlr_relative_pointer_manager_v1"))
        return false;

    m_pointer_constraints = wlr_pointer_constraints_v1_create(m_display);

    if (!created(m_pointer_constraints, "wlr_pointer_constraints_v1"))
        return false;

    m_pointer_constraints_listener.connect(
        &m_pointer_constraints->events.new_constraint, this,
        &MuWM::on_new_pointer_constraint);

    auto *xdg_foreign_registry = wlr_xdg_foreign_registry_create(m_display);
    if (!created(xdg_foreign_registry, "wlr_xdg_foreign_registry"))
        return false;

    if (!created(wlr_xdg_foreign_v1_create(m_display, xdg_foreign_registry),
                 "wlr_xdg_foreign_v1")
        || !created(wlr_xdg_foreign_v2_create(m_display, xdg_foreign_registry),
                    "wlr_xdg_foreign_v2")
        || !created(wlr_single_pixel_buffer_manager_v1_create(m_display),
                    "wlr_single_pixel_buffer_manager_v1")
        || !created(wlr_alpha_modifier_v1_create(m_display),
                    "wlr_alpha_modifier_v1")
        || !created(wlr_export_dmabuf_manager_v1_create(m_display),
                    "wlr_export_dmabuf_manager_v1")
        || !created(wlr_ext_data_control_manager_v1_create(m_display, 1),
                    "wlr_ext_data_control_manager_v1")
        || !created(wlr_data_control_manager_v1_create(m_display),
                    "wlr_data_control_manager_v1"))
        return false;

    m_xdg_system_bell = wlr_xdg_system_bell_v1_create(m_display, 1);
    if (!created(m_xdg_system_bell, "wlr_xdg_system_bell_v1"))
        return false;

    m_xdg_system_bell_ring_listener.connect(
        &m_xdg_system_bell->events.ring, this, &MuWM::on_xdg_system_bell_ring);

    m_server_decoration_manager
        = wlr_server_decoration_manager_create(m_display);
    if (!created(m_server_decoration_manager, "wlr_server_decoration_manager"))
        return false;

    apply_server_decoration_mode();

    m_output_power_manager = wlr_output_power_manager_v1_create(m_display);
    if (!created(m_output_power_manager, "wlr_output_power_manager_v1"))
        return false;

    m_output_power_set_mode_listener.connect(
        &m_output_power_manager->events.set_mode, this,
        &MuWM::on_output_power_set_mode);

    if (!created(wlr_fixes_create(m_display, 1), "wlr_fixes"))
        return false;

    m_output_manager = wlr_output_manager_v1_create(m_display);
    if (!created(m_output_manager, "wlr_output_manager_v1"))
        return false;

    m_output_manager_apply_listener.connect(
        &m_output_manager->events.apply, this, &MuWM::on_output_manager_apply);
    m_output_manager_test_listener.connect(&m_output_manager->events.test, this,
                                           &MuWM::on_output_manager_test);

    m_workspace_manager = wlr_ext_workspace_manager_v1_create(m_display, 1);
    if (!created(m_workspace_manager, "wlr_ext_workspace_manager_v1"))
        return false;

    m_workspace_commit_listener.connect(&m_workspace_manager->events.commit,
                                        this, &MuWM::on_workspace_commit);

    m_virtual_keyboard_manager
        = wlr_virtual_keyboard_manager_v1_create(m_display);
    if (!created(m_virtual_keyboard_manager, "wlr_virtual_keyboard_manager_v1"))
        return false;

    m_new_virtual_keyboard_listener.connect(
        &m_virtual_keyboard_manager->events.new_virtual_keyboard, this,
        &MuWM::on_new_virtual_keyboard);

    m_virtual_pointer_manager
        = wlr_virtual_pointer_manager_v1_create(m_display);
    if (!created(m_virtual_pointer_manager, "wlr_virtual_pointer_manager_v1"))
        return false;

    m_new_virtual_pointer_listener.connect(
        &m_virtual_pointer_manager->events.new_virtual_pointer, this,
        &MuWM::on_new_virtual_pointer);

    if (!created(
            wlr_ext_output_image_capture_source_manager_v1_create(m_display, 1),
            "wlr_ext_output_image_capture_source_manager_v1")
        || !created(wlr_ext_image_copy_capture_manager_v1_create(m_display, 1),
                    "wlr_ext_image_copy_capture_manager_v1")
        || !created(wlr_viewporter_create(m_display), "wlr_viewporter")
        || !created(wlr_fractional_scale_manager_v1_create(m_display, 1),
                    "wlr_fractional_scale_manager_v1")
        || !created(wlr_subcompositor_create(m_display), "wlr_subcompositor")
        || !created(wlr_data_device_manager_create(m_display),
                    "wlr_data_device_manager")
        || !created(wlr_screencopy_manager_v1_create(m_display),
                    "wlr_screencopy_manager_v1")
        || !created(wlr_primary_selection_v1_device_manager_create(m_display),
                    "wlr_primary_selection_v1_device_manager"))
        return false;

    m_idle_inhibit_manager = wlr_idle_inhibit_v1_create(m_display);
    if (!created(m_idle_inhibit_manager, "wlr_idle_inhibit_manager_v1"))
        return false;

    m_idle_inhibitor_listener.connect(
        &m_idle_inhibit_manager->events.new_inhibitor, this,
        &MuWM::on_new_idle_inhibitor);

    m_idle_notifier = wlr_idle_notifier_v1_create(m_display);
    if (!created(m_idle_notifier, "wlr_idle_notifier_v1"))
        return false;

    m_foreign_toplevel_list
        = wlr_ext_foreign_toplevel_list_v1_create(m_display, 1);
    if (!created(m_foreign_toplevel_list, "wlr_ext_foreign_toplevel_list_v1"))
        return false;

    auto *mgr = wlr_ext_foreign_toplevel_image_capture_source_manager_v1_create(
        m_display, 1);
    if (!created(mgr,
                 "wlr_ext_foreign_toplevel_image_capture_source_manager_v1"))
        return false;

    m_toplevel_capture_listener.connect(&mgr->events.new_request, this,
                                        &MuWM::on_toplevel_capture_request);

    m_xdg_activation = wlr_xdg_activation_v1_create(m_display);

    m_xdg_activation_listener.connect(
        &m_xdg_activation->events.request_activate, this,
        &MuWM::on_xdg_activation_request);

    m_foreign_toplevel_manager
        = wlr_foreign_toplevel_manager_v1_create(m_display);
    if (!created(m_foreign_toplevel_manager, "wlr_foreign_toplevel_manager_v1"))
        return false;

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

    m_backend = wlr_backend_autocreate(m_event_loop, &m_session);
    if (!created(m_backend, "wlr_backend"))
        return false;

    if (!created(wlr_presentation_create(m_display, m_backend, 2),
                 "wlr_presentation"))
        return false;

#ifdef WITH_SCENEFX
    m_renderer = fx_renderer_create(m_backend);
#else
    m_renderer = wlr_renderer_autocreate(m_backend);
#endif
    if (!created(m_renderer, "wlr_renderer"))
        return false;

    m_allocator = wlr_allocator_autocreate(m_backend, m_renderer);
    if (!created(m_allocator, "wlr_allocator"))
        return false;

    m_compositor = wlr_compositor_create(m_display, 6, m_renderer);
    if (!created(m_compositor, "wlr_compositor"))
        return false;

    m_output_layout = wlr_output_layout_create(m_display);
    if (!created(m_output_layout, "wlr_output_layout"))
        return false;

    if (!created(wlr_xdg_output_manager_v1_create(m_display, m_output_layout),
                 "wlr_xdg_output_manager_v1"))
        return false;

    m_scene = wlr_scene_create();
    if (!created(m_scene, "wlr_scene"))
        return false;

    apply_blur();

#ifdef WITH_XWAYLAND
    // TODO: Make lazy configurable
    m_xwayland = wlr_xwayland_create(m_display, m_compositor, true);
    if (!created(m_xwayland, "wlr_xwayland"))
        return false;

    m_xwayland_surface_listener.connect(&m_xwayland->events.new_surface, this,
                                        &MuWM::on_xwayland_surface);
    setenv("DISPLAY", m_xwayland->display_name, true);
#endif

    m_drag_icon_tree = wlr_scene_tree_create(&m_scene->tree);
    if (!created(m_drag_icon_tree, "drag icon scene tree"))
        return false;

    m_scene_output_layout
        = wlr_scene_attach_output_layout(m_scene, m_output_layout);
    if (!m_scene_output_layout)
    {
        wlr_log(WLR_ERROR, "Failed to attach wlr_scene to wlr_output_layout");
        return false;
    }

    auto *gcm = wlr_gamma_control_manager_v1_create(m_display);
    if (!created(gcm, "wlr_gamma_control_manager_v1"))
        return false;

    wlr_scene_set_gamma_control_manager_v1(m_scene, gcm);

    m_xdg_shell = wlr_xdg_shell_create(m_display, 7);
    if (!created(m_xdg_shell, "wlr_xdg_shell"))
        return false;

    auto *decorations = wlr_xdg_decoration_manager_v1_create(m_display);
    m_new_decoration_listener.connect(
        &decorations->events.new_toplevel_decoration, this,
        &MuWM::on_new_decoration);

    if (!wlr_renderer_init_wl_display(m_renderer, m_display))
    {
        wlr_log(WLR_ERROR, "Failed to initialize wl_display for wlr_renderer");
        return false;
    }

    if (m_renderer->features.timeline && m_backend->features.timeline)
    {
        if (auto drm_fd = wlr_renderer_get_drm_fd(m_renderer); drm_fd >= 0)
            m_linux_drm_syncobj_manager
                = wlr_linux_drm_syncobj_manager_v1_create(m_display, 1, drm_fd);
    }

    const auto *socket = wl_display_add_socket_auto(m_display);
    if (!socket)
    {
        wlr_log(WLR_ERROR, "Failed to add socket to Wayland display");
        return false;
    }

    m_socket_name = socket;

    if (config.ipc.socket_path.empty())
        m_socket_path = std::string(getenv("XDG_RUNTIME_DIR")) + "/muwm-"
                        + socket + ".sock";
    else
        m_socket_path = config.ipc.socket_path;

    setenv("WAYLAND_DISPLAY", socket, true);
    setenv("XDG_SESSION_TYPE", "wayland", true);
    setenv("XDG_CURRENT_DESKTOP", "MuWM", true);
    setenv("XDG_SESSION_DESKTOP", "MuWM", true);
    setenv("MUWM_SOCKET", m_socket_path.c_str(), true);

    if (config.ipc.enabled)
    {
        if (!init_ipc())
        {
            wlr_log(WLR_ERROR, "Failed to initialize IPC server");
        }
    }

    apply_cursor_env();

    // Launch dbus-update-activation-environment to propagate WAYLAND_DISPLAY
    // and XDG_CURRENT_DESKTOP to systemd user services, so that they can use
    // the wayland socket and know that they are running under MuWM. This is
    // needed for example for the notification daemon to work, since it is a
    // systemd user service and needs to know the wayland socket to connect to.
    if (m_session)
    {
        // NOTE: Only when we own the session: nested, this would hijack the
        // parent session's services.
        spawn("dbus-update-activation-environment --systemd WAYLAND_DISPLAY "
              "XDG_CURRENT_DESKTOP");
    }

    m_layer_shell = wlr_layer_shell_v1_create(m_display, 5);
    m_new_layer_surface_listener.connect(&m_layer_shell->events.new_surface,
                                         this, &MuWM::on_new_layer_surface);
    m_new_output_listener.connect(&m_backend->events.new_output, this,
                                  &MuWM::on_new_output);

    m_new_xdg_toplevel_listener.connect(&m_xdg_shell->events.new_toplevel, this,
                                        &MuWM::on_new_xdg_toplevel);

    m_new_popup_listener.connect(&m_xdg_shell->events.new_popup, this,
                                 &MuWM::on_new_popup);

    m_seat = wlr_seat_create(m_display, "seat0");
    if (!created(m_seat, "wlr_seat"))
        return false;

#ifdef WITH_XWAYLAND
    wlr_xwayland_set_seat(m_xwayland, m_seat);
#endif

    m_new_input_listener.connect(&m_backend->events.new_input, this,
                                 &MuWM::on_new_input_device);

    m_selection_listener.connect(&m_seat->events.request_set_selection, this,
                                 &MuWM::on_request_set_selection);
    m_request_start_drag_listener.connect(&m_seat->events.request_start_drag,
                                          this, &MuWM::on_request_start_drag);
    m_start_drag_listener.connect(&m_seat->events.start_drag, this,
                                  &MuWM::on_start_drag);

    m_primary_selection_listener.connect(
        &m_seat->events.request_set_primary_selection, this,
        &MuWM::on_request_set_primary_selection);

    m_cursor = std::make_unique<Cursor>(*this);

    m_lock_manager = wlr_session_lock_manager_v1_create(m_display);

    m_new_lock_listener.connect(&m_lock_manager->events.new_lock, this,
                                &MuWM::on_new_lock);

    if (m_session)
        m_session_active_listener.connect(&m_session->events.active, this,
                                          &MuWM::on_session_active);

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

    wl_event_loop_add_idle(m_event_loop, [](void *data) {
        static_cast<MuWM *>(data)->m_event_dispatcher.dispatch(
            EventType::Startup);
    }, this);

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
        Output *o = new_output.get();
        m_outputs.push_back(std::move(new_output));
        adopt_orphans(*o);
    }

    update_output_configuration();
}

void
MuWM::remove_decoration(Decoration *decoration)
{
    std::erase_if(m_decorations, [decoration](const auto &d)
    { return d.get() == decoration; });
}

void
MuWM::remove_idle_inhibitor(IdleInhibitor *inhibitor)
{
    std::erase_if(m_idle_inhibitors,
                  [inhibitor](const auto &i) { return i.get() == inhibitor; });
    update_idle_inhibit();
}

void
MuWM::remove_output(Output *output)
{
    if (m_current_output == output)
        m_current_output = nullptr;

    std::erase_if(m_outputs,
                  [output](const auto &o) { return o.get() == output; });

    update_output_configuration();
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
MuWM::remove_pointer(Pointer *pointer)
{
    std::erase_if(m_pointers,
                  [pointer](const auto &p) { return p.get() == pointer; });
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
        // Fork again and let this process exit: the program is then adopted
        // by init, which reaps it, so we never have to wait for it
        if (::fork() != 0)
            ::_exit(0);

        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        ::setsid();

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

    // The intermediate child exits at once
    ::waitpid(pid, nullptr, 0);
    return true;
}

void
MuWM::on_new_input_device(wlr_input_device *device)
{
    if (device->type == WLR_INPUT_DEVICE_POINTER)
    {
        wlr_cursor_attach_input_device(m_cursor->cursor(), device);
        m_pointers.push_back(std::make_unique<Pointer>(*this, device));
    }

    if (device->type == WLR_INPUT_DEVICE_KEYBOARD)
    {
        m_keyboards.push_back(std::make_unique<Keyboard>(*this, device));
        // After a VT switch the keyboards are new devices: restore focus
        refocus(); // no-op when there is nothing to focus
    }

    wlr_seat_set_capabilities(m_seat, WL_SEAT_CAPABILITY_KEYBOARD
                                          | WL_SEAT_CAPABILITY_POINTER);

    if (!wlr_input_device_is_libinput(device))
        return;

    libinput_device *ldev = wlr_libinput_get_device_handle(device);
    if (!ldev)
        return;

    apply_input_device_config(ldev);
}

void
MuWM::apply_input_device_config(libinput_device *ldev)
{

    const bool is_touchpad
        = libinput_device_config_tap_get_finger_count(ldev) > 0;

    const auto &accel_profile = is_touchpad ? config.touchpad.accel_profile
                                            : config.mouse.accel_profile;
    const float sensitivity
        = is_touchpad ? config.touchpad.sensitivity : config.mouse.sensitivity;
    const bool natural_scroll = is_touchpad ? config.touchpad.natural_scroll
                                            : config.mouse.natural_scroll;

    if (is_touchpad)
    {
        libinput_device_config_tap_set_enabled(
            ldev, config.touchpad.tap_to_click ? LIBINPUT_CONFIG_TAP_ENABLED
                                               : LIBINPUT_CONFIG_TAP_DISABLED);

        libinput_device_config_tap_set_drag_lock_enabled(
            ldev, config.touchpad.drag_lock
                      ? LIBINPUT_CONFIG_DRAG_LOCK_ENABLED
                      : LIBINPUT_CONFIG_DRAG_LOCK_DISABLED);

        libinput_device_config_tap_set_drag_enabled(
            ldev, config.touchpad.drag ? LIBINPUT_CONFIG_DRAG_ENABLED
                                       : LIBINPUT_CONFIG_DRAG_DISABLED);

        libinput_config_3fg_drag_state drag3fg_state;

        if (config.touchpad.drag_3fg == 0)
            drag3fg_state = LIBINPUT_CONFIG_3FG_DRAG_DISABLED;
        else if (config.touchpad.drag_3fg == 1)
            drag3fg_state = LIBINPUT_CONFIG_3FG_DRAG_ENABLED_3FG;
        else
            drag3fg_state = LIBINPUT_CONFIG_3FG_DRAG_ENABLED_4FG;

        libinput_device_config_3fg_drag_set_enabled(ldev, drag3fg_state);

        libinput_device_config_tap_set_button_map(
            ldev, config.touchpad.tap_button_map == "lrm"
                      ? LIBINPUT_CONFIG_TAP_MAP_LRM
                      : LIBINPUT_CONFIG_TAP_MAP_LMR);

        if (libinput_device_config_dwt_is_available(ldev))
            libinput_device_config_dwt_set_enabled(
                ldev, config.touchpad.disable_while_typing
                          ? LIBINPUT_CONFIG_DWT_ENABLED
                          : LIBINPUT_CONFIG_DWT_DISABLED);

        if (libinput_device_config_middle_emulation_is_available(ldev))
            libinput_device_config_middle_emulation_set_enabled(
                ldev, config.touchpad.middle_emulation
                          ? LIBINPUT_CONFIG_MIDDLE_EMULATION_ENABLED
                          : LIBINPUT_CONFIG_MIDDLE_EMULATION_DISABLED);
    }
    else
    {
        if (libinput_device_config_rotation_is_available(ldev))
            libinput_device_config_rotation_set_angle(ldev,
                                                      config.mouse.rotation);
    }

    if (libinput_device_config_scroll_has_natural_scroll(ldev))
        libinput_device_config_scroll_set_natural_scroll_enabled(
            ldev, natural_scroll ? 1 : 0);

    if (libinput_device_config_left_handed_is_available(ldev))
        libinput_device_config_left_handed_set(
            ldev, config.mouse.left_handed ? 1 : 0);

    if (libinput_device_config_accel_is_available(ldev))
    {
        if (!accel_profile.empty())
        {
            libinput_config_accel_profile profile
                = LIBINPUT_CONFIG_ACCEL_PROFILE_NONE;

            if (accel_profile == "flat")
                profile = LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT;
            else if (accel_profile == "adaptive")
                profile = LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE;
            else if (accel_profile == "custom")
                profile = LIBINPUT_CONFIG_ACCEL_PROFILE_CUSTOM;

            if (profile != LIBINPUT_CONFIG_ACCEL_PROFILE_NONE)
                libinput_device_config_accel_set_profile(ldev, profile);
        }

        // libinput expects a speed in [-1, 1], 0 being the device default
        libinput_device_config_accel_set_speed(
            ldev, std::clamp(static_cast<double>(sensitivity), -1.0, 1.0));
    }
}

void
MuWM::focus(Output *output)
{
    // An exclusive layer surface refuses focus for every window, so don't move
    // the pointer to an output we can't focus
    if (m_locked || m_exclusive_layer || !output || !output->output()->enabled)
        return;

    m_current_output = output;

    // An output without windows takes the keyboard away from the previous one
    Toplevel *t = output->current_workspace().focused();
    if (t)
        focus(t);
    else
        clear_focus();

    if (!config.cursor_warp_on_output_switch)
        return;

    // Land on the focused window so the pointer is not over a different one;
    // an output without windows gets its centre
    wlr_box box;
    if (t)
    {
        int x = 0, y = 0;
        wlr_scene_node_coords(&t->tree()->node, &x, &y);
        const wlr_box &g = t->geometry();
        box              = wlr_box{x, y, g.width, g.height};
    }
    else
    {
        wlr_output_layout_get_box(m_output_layout, output->output(), &box);
    }

    wlr_cursor_warp(m_cursor->cursor(), nullptr, box.x + box.width / 2.0,
                    box.y + box.height / 2.0);
    // A warp only moves the pointer, so update what is under it and its shape
    m_cursor->process_motion(now_ms());
}

void
MuWM::focus(Toplevel *t)
{
    if (m_locked || !t->workspace())
        return;

    if (m_exclusive_layer
        && t->surface() != m_exclusive_layer->layer_surface()->surface)
        return;

    auto o           = t->workspace()->output();
    m_current_output = o;

    if (int n = o->number_of(*t->workspace()); n > 0)
    {
        o->show_workspace(n);
    }

    focus(t->surface());
}

void
MuWM::focus(const char *direction)
{
    if (m_locked || !direction)
        return;

    Output *o = current_output();
    if (!o)
        return;

    Workspace &ws     = o->current_workspace();
    wlr_direction dir = direction_from_string(direction);

    Toplevel *focused = ws.focused();

    if (!focused && !ws.toplevels().empty())
        focused = ws.toplevels().front();

    Toplevel *next = focused ? ws.find_adjacent(*focused, dir) : nullptr;
    if (next)
        focus(next);
    else
        focus_output(direction);
}

void
MuWM::focus_output(const char *direction)
{
    if (m_locked || !direction)
        return;

    Output *o = current_output();
    if (!o)
        return;

    Output *next = nullptr;

    next = o->find_adjacent(direction_from_string(direction));

    if (next)
        focus(next);
}

void
MuWM::focus(wlr_surface *surface)
{
    if (m_locked)
        return;

    // Popups (of windows or layer surfaces) focus their root parent
    surface = window_surface(surface);

    if (Toplevel *t = toplevel_for(surface))
    {
        if (auto *mc = t->modal_child())
        {
            surface = mc->surface();
        }
    }

    wlr_surface *old = m_seat->keyboard_state.focused_surface;
    if (old == surface)
        return;

    if (m_exclusive_layer
        && surface != m_exclusive_layer->layer_surface()->surface)
        return;

    if (auto *layer = wlr_layer_surface_v1_try_from_wlr_surface(surface))
    {
        if (layer->current.keyboard_interactive
            == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE)
            return;

        if (old)
            if (Toplevel *prev = toplevel_for(old))
                set_activated(prev, false);

        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
            wlr_seat_keyboard_notify_enter(m_seat, surface, kb->keycodes,
                                           kb->num_keycodes, &kb->modifiers);
        return;
    }

    if (Toplevel *t = toplevel_for(surface))
    {
        if (t->workspace())
        {
            t->workspace()->set_focused(t);
        }

        if (auto *prev = focused_toplevel())
            set_activated(prev, false);

        raise(*t);

        t->set_urgent(false);

        set_activated(t, true);

        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
        {
            wlr_seat_keyboard_notify_enter(m_seat, surface, kb->keycodes,
                                           kb->num_keycodes, &kb->modifiers);
        }
    }
}

void
MuWM::clear_focus()
{
    if (auto *prev = focused_toplevel())
        set_activated(prev, false);

    wlr_seat_keyboard_notify_clear_focus(m_seat);
}

Output *
MuWM::current_output()
{
    if (m_current_output && m_current_output->output()->enabled)
        return m_current_output;

    return output_under_cursor();
}

Output *
MuWM::output_under_cursor()
{
    wlr_output *under = wlr_output_layout_output_at(
        m_output_layout, m_cursor->cursor()->x, m_cursor->cursor()->y);

    for (auto &o : m_outputs)
        if (o->output() == under && o->output()->enabled)
            return o.get();

    // The pointer is on no output, or on a disabled one
    for (auto &o : m_outputs)
        if (o->output()->enabled)
            return o.get();

    return m_outputs.empty() ? nullptr : m_outputs.front().get();
}

void
MuWM::init_commands()
{
    auto toplevel_in_focus = [this]() -> Toplevel *
    {
        wlr_surface *s = m_seat->keyboard_state.focused_surface;
        return s ? toplevel_for(s) : nullptr;
    };

    m_commands.add({"spawn", [this](const std::string &arg)
    {
        if (arg.empty())
            wlr_log(WLR_ERROR, "spawn needs a command");
        else
            spawn(arg);
    }, "Run a shell command: spawn <command>"});

    m_commands.add({"quit", [this](const std::string &) { quit(); },
                    "Exit the compositor"});
    m_commands.add({"reload", [this](const std::string &) { reload(); },
                    "Reload init.lua"});
    m_commands.add({"kill", [this](const std::string &) { kill_focused(); },
                    "Close the focused window"});
    m_commands.add({"focus-next", [this](const std::string &)
    { cycle_focus(1); }, "Focus the next window"});
    m_commands.add({"focus-prev", [this](const std::string &)
    { cycle_focus(-1); }, "Focus the previous window"});

    m_commands.add({"toggle-fullscreen",
                    [toplevel_in_focus](const std::string &)
    {
        if (Toplevel *t = toplevel_in_focus())
            t->set_fullscreen(!t->is_fullscreen());
    }, "Toggle fullscreen on the focused window"});

    m_commands.add({"toggle-maximize", [toplevel_in_focus](const std::string &)
    {
        if (Toplevel *t = toplevel_in_focus())
            t->set_maximized(!t->maximized());
    }, "Toggle maximize on the focused window"});

    m_commands.add({"toggle-floating", [toplevel_in_focus](const std::string &)
    {
        if (Toplevel *t = toplevel_in_focus())
            t->set_floating(!t->floating());
    }, "Toggle floating on the focused window"});

    // Workspaces are numbered from 1 in commands and in the config file
    m_commands.add({"workspace", [this](const std::string &arg)
    {
        const auto n = parse_index(arg);
        if (!n || *n == 0)
        {
            wlr_log(WLR_ERROR, "workspace needs a number, got '%s'",
                    arg.c_str());
            return;
        }
        if (Output *o = current_output())
            o->show_workspace(*n);
    }, "Show a workspace: workspace <number>"});

    m_commands.add({"move-to-workspace",
                    [toplevel_in_focus](const std::string &arg)
    {
        const auto n = parse_index(arg);
        if (!n || *n == 0)
        {
            wlr_log(WLR_ERROR, "move-to-workspace needs a number, got '%s'",
                    arg.c_str());
            return;
        }
        if (Toplevel *t = toplevel_in_focus())
            if (t->workspace() && t->workspace()->output())
                t->workspace()->output()->move_to_workspace(*t, *n);
    }, "Move the focused window: move-to-workspace <number>"});
}

void
MuWM::kill_focused()
{
    if (Toplevel *t = focused_toplevel())
        t->close();
}

void
MuWM::move_focused(const char *direction)
{
    if (!direction)
        return;

    Output *o = current_output();
    if (!o)
        return;

    wlr_direction dir = direction_from_string(direction);
    Workspace &ws     = o->current_workspace();
    ws.move_focused(dir);
}

void
MuWM::swap_master()
{
    Output *o = current_output();
    if (!o)
        return;

    Workspace &ws = o->current_workspace();

    if (ws.layout() != LayoutType::MasterStack)
        return;

    auto tiled_windows = ws.tiled_toplevels();
    if (tiled_windows.size() < 2)
        return;

    Toplevel *focused = ws.focused();
    if (!focused)
        return;

    if (focused == tiled_windows.front())
        return;

    // A floating, maximized or fullscreen window can't become the master
    if (std::ranges::find(tiled_windows, focused) == tiled_windows.end())
        return;

    // Swap the two slots in the workspace's own list, not in the local copy
    ws.swap_toplevels(*tiled_windows.front(), *focused);

    ws.arrange();
}

void
MuWM::cycle_focus(int step)
{
    Output *o = current_output();
    if (!o)
        return;

    Workspace &ws   = o->current_workspace();
    const int count = static_cast<int>(ws.toplevels().size());
    if (count == 0)
        return;

    const auto it     = std::ranges::find(ws.toplevels(), ws.focused());
    const int current = it == ws.toplevels().end()
                            ? 0
                            : static_cast<int>(it - ws.toplevels().begin());

    Toplevel *next = ws.toplevels()[(current + step + count) % count];
    focus(next);
}

void
MuWM::on_request_set_selection(wlr_seat_request_set_selection_event *event)
{
    wlr_seat_set_selection(m_seat, event->source, event->serial);
}

void
MuWM::on_request_start_drag(wlr_seat_request_start_drag_event *event)
{
    bool valid = wlr_seat_validate_pointer_grab_serial(m_seat, event->origin,
                                                       event->serial);

    if (valid)
    {
        wlr_seat_start_pointer_drag(m_seat, event->drag, event->serial);
    }
    else
    {
        wlr_data_source_destroy(event->drag->source);
    }
}

void
MuWM::on_start_drag(wlr_drag *drag)
{
    m_drag_destroy_listener.connect(&drag->events.destroy, this,
                                    &MuWM::on_drag_destroy);
    if (!drag->icon)
        return;

    if (!wlr_scene_drag_icon_create(m_drag_icon_tree, drag->icon))
    {
        wlr_log(WLR_ERROR, "Failed to create drag icon scene node");
        return;
    }

    wlr_scene_node_raise_to_top(&m_drag_icon_tree->node);
    wlr_scene_node_set_position(&m_drag_icon_tree->node,
                                static_cast<int>(m_cursor->cursor()->x),
                                static_cast<int>(m_cursor->cursor()->y));
}

void
MuWM::on_drag_destroy(wlr_drag * /*drag*/)
{
    m_drag_destroy_listener.disconnect();
    m_cursor->process_motion(now_ms());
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
    return static_cast<Toplevel *>(surface->data);
}

wlr_surface *
MuWM::window_surface(wlr_surface *surface)
{
    surface = wlr_surface_get_root_surface(surface);

    while (auto *popup = wlr_xdg_popup_try_from_wlr_surface(surface))
    {
        if (!popup->parent)
            break;
        surface = wlr_surface_get_root_surface(popup->parent);
    }

    return surface;
}

Output *
MuWM::output_for(wlr_output *output)
{
    for (auto &o : m_outputs)
        if (o->output() == output)
            return o.get();
    return nullptr;
}

LayerSurface *
MuWM::layer_surface_for(wlr_surface *surface)
{
    surface = wlr_surface_get_root_surface(surface);
    for (auto &ls : m_layer_surfaces)
        if (ls->layer_surface()->surface == surface)
            return ls.get();
    return nullptr;
}

void
MuWM::raise(Toplevel &toplevel)
{
    wlr_scene_node_raise_to_top(&toplevel.tree()->node);

    for (auto &child : m_toplevels)
        if (child->parent() == &toplevel)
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
    if (m_display)
        wl_display_terminate(m_display);
}

// Recursively collects a toplevel and all of its children into the given
// vector
void
MuWM::collect_family(Toplevel &root, std::vector<Toplevel *> &out)
{
    out.push_back(&root);

    for (auto &child : m_toplevels)
        if (child->parent() == &root)
            collect_family(*child, out);
}

void
MuWM::on_new_layer_surface(wlr_layer_surface_v1 *layer_surface)
{
    Output *out = nullptr;
    if (layer_surface->output)
        for (auto &o : m_outputs)
            if (o->output() == layer_surface->output)
                out = o.get();
    if (!out)
        out = current_output();
    if (!out)
    {
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }

    auto ls = std::make_unique<LayerSurface>(*this, *out, layer_surface);
    if (!ls->scene_ls())
    {
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }
    m_layer_surfaces.push_back(std::move(ls));
}

void
MuWM::on_xwayland_surface(wlr_xwayland_surface *xsurface)
{
#ifdef WITH_XWAYLAND
    // Menus, tooltips and dropdowns position themselves: don't tile them
    if (xsurface->override_redirect)
    {
        m_unmanaged.push_back(std::make_unique<Unmanaged>(*this, xsurface));
        return;
    }
    m_toplevels.push_back(std::make_unique<Toplevel>(*this, xsurface));
#endif
}

void
MuWM::remove_unmanaged(Unmanaged *u)
{
    std::erase_if(m_unmanaged, [u](const auto &p) { return p.get() == u; });
}

void
MuWM::set_exclusive_layer(LayerSurface *ls)
{
    if (m_exclusive_layer == ls)
        return;

    m_exclusive_layer = ls;

    if (m_locked)
        return;

    if (ls)
    {
        if (auto *prev = focused_toplevel())
        {
            set_activated(prev, false);
        }
        wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat);
        if (kb)
            wlr_seat_keyboard_notify_enter(m_seat, ls->layer_surface()->surface,
                                           kb->keycodes, kb->num_keycodes,
                                           &kb->modifiers);
        return;
    }

    // Released: give focus back to the workspace's window
    if (Output *o = current_output())
    {
        Workspace &ws = o->current_workspace();
        if (Toplevel *t = ws.focused())
            focus(t);
    }
    else
        clear_focus();
}

Toplevel *
MuWM::focused_toplevel()
{
    wlr_surface *focused = m_seat->keyboard_state.focused_surface;
    return focused ? toplevel_for(focused) : nullptr;
}

void
MuWM::on_new_lock(wlr_session_lock_v1 *lock)
{
    // someone is already locking
    if (m_lock)
    {
        wlr_session_lock_v1_destroy(lock);
        return;
    }
    m_lock = lock;

    if (!m_lock_tree)
        m_lock_tree = wlr_scene_tree_create(&m_scene->tree);
    wlr_scene_node_raise_to_top(
        &m_lock_tree->node); // above every output's layer trees

    // Black rect per output, so outputs without a lock surface are still
    // covered
    for (auto &o : m_outputs)
    {
        wlr_box box;
        wlr_output_layout_get_box(m_output_layout, o->output(), &box);
        float black[4] = {0, 0, 0, 1};
        auto *r
            = wlr_scene_rect_create(m_lock_tree, box.width, box.height, black);
        wlr_scene_node_set_position(&r->node, box.x, box.y);
    }

    m_locked = true;
    update_idle_inhibit();

    clear_focus();
    m_lock_new_surface_listener.connect(&lock->events.new_surface, this,
                                        &MuWM::on_lock_new_surface);
    m_lock_unlock_listener.connect(&lock->events.unlock, this,
                                   &MuWM::on_lock_unlock);
    m_lock_destroy_listener.connect(&lock->events.destroy, this,
                                    &MuWM::on_lock_destroy);

    wlr_session_lock_v1_send_locked(lock);
}

namespace
{
// Follows one lock surface: focuses it on map, deletes itself on destroy
struct LockSurfaceHook
{
    Listener<LockSurfaceHook> map, destroy;
};
} // namespace

void
MuWM::on_lock_new_surface(wlr_session_lock_surface_v1 *ls)
{
    auto it = std::ranges::find_if(m_outputs, [ls](const auto &o)
    { return o->output() == ls->output; });
    if (it == m_outputs.end() || !m_lock_tree)
        return;
    Output *o = it->get();

    wlr_box box;
    wlr_output_layout_get_box(m_output_layout, ls->output, &box);

    wlr_session_lock_surface_v1_configure(ls, box.width, box.height);
    auto *tree = wlr_scene_subsurface_tree_create(m_lock_tree, ls->surface);
    wlr_scene_node_set_position(&tree->node, box.x, box.y);

    // Give it the keyboard once it maps (not through focus(), which is
    // disabled while locked). Prefer the surface on the current output.
    auto *hook = new LockSurfaceHook;
    hook->map.connect(&ls->surface->events.map, hook,
                      [this, ls, o](LockSurfaceHook *, void *)
    {
        if (m_seat->keyboard_state.focused_surface && o != current_output())
            return;
        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
            wlr_seat_keyboard_notify_enter(m_seat, ls->surface, kb->keycodes,
                                           kb->num_keycodes, &kb->modifiers);
    });
    hook->destroy.connect(&ls->events.destroy, hook,
                          [](LockSurfaceHook *h, void *) { delete h; });
}

void
MuWM::focus_lock_surface(wlr_surface *surface)
{
    if (!m_locked || !surface
        || !wlr_session_lock_surface_v1_try_from_wlr_surface(surface)
        || m_seat->keyboard_state.focused_surface == surface)
        return;

    if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
        wlr_seat_keyboard_notify_enter(m_seat, surface, kb->keycodes,
                                       kb->num_keycodes, &kb->modifiers);
}

void
MuWM::on_lock_unlock(void *)
{
    m_locked = false; // only a real unlock clears this
    update_idle_inhibit();
    wlr_scene_node_destroy(&m_lock_tree->node);
    m_lock_tree = nullptr;

    // restore focus: an exclusive layer surface still owns the keyboard
    if (m_exclusive_layer)
    {
        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
            wlr_seat_keyboard_notify_enter(
                m_seat, m_exclusive_layer->layer_surface()->surface,
                kb->keycodes, kb->num_keycodes, &kb->modifiers);
        return;
    }

    Output *o = current_output();
    if (o && o->current_workspace().focused())
        focus(o->current_workspace().focused());
    else
        clear_focus();
}

void
MuWM::on_lock_destroy(void *)
{
    m_lock = nullptr;
    m_lock_new_surface_listener.disconnect();
    m_lock_unlock_listener.disconnect();
    m_lock_destroy_listener.disconnect();
}

void
MuWM::change_vt(int vt)
{
    if (m_session)
        wlr_session_change_vt(m_session, vt);
}

void
MuWM::on_session_active(void *)
{
    if (!m_session->active)
    {
        // Deactivated: release held state so nothing sticks
        m_cursor->end_grab();

        wlr_seat_pointer_clear_focus(m_seat);
        return;
    }
    // Reactivated: outputs come back by themselves, but force a repaint
    for (auto &o : m_outputs)
        wlr_output_schedule_frame(o->output());

    // The outputs may have come back with a different mode
    for (auto &o : m_outputs)
        o->arrange_layers();

    // Input devices are re-created after this, see on_new_input_device()
    refocus();
}

void
MuWM::refocus()
{
    wlr_surface *target = nullptr;

    if (m_locked)
    {
        if (m_lock)
        {
            wlr_session_lock_surface_v1 *ls;
            wl_list_for_each(ls, &m_lock->surfaces, link)
            {
                if (ls->surface->mapped)
                {
                    target = ls->surface;
                    break;
                }
            }
        }

        wlr_seat_keyboard_notify_clear_focus(m_seat);
        if (target)
            if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_seat))
                wlr_seat_keyboard_notify_enter(m_seat, target, kb->keycodes,
                                               kb->num_keycodes,
                                               &kb->modifiers);
        return;
    }

    if (m_exclusive_layer)
        target = m_exclusive_layer->layer_surface()->surface;
    else if (Output *o = current_output())
        if (Toplevel *t = o->current_workspace().focused())
            target = t->surface();

    if (!target)
        return;

    // Leave then enter, so the client sees the new keyboard and keymap
    clear_focus();
    focus(target);
}

// Windows left behind when the last output went away rejoin their workspace
void
MuWM::adopt_orphans(Output &output)
{
    bool adopted = false;
    for (auto &t : m_toplevels)
    {
        if (t->workspace() || t->orphan_workspace() < 1)
            continue;

        // If the window is sticky, it goes to the active workspace. Otherwise,
        // it goes to the workspace it was on before the output went away.
        const int dest     = t->is_sticky() ? output.active_workspace()
                                            : t->orphan_workspace();
        Workspace *dest_ws = output.get_or_create_workspace(dest);
        if (!dest_ws)
            continue;

        Workspace &ws = *dest_ws;
        t->set_orphan_workspace(-1);
        ws.add(*t);
        ws.set_focused(t.get());
        adopted = true;
    }

    if (!adopted)
        return;

    for (auto &[n, ws] : output.workspaces())
        ws.arrange();
    refocus();
}

void
MuWM::toggle_fullscreen()
{
    if (Toplevel *t = focused_toplevel())
        t->set_fullscreen(!t->is_fullscreen());
}

void
MuWM::toggle_fake_fullscreen()
{
    if (Toplevel *t = focused_toplevel())
        t->set_fake_fullscreen(!t->fake_fullscreen());
}

void
MuWM::toggle_maximize()
{
    if (Toplevel *t = focused_toplevel())
        t->set_maximized(!t->maximized());
}

void
MuWM::toggle_sticky()
{
    if (Toplevel *t = focused_toplevel())
    {
        while (Toplevel *p = t->parent())
            t = p;
        t->set_sticky(!t->sticky());
    }
}

void
MuWM::toggle_floating()
{
    if (Toplevel *t = focused_toplevel())
        t->set_floating(!t->floating());
}

void
MuWM::move_to_workspace(int n)
{
    if (n < 1)
        return;
    wlr_surface *s = m_seat->keyboard_state.focused_surface;
    Toplevel *t    = s ? toplevel_for(s) : nullptr;
    if (t && t->workspace() && t->workspace()->output())
        t->workspace()->output()->move_to_workspace(*t, n);
}

void
MuWM::on_toplevel_capture_request(
    wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request *req)
{
    auto *t = static_cast<Toplevel *>(req->toplevel_handle->data);
    if (!t)
        return;

    if (!t->capture_source())
        t->set_capture_source(
            wlr_ext_image_capture_source_v1_create_with_scene_node(
                &t->surface_tree()->node, wl_display_get_event_loop(m_display),
                m_allocator, m_renderer));
    if (!t->capture_source())
        return;

    wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request_accept(
        req, t->capture_source());
}

void
MuWM::set_activated(Toplevel *toplevel, bool activated)
{
    toplevel->activate(activated);
    if (toplevel->toplevel_handle()) // null while unmapped
        wlr_foreign_toplevel_handle_v1_set_activated(
            toplevel->toplevel_handle(), activated);
}

void
MuWM::focus_next_output()
{
    Output *o = current_output();
    if (!o)
        return;

    auto it
        = std::find_if(m_outputs.begin(), m_outputs.end(),
                       [o](const auto &output) { return output.get() == o; });

    if (it == m_outputs.end())
        return;

    // Skip disabled outputs, stopping if we get back to where we started
    do
    {
        ++it;
        if (it == m_outputs.end())
            it = m_outputs.begin();
    } while (it->get() != o && !(*it)->output()->enabled);

    focus(it->get());
}

void
MuWM::focus_prev_output()
{
    Output *o = current_output();
    if (!o)
        return;

    auto it
        = std::find_if(m_outputs.begin(), m_outputs.end(),
                       [o](const auto &output) { return output.get() == o; });

    if (it == m_outputs.end())
        return;

    // Skip disabled outputs, stopping if we get back to where we started
    do
    {
        if (it == m_outputs.begin())
            it = m_outputs.end();
        --it;
    } while (it->get() != o && !(*it)->output()->enabled);

    focus(it->get());
}

void
MuWM::on_xdg_activation_request(
    wlr_xdg_activation_v1_request_activate_event *event)
{
    if (!event->surface)
        return;

    if (Toplevel *t = toplevel_for(event->surface))
    {
        if (focused_toplevel() == t)
            return;

        switch (config.focus_on_activation)
        {
            case FocusOnActivation::Focus:
                focus(t);
                break;

            case FocusOnActivation::Urgent:
                t->set_urgent(true);
                break;

            case FocusOnActivation::Smart:
                // Focus the window if its workspace is shown on any output,
                // otherwise only mark it urgent
                if (t->workspace() && t->workspace()->output())
                {
                    Output *o = t->workspace()->output();
                    if (&o->current_workspace() == t->workspace())
                        focus(t);
                    else
                        t->set_urgent(true);
                }
                break;

            case FocusOnActivation::None:
                break;
        }
    }
}

void
MuWM::on_new_idle_inhibitor(wlr_idle_inhibitor_v1 *inhibitor)
{
    m_idle_inhibitors.push_back(
        std::make_unique<IdleInhibitor>(*this, inhibitor));
    update_idle_inhibit();
}

void
MuWM::update_idle_inhibit()
{
    wlr_idle_notifier_v1_set_inhibited(m_idle_notifier,
                                       std::ranges::any_of(m_idle_inhibitors,
                                                           [this](const auto &i)
    { return idle_inhibitor_active(*i); }));
}

bool
MuWM::idle_inhibitor_active(IdleInhibitor &inhibitor)
{
    if (m_locked)
        return false;

    // If the toplevel is on a workspace that is not currently shown, the
    // inhibitor is not active.
    if (Toplevel *t = toplevel_for(inhibitor.inhibitor()->surface))
    {
        int _x, _y;
        return wlr_scene_node_coords(&t->surface_tree()->node, &_x, &_y);
    }

    // If the layer surface is on an output that is not currently shown, the
    // inhibitor is not active.
    if (LayerSurface *ls = layer_surface_for(inhibitor.inhibitor()->surface))
    {
        if (ls->scene_ls())
        {
            int _x, _y;
            return wlr_scene_node_coords(&ls->scene_ls()->tree->node, &_x, &_y);
        }
        else
            return false;
    }

    return false;
}

void
MuWM::on_workspace_commit(wlr_ext_workspace_v1_commit_event *event)
{
    // A client batches its requests and sends them together on commit.
    // Only activate is advertised, so the other types are ignored.
    wlr_ext_workspace_v1_request *request;
    wl_list_for_each(request, event->requests, link)
    {
        if (request->type != WLR_EXT_WORKSPACE_V1_REQUEST_ACTIVATE)
            continue;

        // NULL if the workspace was destroyed after the client sent this
        wlr_ext_workspace_handle_v1 *handle = request->activate.workspace;
        if (!handle || !handle->data)
            continue;

        auto *ws = static_cast<Workspace *>(handle->data);
        if (!ws->output())
            continue;

        if (int n = ws->output()->number_of(*ws); n > 0)
            ws->output()->show_workspace(n);
    }
}

void
MuWM::on_output_manager_apply(wlr_output_configuration_v1 *config)
{
    bool ok    = false;
    size_t len = 0;
    std::vector<Output *> disabled_outputs;

    if (auto *test_state
        = wlr_output_configuration_v1_build_state(config, &len))
    {
        ok = wlr_backend_test(m_backend, test_state, len)
             && wlr_backend_commit(m_backend, test_state, len);

        for (size_t i = 0; i < len; ++i)
            wlr_output_state_finish(&test_state[i].base);
        free(test_state);
    }

    if (ok)
    {
        wlr_output_configuration_head_v1 *head = nullptr;
        wl_list_for_each(head, &config->heads, link)
        {
            Output *o = output_for(head->state.output);
            if (!head->state.enabled)
            {
                if (o)
                    disabled_outputs.push_back(o);
                continue;
            }

            if (!o)
                continue;

            auto *layout_output_layout
                = wlr_output_layout_add(m_output_layout, head->state.output,
                                        head->state.x, head->state.y);
            if (layout_output_layout)
            {
                o->set_layout_output(layout_output_layout);
                o->arrange_layers();
            }
        }
    }

    if (ok)
        wlr_output_configuration_v1_send_succeeded(config);
    else
        wlr_output_configuration_v1_send_failed(config);

    wlr_output_configuration_v1_destroy(config);

    // Windows left on a disabled output would be out of reach. Do this after
    // the loop above, so the target is already placed in the layout
    bool moved = false;
    for (auto *o : disabled_outputs)
    {
        Output *target = o->find_other();
        if (!target)
            continue;

        o->evacuate(target);
        for (auto &[n, ws] : target->workspaces())
            ws.arrange();
        moved = true;
    }

    if (moved)
        refocus();

    update_output_configuration();
}

void
MuWM::on_output_manager_test(wlr_output_configuration_v1 *config)
{
    bool ok    = false;
    size_t len = 0;
    if (auto *test_state
        = wlr_output_configuration_v1_build_state(config, &len))
    {
        ok = wlr_backend_test(m_backend, test_state, len);

        for (size_t i = 0; i < len; ++i)
            wlr_output_state_finish(&test_state[i].base);
        free(test_state);
    }

    if (ok)
        wlr_output_configuration_v1_send_succeeded(config);
    else
        wlr_output_configuration_v1_send_failed(config);

    wlr_output_configuration_v1_destroy(config);
}

void
MuWM::update_output_configuration()
{
    wlr_output_configuration_v1 *config = wlr_output_configuration_v1_create();
    if (!config)
        return;

    for (auto &output : m_outputs)
    {
        wlr_output_configuration_head_v1 *head
            = wlr_output_configuration_head_v1_create(config, output->output());
        if (!head)
            continue;

        head->state.x = output->layout_output()->x;
        head->state.y = output->layout_output()->y;
    }

    wlr_output_manager_v1_set_configuration(m_output_manager, config);
}

void
MuWM::on_output_power_set_mode(wlr_output_power_v1_set_mode_event *event)
{
    wlr_output_state state;
    wlr_output_state_init(&state);

    wlr_output_state_set_enabled(&state,
                                 event->mode == ZWLR_OUTPUT_POWER_V1_MODE_ON);

    wlr_output_commit_state(event->output, &state);
    wlr_output_state_finish(&state);
}

// Clients draw their own cursor and read these to pick the theme and size.
// Only programs started afterwards see a change
void
MuWM::apply_cursor_env()
{
    std::string vars = "XCURSOR_SIZE";
    setenv("XCURSOR_SIZE", std::to_string(config.cursor.size).c_str(), true);

    if (config.cursor.theme.empty())
    {
        unsetenv("XCURSOR_THEME");
    }
    else
    {
        setenv("XCURSOR_THEME", config.cursor.theme.c_str(), true);
        vars += " XCURSOR_THEME";
    }

    // NOTE: Only when we own the session, like the call in init()
    if (m_session)
        spawn("dbus-update-activation-environment --systemd " + vars);
}

// The blur radius is a property of the whole scene in scenefx, not of a window
void
MuWM::apply_blur()
{
#ifdef WITH_SCENEFX
    if (m_scene)
        wlr_scene_set_blur_radius(m_scene, config.blur.radius);
#endif
}

void
MuWM::apply_server_decoration_mode()
{
    if (!m_server_decoration_manager)
        return;

    // Also sends the new default to clients that are already connected
    wlr_server_decoration_manager_set_default_mode(
        m_server_decoration_manager,
        config.client_side_decorations
            ? WLR_SERVER_DECORATION_MANAGER_MODE_CLIENT
            : WLR_SERVER_DECORATION_MANAGER_MODE_SERVER);
}

uint32_t
MuWM::now_ms() const
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void
MuWM::on_xdg_system_bell_ring(wlr_xdg_system_bell_v1_ring_event *event)
{
    if (event->surface)
    {
        if (Toplevel *t = toplevel_for(event->surface))
        {
            if (focused_toplevel() == t)
                return;

            t->set_urgent(true);
        }
    }
}

void
MuWM::on_new_pointer_constraint(wlr_pointer_constraint_v1 *constraint)
{
    // Otherwise it is activated when its surface gets pointer focus
    if (constraint->surface == m_seat->pointer_state.focused_surface)
        set_active_pointer_constraint(constraint);
}

void
MuWM::on_active_pointer_constraint_destroy(
    wlr_pointer_constraint_v1 * /*constraint*/)
{
    m_active_pointer_constraint = nullptr;
    m_active_pointer_constraint_destroy_listener.disconnect();
}

void
MuWM::set_active_pointer_constraint(wlr_pointer_constraint_v1 *next)
{
    if (next == m_active_pointer_constraint)
        return;

    if (m_active_pointer_constraint)
    {
        m_active_pointer_constraint_destroy_listener.disconnect();
        wlr_pointer_constraint_v1_send_deactivated(m_active_pointer_constraint);
    }

    m_active_pointer_constraint = next;

    if (next)
    {
        m_active_pointer_constraint_destroy_listener.connect(
            &next->events.destroy, this,
            &MuWM::on_active_pointer_constraint_destroy);
        wlr_pointer_constraint_v1_send_activated(next);
    }
}

void
MuWM::set_layout(const std::string &name)
{
    Output *o = current_output();
    if (!o)
        return;

    const auto layout = util::layout_from_string(name);
    if (!layout)
        throw std::invalid_argument("Unknown layout name: " + name);

    o->current_workspace().set_layout(*layout);
}

void
MuWM::cycle_layout(int direction)
{
    Output *o = current_output();
    if (!o)
        return;

    Workspace &ws = o->current_workspace();

    int current_index = static_cast<int>(ws.layout());
    int layout_count  = static_cast<int>(LayoutType::COUNT);

    int next_index = (current_index + direction + layout_count) % layout_count;

    ws.set_layout(static_cast<LayoutType>(next_index));
}

void
MuWM::on_new_xdg_dialog(wlr_xdg_dialog_v1 * /*dialog*/)
{
    // TODO: Handle xdg-dialogs (e.g., modal dialogs) if needed
}

void
MuWM::on_xdg_toplevel_icon_set(
    wlr_xdg_toplevel_icon_manager_v1_set_icon_event *event)
{
    if (Toplevel *t = toplevel_for(event->toplevel->base->surface))
    {
        t->set_icon(event->icon);
    }
}

void
MuWM::on_xdg_toplevel_tag_set(
    wlr_xdg_toplevel_tag_manager_v1_set_tag_event *event)
{
    if (Toplevel *t = toplevel_for(event->toplevel->base->surface))
    {
        t->set_tag(event->tag);
    }
}

void
MuWM::on_xdg_toplevel_tag_set_description(
    wlr_xdg_toplevel_tag_manager_v1_set_description_event *event)
{
    if (Toplevel *t = toplevel_for(event->toplevel->base->surface))
    {
        t->set_description(event->description);
    }
}

void
MuWM::on_new_virtual_keyboard(wlr_virtual_keyboard_v1 *keyboard)
{
    m_keyboards.push_back(
        std::make_unique<Keyboard>(*this, &keyboard->keyboard.base, true));
}

void
MuWM::on_new_virtual_pointer(wlr_virtual_pointer_v1_new_pointer_event *pointer)
{
    m_pointers.push_back(
        std::make_unique<Pointer>(*this, &pointer->new_pointer->pointer.base));
}

void
MuWM::on_new_keyboard_shortcuts_inhibit(
    wlr_keyboard_shortcuts_inhibitor_v1 *inhibitor)
{
    wlr_keyboard_shortcuts_inhibitor_v1_activate(inhibitor);
}

xkb_keymap *
MuWM::keymap()
{
    if (!m_keymap)
        m_keymap = Keyboard::compile_keymap(config.keyboard);
    return m_keymap;
}

bool
MuWM::init_ipc()
{
    m_ipc_server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (m_ipc_server_fd < 0)
    {
        wlr_log(WLR_ERROR, "Failed to create IPC socket: %s", strerror(errno));
        return false;
    }

    unlink(m_socket_path.c_str());

    sockaddr_un addr;
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, m_socket_path.c_str());

    int bindresult
        = bind(m_ipc_server_fd, (struct sockaddr *)&addr, sizeof(addr));
    if (bindresult < 0)
    {
        wlr_log(WLR_ERROR, "Failed to bind IPC socket: %s", strerror(errno));
        close(m_ipc_server_fd);
        return false;
    }

    listen(m_ipc_server_fd, 5);

    // end of init_ipc: "this" comes back to you as data
    m_ipc_source
        = wl_event_loop_add_fd(m_event_loop, m_ipc_server_fd, WL_EVENT_READABLE,
                               on_ipc_connection, this);

    return true;
}

nlohmann::json
MuWM::ipc_handle_message(const std::string &msg)
try
{
    auto query = nlohmann::json::parse(msg, nullptr, false);
    nlohmann::json reply;
    if (query.is_object() && query.contains("command"))
    {
        const auto &cmd = query["command"];

        if (cmd == "windows")
        {
            nlohmann::json windows_json = nlohmann::json::array();
            for (const auto &toplevel : m_toplevels)
            {
                windows_json.push_back(toplevel->to_json());
            }
            reply["windows"] = windows_json;
        }
        else if (cmd == "outputs")
        {
            nlohmann::json outputs_json = nlohmann::json::array();
            for (const auto &output : m_outputs)
            {
                outputs_json.push_back(output->to_json());
            }
            reply["outputs"] = outputs_json;
        }
        else if (cmd == "workspaces")
        {
            nlohmann::json workspaces_json = nlohmann::json::array();
            for (const auto &output : m_outputs)
            {
                for (auto &[n, ws] : output->workspaces())
                {
                    auto j      = ws.to_json();
                    j["number"] = n;
                    j["output"] = output->output()->name;
                    j["active"] = n == output->active_workspace();
                    workspaces_json.push_back(std::move(j));
                }
            }
            reply["workspaces"] = workspaces_json;
        }
        else if (cmd == "activewindow")
        {
            if (Toplevel *t = focused_toplevel())
                reply["activewindow"] = t->to_json();
            else
                reply["activewindow"] = nullptr;
        }
        else if (cmd == "reload")
        {
            reload();
        }
        else if (cmd == "cursor")
        {
            reply["cursor"] = m_cursor->to_json();
        }
        else if (cmd == "workspace")
        {
            const auto &action = query["action"];

            if (action == "show")
            {
                const auto &workspace = query["workspace"];
                show_workspace(workspace.get<int>());
            }
            else if (action == "next")
            {
                cycle_workspace(1);
            }
            else if (action == "prev")
            {
                cycle_workspace(-1);
            }
            else
            {
                reply["error"] = "Unknown action";
            }
        }
        else if (cmd == "window")
        {
            const auto &action = query["action"];

            if (action == "focus")
            {
                const auto direction = query["direction"].get<std::string>();
                if (direction == "next")
                    cycle_focus(1);
                else if (direction == "prev")
                    cycle_focus(-1);
                else
                    focus(direction.c_str());
            }

            else if (action == "swap-master")
            {
                swap_master();
            }

            else if (action == "move")
            {
                const auto &direction = query["direction"];
                move_focused(direction.get<std::string>().c_str());
            }

            else if (action == "close")
            {
                kill_focused();
            }

            else if (action == "maximize")
            {
                toggle_maximize();
            }

            else if (action == "fullscreen")
            {
                toggle_fullscreen();
            }

            else if (action == "fake-fullscreen")
            {
                toggle_fake_fullscreen();
            }

            else if (action == "sticky")
            {
                toggle_sticky();
            }

            else if (action == "floating")
            {
                toggle_floating();
            }

            else if (action == "to-workspace")
            {
                const auto &workspace = query["workspace"];
                move_to_workspace(workspace.get<int>());
            }

            else
            {
                reply["error"] = "Unknown action";
            }
        }
        else if (cmd == "output")
        {
            const auto &action = query["action"];

            if (action == "focus")
            {
                const auto direction = query["direction"].get<std::string>();
                if (direction == "next")
                    focus_next_output();
                else if (direction == "prev")
                    focus_prev_output();
                else
                    focus_output(direction.c_str());
            }
            else
            {
                reply["error"] = "Unknown action";
            }
        }
        else if (cmd == "layout")
        {
            const auto &action = query["action"];

            if (action == "set")
                set_layout(query["name"].get<std::string>());
            else if (action == "next")
                cycle_layout(1);
            else if (action == "prev")
                cycle_layout(-1);
            else
                reply["error"] = "Unknown action";
        }
        else if (cmd == "quit")
        {
            quit();
        }
        else
        {
            reply["error"] = "Unknown command";
        }
    }
    else
    {
        reply["error"] = "Invalid JSON message";
    }

    reply["ok"] = !reply.contains("error");
    return reply;
}
// Bad client input (a missing or mistyped field, an unknown direction) throws.
// Nothing above us in the event loop catches, so it would end the compositor
catch (const std::exception &e)
{
    wlr_log(WLR_ERROR, "IPC request failed: %s", e.what());
    return {{"ok", false}, {"error", e.what()}};
}

void
MuWM::show_workspace(int n)
{
    if (Output *o = current_output())
        o->show_workspace(n);
}

void
MuWM::cycle_workspace(int direction)
{
    if (Output *o = current_output())
        o->cycle_workspace(direction);
}
