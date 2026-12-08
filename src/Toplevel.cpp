#include "Toplevel.hpp"

#include "Mouse.hpp"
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

    request_move.connect(&xdg_toplevel->events.request_move, this,
                         &Toplevel::on_request_move);
    request_resize.connect(&xdg_toplevel->events.request_resize, this,
                           &Toplevel::on_request_resize);
}

void
Toplevel::on_commit(void *data)
{
    if (xdg_toplevel->base->initial_commit)
    {
        wlr_xdg_toplevel_set_size(xdg_toplevel, 0,
                                  0); // Let the client choose it's size
    }

    muwm.mouse().on_toplevel_commit(*this);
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
    if (muwm.mouse().grabbed == this)
        muwm.mouse().end_grab();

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

void
Toplevel::on_request_move(void *)
{
    if (muwm.is_dragging(*this))
        muwm.mouse().begin_grab(*this, Mouse::Grab::Move, 0);
}

void
Toplevel::on_request_resize(wlr_xdg_toplevel_resize_event *event)
{
    if (muwm.is_dragging(*this))
        muwm.mouse().begin_grab(*this, Mouse::Grab::Resize, event->edges);
}
