#pragma once

#include "Listener.hpp"
#include "Workspace.hpp"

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

struct Output
{
    Output(MuWM *muwm, wlr_output *output);
    ~Output();
    bool init();

    MuWM *muwm{nullptr};
    wlr_output *output{nullptr};
    wlr_scene_output *scene_output{nullptr};
    wlr_output_layout_output *layout_output{nullptr};
    wlr_scene_tree *layers[4]{nullptr, nullptr, nullptr, nullptr};
    wlr_scene_tree *tiled_layer{nullptr};
    wlr_scene_tree *floating_layer{nullptr};
    wlr_scene_tree *fullscreen_layer{nullptr};
    wlr_box usable_area{};
    wlr_ext_workspace_group_handle_v1 *ws_group_handle{nullptr};

    void sync_workspaces();
    void arrange_layers();
    bool apply_config(const Config::OutputConfig &opconfig);
    void create_workspace(int n);
    // Workspace n, created if it doesn't exist yet. nullptr when n isn't one of
    // the configured workspaces (1 to the number of names)
    Workspace *get_or_create_workspace(int n);
    // With on_demand, destroys the workspace once it is empty and not active.
    // The reference is dangling afterwards
    void destroy_if_empty(Workspace &ws);
    // Destroys workspace n whatever it holds, so move its windows out first.
    // The active workspace is never destroyed
    void destroy_workspace(int n);

    Output *find_adjacent(wlr_direction direction);

    void show_workspace(int n);
    void move_to_workspace(Toplevel &toplevel, int n);
    void on_frame(void *data);
    void on_destroy(void *data);
    void on_request_state(wlr_output_event_request_state *event);
    void on_commit(wlr_output_event_commit *event);

    Workspace &current_workspace();
    int number_of(Workspace &workspace); // -1 if it isn't ours

    std::unordered_map<int, Workspace> workspaces;

    Listener<Output, wlr_output_event_request_state> request_state_listener;
    Listener<Output, wlr_output_event_commit> commit_listener;
    Listener<Output> frame_listener;
    Listener<Output> destroy_listener;

    int active{1};
};
