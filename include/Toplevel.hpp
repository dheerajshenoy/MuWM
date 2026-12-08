#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

struct Workspace;

struct Toplevel
{
    MuWM &muwm;
    wlr_xdg_toplevel *xdg_toplevel;
    wlr_scene_tree *tree;
    Workspace *workspace{nullptr};
    Listener<Toplevel> map, unmap, destroy, commit;

    void on_commit(void *data);
    void on_map(void *data);
    void on_unmap(void *data);
    void on_destroy(void *data);

    Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel);
};
