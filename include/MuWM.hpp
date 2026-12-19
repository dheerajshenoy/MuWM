#pragma once

#include "CommandManager.hpp"
#include "Config.hpp"
#include "EventDispatcher.hpp"
#include "KeybindingManager.hpp"
#include "Listener.hpp"
#include "nlohmann/json.hpp"
#include "wlroots.hpp"

#include <memory>
#include <vector>

class Unmanaged;
class IdleInhibitor;
struct lua_State;
class LayerSurface;
class Decoration;
class Workspace;
class Popup;
class Keyboard;
class Cursor;
class Pointer;
class Toplevel;
class Output;

class MuWM
{
public:
    MuWM();
    ~MuWM();

    bool init();
    bool run();

    wlr_output_layout *output_layout() const
    {
        return m_output_layout;
    }

    wlr_keyboard_shortcuts_inhibit_manager_v1 *
    keyboard_shortcuts_inhibit_manager() const
    {
        return m_keyboard_shortcuts_inhibit_manager;
    }

    const KeybindingManager &keybindings() const
    {
        return m_keybindings;
    }

    wlr_seat *seat() const
    {
        return m_seat;
    }

    wlr_scene *scene() const
    {
        return m_scene;
    }

    wlr_pointer_gestures_v1 *pointer_gestures() const
    {
        return m_pointer_gestures;
    }

    wlr_idle_notifier_v1 *idle_notifier() const
    {
        return m_idle_notifier;
    }

    wlr_idle_inhibit_manager_v1 *idle_inhibit_manager() const
    {
        return m_idle_inhibit_manager;
    }

    std::vector<std::unique_ptr<Output>> &outputs()
    {
        return m_outputs;
    }

    wlr_scene_output_layout *scene_layout_output() const
    {
        return m_scene_output_layout;
    }

    wlr_scene_tree *lock_tree() const
    {
        return m_lock_tree;
    }

    wlr_ext_foreign_toplevel_list_v1 *foreign_toplevel_list() const
    {
        return m_foreign_toplevel_list;
    }

    wlr_foreign_toplevel_manager_v1 *foreign_toplevel_manager() const
    {
        return m_foreign_toplevel_manager;
    }

    void raise(Toplevel &toplevel);
    void remove_idle_inhibitor(IdleInhibitor *inhibitor);
    void remove_decoration(Decoration *decoration);
    void remove_output(Output *output);
    void remove_toplevel(Toplevel *toplevel);
    void remove_keyboard(Keyboard *keyboard);
    void remove_pointer(Pointer *pointer);
    void remove_unmanaged(Unmanaged *unmanaged);
    void remove_popup(Popup *popup);
    void remove_layer_surface(LayerSurface *layer_surface);
    // The output being worked on: set by focusing and by using the pointer
    Output *current_output();
    Output *output_under_cursor();
    void set_current_output(Output *output)
    {
        m_current_output = output;
    }

    Config config;

    std::vector<std::unique_ptr<Toplevel>> &toplevels()
    {
        return m_toplevels;
    }

    std::vector<std::unique_ptr<Keyboard>> &keyboards()
    {
        return m_keyboards;
    }

    std::vector<std::unique_ptr<Popup>> &popups()
    {
        return m_popups;
    }

    std::vector<std::unique_ptr<Decoration>> &decorations()
    {
        return m_decorations;
    }

    std::vector<std::unique_ptr<LayerSurface>> &layer_surfaces()
    {
        return m_layer_surfaces;
    }

    std::vector<std::unique_ptr<IdleInhibitor>> &idle_inhibitors()
    {
        return m_idle_inhibitors;
    }

    bool is_dragging(Toplevel &t);

    Cursor &cursor()
    {
        return *m_cursor;
    }

    LayerSurface *exclusive_layer() const
    {
        return m_exclusive_layer;
    }

    wl_display *display() const
    {
        return m_display;
    }

    wlr_ext_workspace_manager_v1 *workspace_manager() const
    {
        return m_workspace_manager;
    }

    wlr_scene_tree *drag_icon_tree() const
    {
        return m_drag_icon_tree;
    }

    wlr_relative_pointer_manager_v1 *relative_pointer_manager() const
    {
        return m_relative_pointer_manager;
    }

    wlr_pointer_constraints_v1 *pointer_constraints() const
    {
        return m_pointer_constraints;
    }

    wlr_pointer_constraint_v1 *active_pointer_constraint() const
    {
        return m_active_pointer_constraint;
    }

    xkb_keymap *keymap();

