#pragma once

#include "MuWM.hpp"
#include "wlroots.hpp"

// One physical pointer device (mouse, touchpad). All of them drive the
// single on-screen Cursor; this only tracks the device so its
// libinput settings can be re-applied on reload.
class Pointer
{
public:
    Pointer(MuWM &muwm, wlr_input_device *device);

    wlr_input_device *device() const
    {
        return m_device;
    }

private:
    void on_destroy(void *);

    MuWM &m_muwm;
    wlr_input_device *m_device;

    Listener<Pointer> m_destroy;
};
