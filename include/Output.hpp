#pragma once

#include "Listener.hpp"

#include <memory>

class MuWM;
struct Workspace;

struct wlr_output_layout_output;
struct wlr_output;
struct wlr_scene_output;
struct wlr_scene;
struct wlr_output_layout;

struct Output
{
    Output(MuWM *muwm, wlr_output *output);

    MuWM *muwm{nullptr};
    wlr_output *output{nullptr};
    wlr_scene_output *scene_output{nullptr};
    wlr_output_layout_output *layout_output{nullptr};

    void on_frame(void *data);
    void on_destroy(void *data);

    std::vector<std::unique_ptr<Workspace>> workspaces;

    Listener<Output> frame_listener;
    Listener<Output> destroy_listener;
};