    bool idle_inhibitor_active(IdleInhibitor &inhibitor);
    void update_idle_inhibit();
    void update_output_configuration();
    void set_active_pointer_constraint(wlr_pointer_constraint_v1 *next);

    Output *output_for(wlr_output *output);
    Toplevel *toplevel_for(wlr_surface *surface);
    // The window or layer surface that a subsurface or popup belongs to
    static wlr_surface *window_surface(wlr_surface *surface);
    LayerSurface *layer_surface_for(wlr_surface *surface);
    void collect_family(Toplevel &toplevel, std::vector<Toplevel *> &family);
    void set_exclusive_layer(LayerSurface *ls);
    // Toplevel holding keyboard focus, or nullptr (none, or a layer surface)
    Toplevel *focused_toplevel();
    // While locked: move keyboard focus to the lock surface under the pointer
    void focus_lock_surface(wlr_surface *surface);
    bool locked() const
    {
        return m_locked;
    }

    void change_vt(int vt);
    // Re-send keyboard focus to whatever should have it (after VT switch or
    // keyboard re-creation)
    void refocus();

    // Interactive commands
    bool spawn(const std::string &command,
               const std::vector<std::string> &args = {});
    void focus_output(const char *direction);
    void focus_next_output();
    void focus_prev_output();
    void focus(Toplevel *toplevel);
    void focus(wlr_surface *surface);
    void focus(Output *output);
    void focus(const char *direction);
    void clear_focus();
    void cycle_focus(int direction);
    void move_to_workspace(int n);
    void kill_focused();
    void move_focused(const char *direction);
    void swap_master();
    void toggle_fullscreen();
    void toggle_fake_fullscreen();
    void toggle_maximize();
    void toggle_sticky();
    void toggle_floating();
    void quit();
    void reload();
    void set_layout(const std::string &name);
    void cycle_layout(int direction);

    uint32_t now_ms() const;

    // True once the destructor has started; outputs are torn down with the
    // cursor already gone, so they must not refocus
    bool shutting_down() const
    {
        return m_shutting_down;
    }

    int ipc_server_fd() const
    {
        return m_ipc_server_fd;
    }

    void show_workspace(int n);
    void cycle_workspace(int direction);

    nlohmann::json ipc_handle_message(const std::string &msg);

private:
    void init_lua();
    void load_init_lua();
    void __do_reload();
    void init_commands();
    void set_activated(Toplevel *toplevel, bool activated);
    void apply_input_device_config(libinput_device *d);
    void apply_server_decoration_mode();
    void apply_blur();
    void apply_cursor_env();
    bool init_ipc();

    // slots
    void on_new_output(wlr_output *output);
    void on_new_xdg_toplevel(wlr_xdg_toplevel *xdg_toplevel);
    void on_new_input_device(wlr_input_device *seat);
    void on_request_set_selection(wlr_seat_request_set_selection_event *event);
    void on_request_set_primary_selection(
        wlr_seat_request_set_primary_selection_event *event);
    void on_new_popup(wlr_xdg_popup *popup);
    void on_new_decoration(wlr_xdg_toplevel_decoration_v1 *decoration);
    void on_new_layer_surface(wlr_layer_surface_v1 *layer_surface);
    void on_new_lock(wlr_session_lock_v1 *);
    void on_lock_new_surface(wlr_session_lock_surface_v1 *);
    void on_lock_unlock(void *);
    void on_lock_destroy(void *);
    void on_session_active(void *);
    void adopt_orphans(Output &output);
    void on_toplevel_capture_request(
        wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request
            *request);
    void on_xdg_activation_request(
        wlr_xdg_activation_v1_request_activate_event *event);
    void on_new_idle_inhibitor(wlr_idle_inhibitor_v1 *inhibitor);
    void on_workspace_commit(wlr_ext_workspace_v1_commit_event *event);
    void on_output_manager_apply(wlr_output_configuration_v1 *config);
    void on_output_manager_test(wlr_output_configuration_v1 *config);
    void on_output_power_set_mode(wlr_output_power_v1_set_mode_event *event);
    void on_request_start_drag(wlr_seat_request_start_drag_event *event);
    void on_start_drag(wlr_drag *drag);
    void on_drag_destroy(wlr_drag *drag);
    void on_xdg_system_bell_ring(wlr_xdg_system_bell_v1_ring_event *event);
    void on_new_pointer_constraint(wlr_pointer_constraint_v1 *constraint);
    void
    on_active_pointer_constraint_destroy(wlr_pointer_constraint_v1 *constraint);
    void on_new_xdg_dialog(wlr_xdg_dialog_v1 *dialog);
    void on_xdg_toplevel_icon_set(
        wlr_xdg_toplevel_icon_manager_v1_set_icon_event *event);
    void on_xdg_toplevel_tag_set(
        wlr_xdg_toplevel_tag_manager_v1_set_tag_event *event);
    void on_xdg_toplevel_tag_set_description(
        wlr_xdg_toplevel_tag_manager_v1_set_description_event *event);
    void on_new_virtual_keyboard(wlr_virtual_keyboard_v1 *keyboard);
    void
    on_new_virtual_pointer(wlr_virtual_pointer_v1_new_pointer_event *pointer);
    void on_new_keyboard_shortcuts_inhibit(
        wlr_keyboard_shortcuts_inhibitor_v1 *inhibitor);
    void on_xwayland_surface(wlr_xwayland_surface *surface);

