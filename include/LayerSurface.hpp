#pragma once

#include "MuWM.hpp"

class LayerSurface
{
public:
    LayerSurface(MuWM &muwm, Output &output, wlr_layer_surface_v1 *ls);

    Output &output() const
    {
        return m_output;
    }

    wlr_layer_surface_v1 *layer_surface() const
    {
        return m_layer_surface;
    }

    wlr_scene_layer_surface_v1 *scene_ls() const
    {
        return m_scene_ls;
    }

    bool mapped() const
    {
        return m_mapped;
    }

private:
    void on_new_popup(wlr_xdg_popup *);
    void on_destroy(wlr_layer_surface_v1 *);
    void on_commit(wlr_surface *);

    MuWM &m_muwm;
    Output &m_output;
    wlr_layer_surface_v1 *m_layer_surface{nullptr};
    wlr_scene_layer_surface_v1 *m_scene_ls{nullptr};
    bool m_mapped{false};
    int m_layer{0}; // layer the scene tree currently lives in

    Listener<LayerSurface, wlr_layer_surface_v1> m_destroy_listener;
    Listener<LayerSurface, wlr_surface> m_commit_listener;
    Listener<LayerSurface, wlr_xdg_popup> m_new_popup_listener;
};
