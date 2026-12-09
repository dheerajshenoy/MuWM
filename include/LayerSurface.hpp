#pragma once

#include "MuWM.hpp"

struct LayerSurface
{
    MuWM &muwm;
    Output &output;
    wlr_layer_surface_v1 *layer_surface{nullptr};
    wlr_scene_layer_surface_v1 *scene_ls{nullptr};
    bool mapped{false};
    int layer{0}; // layer the scene tree currently lives in

    LayerSurface(MuWM &muwm, Output &output, wlr_layer_surface_v1 *ls);

    void on_new_popup(wlr_xdg_popup *);
    void on_destroy(wlr_layer_surface_v1 *);
    void on_commit(wlr_surface *);

    Listener<LayerSurface, wlr_layer_surface_v1> destroy_listener;
    Listener<LayerSurface, wlr_surface> commit_listener;
    Listener<LayerSurface, wlr_xdg_popup> new_popup_listener;
};
