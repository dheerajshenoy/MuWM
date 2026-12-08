#include "Toplevel.hpp"

Toplevel::Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel)
    : muwm(muwm), xdg_toplevel(xdg_toplevel)
{
    tree
        = wlr_scene_xdg_surface_create(&muwm.scene()->tree, xdg_toplevel->base);

    commit.connect(&xdg_toplevel->base->surface->events.commit, this,
                   &Toplevel::on_commit);

    destroy.connect(&xdg_toplevel->events.destroy, this, &Toplevel::on_destroy);

    map.connect(&xdg_toplevel->base->surface->events.map, this,
                &Toplevel::on_map);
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
    muwm.focus(xdg_toplevel->base->surface);
}

void
Toplevel::on_unmap(void *data)
{
}

void
Toplevel::on_destroy(void *data)
{
    muwm.remove_toplevel(this); // deletes this, so it must be last
}
