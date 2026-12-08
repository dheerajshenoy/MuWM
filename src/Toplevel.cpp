#include "Toplevel.hpp"

#include "Output.hpp"

Toplevel::Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel)
    : muwm(muwm), xdg_toplevel(xdg_toplevel)
{
    tree
        = wlr_scene_xdg_surface_create(&muwm.scene()->tree, xdg_toplevel->base);

    xdg_toplevel->base->data = tree;

    commit.connect(&xdg_toplevel->base->surface->events.commit, this,
                   &Toplevel::on_commit);

    destroy.connect(&xdg_toplevel->events.destroy, this, &Toplevel::on_destroy);

    map.connect(&xdg_toplevel->base->surface->events.map, this,
                &Toplevel::on_map);

    unmap.connect(&xdg_toplevel->base->surface->events.unmap, this,
                  &Toplevel::on_unmap);
}

void
Toplevel::on_commit(void *data)
{
    if (xdg_toplevel->base->initial_commit)
    {
        wlr_xdg_toplevel_set_size(xdg_toplevel, 0,
                                  0); // Let the client choose it's size
    }
}

void
Toplevel::on_map(void *data)
{
    if (Output *o = muwm.current_output())
        o->workspaces[o->active].add(*this);

    muwm.focus(xdg_toplevel->base->surface);
}

void
Toplevel::on_unmap(void *)
{
    Workspace *ws = workspace;
    if (!ws)
        return;

    const bool visible = ws->tree->node.enabled;
    ws->remove(*this);

    if (!visible)
        return;

    if (ws->focused)
        muwm.focus(ws->focused->xdg_toplevel->base->surface);
    else
        muwm.clear_focus();
}

void
Toplevel::on_destroy(void *data)
{
    muwm.remove_toplevel(this); // deletes this, so it must be last
}
