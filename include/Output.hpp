#pragma once

#include "Listener.hpp"

#include <vector>

class MuWM;
struct Workspace;
struct wlr_output;
struct wlr_scene_output;
struct wlr_scene;
struct wlr_output_layout;

struct Output
{
    Output(MuWM *muwm, wlr_output *output);
    ~Output();

    MuWM *muwm{nullptr};
    wlr_output *output{nullptr};
    wlr_scene_output *scene_output{nullptr};

    void on_frame(void *data);
    void on_destroy(void *data);

    std::vector<Workspace *> workspaces;

    Listener<Output> frame_listener;
    Listener<Output> destroy_listener;
};
