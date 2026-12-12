#pragma once

#include "MuWM.hpp"

class IdleInhibitor
{
public:
    IdleInhibitor(MuWM &muwm, wlr_idle_inhibitor_v1 *inhibitor);

    wlr_idle_inhibitor_v1 *inhibitor() const
    {
        return m_inhibitor;
    }

private:
    void on_destroy(wlr_surface *);

    MuWM &m_muwm;
    wlr_idle_inhibitor_v1 *m_inhibitor{nullptr};
    Listener<IdleInhibitor, wlr_surface> m_destroy_listener;
};
