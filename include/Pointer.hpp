#pragma once

#include "MuWM.hpp"
#include "wlroots.hpp"

class Pointer
{
public:
    Pointer(MuWM &muwm, wlr_input_device *device, bool is_virtual = false);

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
