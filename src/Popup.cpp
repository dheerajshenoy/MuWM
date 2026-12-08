#include "Popup.hpp"

Popup::Popup(MuWM &muwm, wlr_xdg_popup *popup) : muwm(muwm), popup(popup)
{
    auto *parent = wlr_xdg_surface_try_from_wlr_surface(popup->parent);
    if (parent && parent->data)
    {
        popup->base->data = wlr_scene_xdg_surface_create(
            static_cast<wlr_scene_tree *>(parent->data), popup->base);
    }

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

    auto *root = wlr_xdg_surface_try_from_wlr_surface(surface);
    if (!root || !root->data)
        return;

    int x, y;
    wlr_scene_node_coords(&static_cast<wlr_scene_tree *>(root->data)->node, &x,
                          &y);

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