    // listeners
    Listener<MuWM, wlr_output> m_new_output_listener;
    Listener<MuWM, wlr_xdg_toplevel> m_new_xdg_toplevel_listener;
    Listener<MuWM, wlr_input_device> m_new_input_listener;
    Listener<MuWM, wlr_seat_request_set_selection_event> m_selection_listener;
    Listener<MuWM, wlr_seat_request_start_drag_event>
        m_request_start_drag_listener;
    Listener<MuWM, wlr_drag> m_start_drag_listener;
    Listener<MuWM, wlr_drag> m_drag_destroy_listener;
    Listener<MuWM, wlr_seat_request_set_primary_selection_event>
        m_primary_selection_listener;
    Listener<MuWM, wlr_xdg_popup> m_new_popup_listener;
    Listener<MuWM, wlr_xdg_toplevel_decoration_v1> m_new_decoration_listener;
    Listener<MuWM, wlr_layer_surface_v1> m_new_layer_surface_listener;
    Listener<MuWM, wlr_session_lock_v1> m_new_lock_listener;
    Listener<MuWM, wlr_session_lock_surface_v1> m_lock_new_surface_listener;
    Listener<MuWM> m_lock_unlock_listener, m_lock_destroy_listener;
    Listener<MuWM> m_session_active_listener;
    Listener<MuWM,
             wlr_ext_foreign_toplevel_image_capture_source_manager_v1_request>
        m_toplevel_capture_listener;
    Listener<MuWM, wlr_xdg_activation_v1_request_activate_event>
        m_xdg_activation_listener;
    Listener<MuWM, wlr_idle_inhibitor_v1> m_idle_inhibitor_listener;
    Listener<MuWM, wlr_ext_workspace_v1_commit_event>
        m_workspace_commit_listener;
    Listener<MuWM, wlr_output_configuration_v1> m_output_manager_apply_listener;
    Listener<MuWM, wlr_output_configuration_v1> m_output_manager_test_listener;
    Listener<MuWM, wlr_output_power_v1_set_mode_event>
        m_output_power_set_mode_listener;
    Listener<MuWM, wlr_xdg_system_bell_v1_ring_event>
        m_xdg_system_bell_ring_listener;
    Listener<MuWM, wlr_pointer_constraint_v1> m_pointer_constraints_listener;
    Listener<MuWM, wlr_pointer_constraint_v1>
        m_active_pointer_constraint_destroy_listener;
    Listener<MuWM, wlr_virtual_keyboard_v1> m_new_virtual_keyboard_listener;
    Listener<MuWM, wlr_virtual_pointer_v1_new_pointer_event>
        m_new_virtual_pointer_listener;
    Listener<MuWM, wlr_xdg_dialog_v1> m_new_xdg_dialog_listener;
    Listener<MuWM, wlr_xdg_toplevel_icon_manager_v1_set_icon_event>
        m_xdg_toplevel_icon_set_listener;
    Listener<MuWM, wlr_xdg_toplevel_tag_manager_v1_set_tag_event>
        m_xdg_toplevel_tag_set_listener;
    Listener<MuWM, wlr_xdg_toplevel_tag_manager_v1_set_description_event>
        m_xdg_toplevel_tag_set_description_listener;
    Listener<MuWM, wlr_keyboard_shortcuts_inhibitor_v1>
        m_new_keyboard_shortcuts_inhibit_listener;
    Listener<MuWM, wlr_xwayland_surface> m_xwayland_surface_listener;

