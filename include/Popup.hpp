#pragma once

#include "MuWM.hpp"

class Popup
{
public:
    Popup(MuWM &muwm, wlr_xdg_popup *popup);

private:
    void on_commit(void *);
    void on_destroy(void *);
    void unconstrain();

    MuWM &m_muwm;
    wlr_xdg_popup *m_popup;
    Listener<Popup> m_commit, m_destroy;
};
