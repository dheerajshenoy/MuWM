#pragma once

#include "MuWM.hpp"

struct Popup
{
    Popup(MuWM &muwm, wlr_xdg_popup *popup);

    MuWM &muwm;
    wlr_xdg_popup *popup;
    Listener<Popup> commit, destroy;

    void on_commit(void *);
    void on_destroy(void *);
    void unconstrain();
};
