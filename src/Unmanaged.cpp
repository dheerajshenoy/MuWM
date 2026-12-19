#include "Unmanaged.hpp"
#ifdef WITH_XWAYLAND
#include "MuWM.hpp"

Unmanaged::Unmanaged(MuWM &muwm, wlr_xwayland_surface *xs)
    : m_muwm(muwm), m_xsurface(xs)
{
    m_tree = wlr_scene_tree_create(&m_muwm.scene()->tree);
    wlr_scene_node_set_enabled(&m_tree->node, false);

    m_associate.connect(&xs->events.associate, this, &Unmanaged::on_associate);
    m_dissociate.connect(&xs->events.dissociate, this,
                         &Unmanaged::on_dissociate);
    m_set_geometry.connect(&xs->events.set_geometry, this,
                           &Unmanaged::on_set_geometry);
    m_request_configure.connect(&xs->events.request_configure, this,
                                &Unmanaged::on_request_configure);
    m_destroy.connect(&xs->events.destroy, this, &Unmanaged::on_destroy);

    if (xs->surface)
        on_associate(nullptr);
}

void
Unmanaged::on_associate(void *)
{
    wlr_surface *s = m_xsurface->surface;
    wlr_scene_surface_create(m_tree, s);
    m_map.connect(&s->events.map, this, &Unmanaged::on_map);
    m_unmap.connect(&s->events.unmap, this, &Unmanaged::on_unmap);
}

void
Unmanaged::on_dissociate(void *)
{
    m_map.disconnect();
    m_unmap.disconnect();
}

void
Unmanaged::on_map(void *)
{
    wlr_scene_node_set_position(&m_tree->node, m_xsurface->x, m_xsurface->y);
    wlr_scene_node_set_enabled(&m_tree->node, true);
    wlr_scene_node_raise_to_top(&m_tree->node);

    // Some override-redirect windows (rofi, dzen) need the keyboard
    if (wlr_xwayland_surface_override_redirect_wants_focus(m_xsurface)
        && wlr_xwayland_surface_icccm_input_model(m_xsurface)
               != WLR_ICCCM_INPUT_MODEL_NONE)
        if (wlr_keyboard *kb = wlr_seat_get_keyboard(m_muwm.seat()))
            wlr_seat_keyboard_notify_enter(m_muwm.seat(), m_xsurface->surface,
                                           kb->keycodes, kb->num_keycodes,
                                           &kb->modifiers);
}

void
Unmanaged::on_unmap(void *)
{
    wlr_scene_node_set_enabled(&m_tree->node, false);
    if (m_muwm.seat()->keyboard_state.focused_surface == m_xsurface->surface)
        m_muwm.refocus();
}

void
Unmanaged::on_set_geometry(void *)
{
    wlr_scene_node_set_position(&m_tree->node, m_xsurface->x, m_xsurface->y);
}

void
Unmanaged::on_request_configure(wlr_xwayland_surface_configure_event *e)
{
    wlr_xwayland_surface_configure(m_xsurface, e->x, e->y, e->width, e->height);
}

void
Unmanaged::on_destroy(void *)
{
    wlr_scene_node_destroy(&m_tree->node);
    m_muwm.remove_unmanaged(this);
}
#endif
