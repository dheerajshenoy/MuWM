#pragma once

#include "Listener.hpp"
#include "Workspace.hpp"
#include "nlohmann/json.hpp"

#include <memory>
#include <unordered_map>

class MuWM;

struct wlr_output_layout_output;
struct wlr_output;
struct wlr_scene_output;
struct wlr_scene;
struct wlr_output_layout;
struct wlr_output_event_request_state;
struct wlr_output_event_commit;

class Output
{
public:
    Output(MuWM *muwm, wlr_output *output);
    ~Output();
    bool init();

    MuWM *muwm() const
    {
        return m_muwm;
    }

    nlohmann::json to_json() const;

    wlr_output *output() const
    {
        return m_output;
    }

    wlr_output_layout_output *layout_output() const
    {
        return m_layout_output;
    }

    void set_layout_output(wlr_output_layout_output *layout_output)
    {
        m_layout_output = layout_output;
    }

    // Scene tree of layer-shell layer i (0 to 3)
    wlr_scene_tree *layer(int i) const
    {
        return m_layers[i];
    }

    const wlr_box &usable_area() const
    {
        return m_usable_area;
    }

    int active_workspace() const
    {
        return m_active_workspace;
    }

    void cycle_workspace(int direction);

    std::unordered_map<int, Workspace> &workspaces()
    {
        return m_workspaces;
    }

    void evacuate(Output *other);
    // Another output, for windows to move to. Disabled ones only count when
    // enabled_only is false
    Output *find_other(bool enabled_only = true);
    void sync_workspaces();
    bool apply_config(const Config::OutputConfig &opconfig);
    void arrange_layers();
    // Workspace n, created if it doesn't exist yet. nullptr when n isn't one of
    // the configured workspaces (1 to the number of names)
    Workspace *get_or_create_workspace(int n);
    // With on_demand, destroys the workspace once it is empty and not active.
    // The reference is dangling afterwards
    void destroy_if_empty(Workspace &ws);

    Output *find_adjacent(wlr_direction direction);

    void show_workspace(int n);
    void move_to_workspace(Toplevel &toplevel, int n);

    Workspace &current_workspace();
    int number_of(Workspace &workspace); // -1 if it isn't ours

private:
    void create_workspace(int n);
    // Destroys workspace n whatever it holds, so move its windows out first.
    // The active workspace is never destroyed
    void destroy_workspace(int n);

    void on_frame(void *data);
    void on_destroy(void *data);
    void on_request_state(wlr_output_event_request_state *event);
    void on_commit(wlr_output_event_commit *event);

    MuWM *m_muwm{nullptr};
    wlr_output *m_output{nullptr};
    wlr_scene_output *m_scene_output{nullptr};
    wlr_output_layout_output *m_layout_output{nullptr};
    wlr_scene_tree *m_layers[4]{nullptr, nullptr, nullptr, nullptr};
    wlr_scene_tree *m_tiled_layer{nullptr};
    wlr_scene_tree *m_floating_layer{nullptr};
    wlr_scene_tree *m_fullscreen_layer{nullptr};
    wlr_box m_usable_area{};
    wlr_ext_workspace_group_handle_v1 *m_ws_group_handle{nullptr};

    std::unordered_map<int, Workspace> m_workspaces;

    Listener<Output, wlr_output_event_request_state> m_request_state_listener;
    Listener<Output, wlr_output_event_commit> m_commit_listener;
    Listener<Output> m_frame_listener;
    Listener<Output> m_destroy_listener;

    int m_active_workspace{1};
};