    wlr_xdg_shell *m_xdg_shell{nullptr};
    wl_event_loop *m_event_loop{nullptr};
    wl_display *m_display{nullptr};
    wlr_allocator *m_allocator{nullptr};
    wlr_output_layout *m_output_layout{nullptr};
    wlr_scene *m_scene{nullptr};
    wlr_renderer *m_renderer{nullptr};
    wlr_backend *m_backend{nullptr};
    std::unique_ptr<Cursor> m_cursor{nullptr};
    wlr_compositor *m_compositor{nullptr};
    wlr_output *m_output{nullptr};
    wlr_scene_output_layout *m_scene_output_layout{nullptr};
    wlr_seat *m_seat{nullptr};
    wlr_layer_shell_v1 *m_layer_shell{nullptr};
    wlr_session_lock_manager_v1 *m_lock_manager{nullptr};
    wlr_session_lock_v1 *m_lock{nullptr};
    wlr_scene_tree *m_lock_tree{nullptr};
    wlr_session *m_session{nullptr};
    wlr_ext_foreign_toplevel_list_v1 *m_foreign_toplevel_list{nullptr};
    wlr_foreign_toplevel_manager_v1 *m_foreign_toplevel_manager{nullptr};
    wlr_xdg_activation_v1 *m_xdg_activation{nullptr};
    wlr_idle_inhibit_manager_v1 *m_idle_inhibit_manager{nullptr};
    wlr_idle_notifier_v1 *m_idle_notifier{nullptr};
    wlr_ext_workspace_manager_v1 *m_workspace_manager{nullptr};
    wlr_output_manager_v1 *m_output_manager{nullptr};
    wlr_output_power_manager_v1 *m_output_power_manager{nullptr};
    wlr_server_decoration_manager *m_server_decoration_manager{nullptr};
    wlr_scene_tree *m_drag_icon_tree{nullptr};
    wlr_xdg_system_bell_v1 *m_xdg_system_bell{nullptr};
    wlr_relative_pointer_manager_v1 *m_relative_pointer_manager{nullptr};
    wlr_pointer_constraints_v1 *m_pointer_constraints{nullptr};
    wlr_pointer_constraint_v1 *m_active_pointer_constraint{nullptr};
    wlr_pointer_gestures_v1 *m_pointer_gestures{nullptr};
    wlr_xdg_toplevel_icon_manager_v1 *m_xdg_toplevel_icon_manager{nullptr};
    wlr_xdg_wm_dialog_v1 *m_xdg_wm_dialog{nullptr};
    wlr_xdg_toplevel_tag_manager_v1 *m_xdg_toplevel_tag_manager{nullptr};
    wlr_virtual_keyboard_manager_v1 *m_virtual_keyboard_manager{nullptr};
    wlr_virtual_pointer_manager_v1 *m_virtual_pointer_manager{nullptr};
    wlr_linux_drm_syncobj_manager_v1 *m_linux_drm_syncobj_manager{nullptr};
    wlr_xwayland *m_xwayland{nullptr};

    // The keymap used for all keyboards, or nullptr if none
    xkb_keymap *m_keymap{nullptr};
    wlr_keyboard_shortcuts_inhibit_manager_v1
        *m_keyboard_shortcuts_inhibit_manager{nullptr};
    LayerSurface *m_exclusive_layer{nullptr};

    bool m_locked{false};
    Output *m_current_output{nullptr};
    std::string m_socket_name;
    std::string m_socket_path;
    std::vector<std::unique_ptr<Output>> m_outputs;
    std::vector<std::unique_ptr<Toplevel>> m_toplevels;
#ifdef WITH_XWAYLAND
    std::vector<std::unique_ptr<Unmanaged>> m_unmanaged;
#endif
    std::vector<std::unique_ptr<Keyboard>> m_keyboards;
    std::vector<std::unique_ptr<Pointer>> m_pointers;
    std::vector<std::unique_ptr<Popup>> m_popups;
    std::vector<std::unique_ptr<Decoration>> m_decorations;
    std::vector<std::unique_ptr<LayerSurface>> m_layer_surfaces;
    std::vector<std::unique_ptr<IdleInhibitor>> m_idle_inhibitors;

    CommandManager m_commands;
    KeybindingManager m_keybindings;

    wl_event_source *m_sigint{nullptr};
    wl_event_source *m_sigterm{nullptr};

    lua_State *m_L{nullptr};
    bool m_reload_pending{false};
    bool m_shutting_down{false};

    EventDispatcher m_event_dispatcher;

    int m_ipc_server_fd{-1};
    wl_event_source *m_ipc_source{nullptr};
};
