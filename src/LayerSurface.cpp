#include "LayerSurface.hpp"

#include "Output.hpp"
#include "Popup.hpp"

LayerSurface::LayerSurface(MuWM &muwm, Output &output, wlr_layer_surface_v1 *ls)
    : muwm(muwm), output(output), layer_surface(ls)
{
    ls->output = output.output;
    layer      = ls->pending.layer;
    scene_ls   = wlr_scene_layer_surface_v1_create(
        output.layers[ls->pending.layer], ls);
    if (!scene_ls)
    {
        wlr_log(WLR_ERROR, "scene layer surface failed");
        return;
    }

    ls->data = scene_ls->tree; // lets Popup find the parent scene tree
    destroy_listener.connect(&ls->events.destroy, this,
                             &LayerSurface::on_destroy);
    commit_listener.connect(&ls->surface->events.commit, this,
                            &LayerSurface::on_commit);
    new_popup_listener.connect(&ls->events.new_popup, this,
                               &LayerSurface::on_new_popup);
}

void
LayerSurface::on_destroy(wlr_layer_surface_v1 *)
{
    MuWM &m     = muwm;
    Output *out = &output;

    // Release exclusive focus before we are deleted
    if (m.exclusive_layer() == this)
        m.set_exclusive_layer(nullptr);

    m.remove_layer_surface(this); // deletes *this, touch no members after
    out->arrange_layers();
}

void
LayerSurface::on_commit(wlr_surface *surface)
{
    const bool now_mapped = layer_surface->surface->mapped;
    if (!layer_surface->initial_commit && !layer_surface->current.committed
        && now_mapped == mapped)
        return;
    mapped = now_mapped;

    // The client may change layers with set_layer: move the scene tree
    if (static_cast<int>(layer_surface->current.layer) != layer)
    {
        layer = layer_surface->current.layer;
        wlr_scene_node_reparent(&scene_ls->tree->node, output.layers[layer]);
    }

    output.arrange_layers();
}

void
LayerSurface::on_new_popup(wlr_xdg_popup *popup)
{
    muwm.popups().push_back(std::make_unique<Popup>(muwm, popup));
}
