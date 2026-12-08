#pragma once

#include "MuWM.hpp"

struct Decoration
{
    Decoration(MuWM &muwm, wlr_xdg_toplevel_decoration_v1 *handle);

    MuWM &muwm;
    wlr_xdg_toplevel_decoration_v1 *handle;
    Listener<Decoration> commit, request_mode, destroy;

    void apply();
    void on_commit(void *);
    void on_request_mode(void *);
    void on_destroy(void *);
};
