#pragma once

#include "MuWM.hpp"

class Decoration
{
public:
    Decoration(MuWM &muwm, wlr_xdg_toplevel_decoration_v1 *handle);

    void apply();

private:
    void on_commit(void *);
    void on_request_mode(void *);
    void on_destroy(void *);

    MuWM &m_muwm;
    wlr_xdg_toplevel_decoration_v1 *m_handle;
    Listener<Decoration> m_commit, m_request_mode, m_destroy;
};
