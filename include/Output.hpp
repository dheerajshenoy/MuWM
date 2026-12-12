#pragma once

#include "Listener.hpp"
#include "Workspace.hpp"

#include <memory>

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

    void arrange_layers();
    bool apply_config(const Config::OutputConfig &opconfig);
    void create_workspace(uint32_t i);

    Output *find_adjacent(wlr_direction direction);

    int index_of(Workspace &workspace);
    void show_workspace(size_t index);
    void move_to_workspace(Toplevel &toplevel, size_t index);
    void on_frame(void *data);
    void on_destroy(void *data);
    void on_request_state(wlr_output_event_request_state *event);
    void on_commit(wlr_output_event_commit *event);

    Workspace &current_workspace();

    std::vector<Workspace> workspaces;

    Listener<Output, wlr_output_event_request_state> request_state_listener;
    Listener<Output, wlr_output_event_commit> commit_listener;
    Listener<Output> frame_listener;
    Listener<Output> destroy_listener;

    std::size_t active{0};
};
