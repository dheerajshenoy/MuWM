#include "Decoration.hpp"

Decoration::Decoration(MuWM &muwm, wlr_xdg_toplevel_decoration_v1 *handle)
    : m_muwm(muwm), m_handle(handle)
{
    m_commit.connect(&m_handle->toplevel->base->surface->events.commit, this,
                     &Decoration::on_commit);
    m_request_mode.connect(&m_handle->events.request_mode, this,
                           &Decoration::on_request_mode);
    m_destroy.connect(&m_handle->events.destroy, this, &Decoration::on_destroy);

    apply(); // in case the window already had its first commit
}

void
Decoration::apply()
{
    // Setting the mode sends a configure, which is invalid before the
    // first commit
    if (m_handle->toplevel->base->initialized)
    {
        if (m_muwm.config.client_side_decorations)
            wlr_xdg_toplevel_decoration_v1_set_mode(
                m_handle, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
        else
            wlr_xdg_toplevel_decoration_v1_set_mode(
                m_handle, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
}

void
Decoration::on_commit(void *)
{
    if (m_handle->toplevel->base->initial_commit)
        apply();
}

void
Decoration::on_request_mode(void *)
{
    apply(); // whatever the app asks for, the answer is the same
}

void
Decoration::on_destroy(void *)
{
    m_muwm.remove_decoration(this);
}
