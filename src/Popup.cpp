#include "Popup.hpp"

// Scene tree of an xdg surface (window or popup) or of a layer surface
static wlr_scene_tree *
parent_tree(wlr_surface *surface)
{
    if (auto *xdg = wlr_xdg_surface_try_from_wlr_surface(surface))
        return static_cast<wlr_scene_tree *>(xdg->data);
    if (auto *layer = wlr_layer_surface_v1_try_from_wlr_surface(surface))
        return static_cast<wlr_scene_tree *>(layer->data);
    return nullptr;
}

Popup::Popup(MuWM &muwm, wlr_xdg_popup *popup) : muwm(muwm), popup(popup)
{
    if (wlr_scene_tree *parent = parent_tree(popup->parent))
        popup->base->data
            = wlr_scene_xdg_surface_create(parent, popup->base);

    commit.connect(&popup->base->surface->events.commit, this,
                   &Popup::on_commit);
    destroy.connect(&popup->events.destroy, this, &Popup::on_destroy);
}

void
Popup::unconstrain()
{
    // Walk up through any parent popups to the window
    wlr_surface *surface = popup->parent;
    while (auto *p = wlr_xdg_popup_try_from_wlr_surface(surface))
        surface = p->parent;

    wlr_scene_tree *root = parent_tree(surface);
    if (!root)
        return;

    int x, y;
    wlr_scene_node_coords(&root->node, &x, &y);

    wlr_box box;
    wlr_output_layout_get_box(
        muwm.output_layout(),
        wlr_output_layout_output_at(muwm.output_layout(), x, y), &box);

    // wlroots wants the screen area relative to the window
    box.x -= x;
    box.y -= y;
    wlr_xdg_popup_unconstrain_from_box(popup, &box);
}

void
Popup::on_commit(void *)
{
    if (popup->base->initial_commit)
    {
        unconstrain();
        wlr_xdg_surface_schedule_configure(popup->base);
    }
}

void
Popup::on_destroy(void *)
{
    muwm.remove_popup(this); // deletes this, so it must be last
}
