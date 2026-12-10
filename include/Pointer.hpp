#pragma once

#include "MuWM.hpp"
#include "wlroots.hpp"

// One physical pointer device (mouse, touchpad). All of them drive the
// single on-screen Cursor; this only tracks the device so its
// libinput settings can be re-applied on reload.
struct Pointer
{
    Pointer(MuWM &muwm, wlr_input_device *device);

    MuWM &muwm;
    wlr_input_device *device;

    Listener<Pointer> destroy;

    void on_destroy(void *);
};
