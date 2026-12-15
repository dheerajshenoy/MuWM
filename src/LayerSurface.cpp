#include "LayerSurface.hpp"

#include "Output.hpp"
#include "Popup.hpp"

LayerSurface::LayerSurface(MuWM &muwm, Output &output, wlr_layer_surface_v1 *ls)
    : m_muwm(muwm), m_output(output), m_layer_surface(ls)
{
    ls->output = output.output();
    m_layer    = ls->pending.layer;
    m_scene_ls = wlr_scene_layer_surface_v1_create(
        output.layer(ls->pending.layer), ls);
    if (!m_scene_ls)
    {
        wlr_log(WLR_ERROR, "scene layer surface failed");
        return;
    }

    ls->data = m_scene_ls->tree; // lets Popup find the parent scene tree
    m_destroy_listener.connect(&ls->events.destroy, this,
                               &LayerSurface::on_destroy);
    m_commit_listener.connect(&ls->surface->events.commit, this,
                              &LayerSurface::on_commit);
    m_new_popup_listener.connect(&ls->events.new_popup, this,
                                 &LayerSurface::on_new_popup);
}

void
LayerSurface::on_destroy(wlr_layer_surface_v1 *)
{
    MuWM &m     = m_muwm;
    Output *out = &m_output;

    // Release exclusive focus before we are deleted
    if (m.exclusive_layer() == this)
        m.set_exclusive_layer(nullptr);

    m.remove_layer_surface(this); // deletes *this, touch no members after
    out->arrange_layers();
}

void
LayerSurface::on_commit(wlr_surface * /*surface*/)
{
    const bool now_mapped = m_layer_surface->surface->mapped;
    if (!m_layer_surface->initial_commit && !m_layer_surface->current.committed
        && now_mapped == m_mapped)
        return;
    m_mapped = now_mapped;

    // The client may change layers with set_layer: move the scene tree
    if (static_cast<int>(m_layer_surface->current.layer) != m_layer)
    {
        m_layer = m_layer_surface->current.layer;
        wlr_scene_node_reparent(&m_scene_ls->tree->node,
                                m_output.layer(m_layer));
    }

    m_output.arrange_layers();
}

void
LayerSurface::on_new_popup(wlr_xdg_popup *popup)
{
    m_muwm.popups().push_back(std::make_unique<Popup>(m_muwm, popup));
}
