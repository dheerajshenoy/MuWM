#pragma once

#ifdef WITH_XWAYLAND
    #include "Listener.hpp"
    #include "wlroots.hpp"

class MuWM;

class Unmanaged
{
public:
    Unmanaged(MuWM &muwm, wlr_xwayland_surface *xsurface);

private:
    void on_associate(void *);
    void on_dissociate(void *);
    void on_map(void *);
    void on_unmap(void *);
    void on_set_geometry(void *);
    void on_request_configure(wlr_xwayland_surface_configure_event *e);
    void on_destroy(void *);

    MuWM &m_muwm;
    wlr_xwayland_surface *m_xsurface;
    wlr_scene_tree *m_tree{nullptr};
    Listener<Unmanaged> m_associate, m_dissociate, m_map, m_unmap,
        m_set_geometry, m_destroy;
    Listener<Unmanaged, wlr_xwayland_surface_configure_event>
        m_request_configure;
};
#endif
