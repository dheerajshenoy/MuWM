#pragma once

#include "MuWM.hpp"

struct IdleInhibitor
{
    MuWM &muwm;
    wlr_idle_inhibitor_v1 *inhibitor{nullptr};
    Listener<IdleInhibitor, wlr_surface> destroy_listener;
    void on_destroy(wlr_surface *);

    IdleInhibitor(MuWM &muwm, wlr_idle_inhibitor_v1 *inhibitor);
};
