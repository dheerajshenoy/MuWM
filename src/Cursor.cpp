#include "Cursor.hpp"

#include "Output.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"

#include <algorithm>
#include <cmath>
#include <libinput.h>
#include <linux/input-event-codes.h>

Cursor::Cursor(MuWM &muwm) : m_muwm(muwm), m_cursor(wlr_cursor_create())
{
    m_xcursor_manager = wlr_xcursor_manager_create(
        m_muwm.config.cursor.theme.c_str(), m_muwm.config.cursor.size);

    m_cursor_shape_manager
        = wlr_cursor_shape_manager_v1_create(m_muwm.display(), 2);

    wlr_cursor_attach_output_layout(m_cursor, m_muwm.output_layout());
    m_motion.connect(&m_cursor->events.motion, this, &Cursor::on_motion);
    m_motion_absolute.connect(&m_cursor->events.motion_absolute, this,
                              &Cursor::on_motion_absolute);
    m_button.connect(&m_cursor->events.button, this, &Cursor::on_button);
    m_axis.connect(&m_cursor->events.axis, this, &Cursor::on_axis);
    m_frame.connect(&m_cursor->events.frame, this, &Cursor::on_frame);
    m_set_cursor.connect(&m_muwm.seat()->events.request_set_cursor, this,
                         &Cursor::on_set_cursor);
    m_request_set_shape.connect(
        &m_cursor_shape_manager->events.request_set_shape, this,
        &Cursor::on_set_cursor_shape);
    m_pinch_begin.connect(&m_cursor->events.pinch_begin, this,
                          &Cursor::on_pinch_begin);
    m_pinch_update.connect(&m_cursor->events.pinch_update, this,
                           &Cursor::on_pinch_update);
    m_pinch_end.connect(&m_cursor->events.pinch_end, this,
                        &Cursor::on_pinch_end);

    m_swipe_begin.connect(&m_cursor->events.swipe_begin, this,
                          &Cursor::on_swipe_begin);
    m_swipe_update.connect(&m_cursor->events.swipe_update, this,
                           &Cursor::on_swipe_update);
    m_swipe_end.connect(&m_cursor->events.swipe_end, this,
                        &Cursor::on_swipe_end);
    m_hold_begin.connect(&m_cursor->events.hold_begin, this,
                         &Cursor::on_hold_begin);
    m_hold_end.connect(&m_cursor->events.hold_end, this, &Cursor::on_hold_end);
}

Cursor::~Cursor()
{
    m_motion.disconnect();
    m_motion_absolute.disconnect();
    m_button.disconnect();
    m_axis.disconnect();
    m_frame.disconnect();
    m_set_cursor.disconnect();
    m_request_set_shape.disconnect();
    m_pinch_begin.disconnect();
    m_pinch_update.disconnect();
    m_pinch_end.disconnect();
    m_swipe_begin.disconnect();
    m_swipe_update.disconnect();
    m_swipe_end.disconnect();
    m_hold_begin.disconnect();
    m_hold_end.disconnect();

    wlr_xcursor_manager_destroy(m_xcursor_manager);
    wlr_cursor_destroy(m_cursor);
}

void
Cursor::on_motion(wlr_pointer_motion_event *e)
{
    wlr_relative_pointer_manager_v1_send_relative_motion(
        m_muwm.relative_pointer_manager(), m_muwm.seat(),
        static_cast<uint64_t>(e->time_msec) * 1000, e->delta_x, e->delta_y,
        e->unaccel_dx, e->unaccel_dy);

    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());

    const auto *constraint = m_muwm.active_pointer_constraint();
    if (constraint && constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED)
        return;

    double dx = e->delta_x, dy = e->delta_y;

    // A confined pointer moves, but only as far as the region allows
    if (constraint && constraint->type == WLR_POINTER_CONSTRAINT_V1_CONFINED)
    {
        double sx, sy, cx = 0, cy = 0;
        wlr_surface *surface = surface_at(&sx, &sy);

        if (surface == constraint->surface
            && wlr_region_confine(&constraint->region, sx, sy, sx + dx, sy + dy,
                                  &cx, &cy))
        {
            dx = cx - sx;
            dy = cy - sy;
        }
    }

    wlr_cursor_move(m_cursor, &e->pointer->base, dx, dy);
    m_muwm.set_current_output(m_muwm.output_under_cursor());
    process_motion(e->time_msec);
}

void
Cursor::on_motion_absolute(wlr_pointer_motion_absolute_event *e)
{
    const auto *constraint = m_muwm.active_pointer_constraint();
    if (constraint && constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED)
        return;

    // The nested backend uses this one
    wlr_cursor_warp_absolute(m_cursor, &e->pointer->base, e->x, e->y);
    m_muwm.set_current_output(m_muwm.output_under_cursor());

    process_motion(e->time_msec);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

wlr_surface *
Cursor::surface_at(double *sx, double *sy)
{
    wlr_scene_node *node{nullptr};
    if (m_muwm.locked())
    {
        node = wlr_scene_node_at(&m_muwm.lock_tree()->node, m_cursor->x,
                                 m_cursor->y, sx, sy);
    }
    else
    {
        wlr_scene_node_set_enabled(&m_muwm.drag_icon_tree()->node, false);
        node = wlr_scene_node_at(&m_muwm.scene()->tree.node, m_cursor->x,
                                 m_cursor->y, sx, sy);
        wlr_scene_node_set_enabled(&m_muwm.drag_icon_tree()->node, true);
    }

    if (!node || node->type != WLR_SCENE_NODE_BUFFER)
        return nullptr;

    auto *surface
        = wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));

    return surface ? surface->surface : nullptr;
}

void
Cursor::process_motion(uint32_t time)
{
    if (m_grab != Grab::None)
    {
        update_grab();
        return;
    }

    double sx, sy;
    if (wlr_surface *surface = surface_at(&sx, &sy))
    {
        m_muwm.focus_lock_surface(surface); // no-op unless locked

        // If the pointer moves to a different window, and focus-follows-mouse
        // is enabled, move keyboard focus to that window. If the pointer moves
        // within the same window, don't change keyboard focus.
        wlr_surface *previous = m_muwm.seat()->pointer_state.focused_surface;
        if (m_muwm.config.focus_follows_mouse
            && (!previous
                || MuWM::window_surface(surface)
                       != MuWM::window_surface(previous)))
            m_muwm.focus(surface);

        wlr_seat_pointer_notify_enter(m_muwm.seat(), surface, sx, sy);
        wlr_seat_pointer_notify_motion(m_muwm.seat(), time, sx, sy);

        m_muwm.set_active_pointer_constraint(
            wlr_pointer_constraints_v1_constraint_for_surface(
                m_muwm.pointer_constraints(), surface, m_muwm.seat()));
    }
    else
    {
        wlr_cursor_set_xcursor(m_cursor, m_xcursor_manager, "default");
        wlr_seat_pointer_clear_focus(m_muwm.seat());
        m_muwm.set_active_pointer_constraint(nullptr);
    }

    wlr_scene_node_set_position(&m_muwm.drag_icon_tree()->node,
                                static_cast<int>(m_cursor->x),
                                static_cast<int>(m_cursor->y));
}

void
Cursor::on_button(wlr_pointer_button_event *e)
{
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());

    if (e->state == WL_POINTER_BUTTON_STATE_RELEASED)
    {
        // Always forward releases, so the seat's button count stays right
        wlr_seat_pointer_notify_button(m_muwm.seat(), e->time_msec, e->button,
                                       e->state);
        if (m_grab != Grab::None)
        {
            end_grab();
            process_motion(e->time_msec);
        }
        return;
    }

    if (m_grab != Grab::None)
        return;

    m_muwm.set_current_output(m_muwm.output_under_cursor());

    double sx, sy;
    wlr_surface *surface = surface_at(&sx, &sy);
    if (surface)
        m_muwm.focus(surface);

    wlr_keyboard *kb = wlr_seat_get_keyboard(m_muwm.seat());
    if (surface && kb && (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_LOGO))
    {
        if (Toplevel *t = m_muwm.toplevel_for(surface))
        {
            if (e->button == BTN_LEFT)
            {
                begin_grab(*t, Grab::Move, 0);
                return;
            }
            if (e->button == BTN_RIGHT)
            {

                uint32_t edge_flags = WLR_EDGE_NONE;

                int lx = 0, ly = 0;
                wlr_scene_node_coords(&t->tree()->node, &lx, &ly);
                wlr_box &geometry = t->xdg_toplevel()->base->geometry;

                const int center_x = lx + geometry.width / 2;
                const int center_y = ly + geometry.height / 2;

                edge_flags
                    |= m_cursor->x < center_x ? WLR_EDGE_LEFT : WLR_EDGE_RIGHT;
                edge_flags
                    |= m_cursor->y < center_y ? WLR_EDGE_TOP : WLR_EDGE_BOTTOM;

                begin_grab(*t, Grab::Resize, edge_flags);
                return;
            }
        }
    }

    wlr_seat_pointer_notify_button(m_muwm.seat(), e->time_msec, e->button,
                                   e->state);
}

void
Cursor::on_axis(wlr_pointer_axis_event *e)
{
    const float factor = e->source == WL_POINTER_AXIS_SOURCE_FINGER
                             ? m_muwm.config.touchpad.scroll_factor
                             : m_muwm.config.mouse.scroll_factor;

    wlr_seat_pointer_notify_axis(
        m_muwm.seat(), e->time_msec, e->orientation, e->delta * factor,
        static_cast<int32_t>(std::lround(e->delta_discrete * factor)),
        e->source, e->relative_direction);

    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_frame(void *)
{
    wlr_seat_pointer_notify_frame(m_muwm.seat());
}

void
Cursor::on_set_cursor(wlr_seat_pointer_request_set_cursor_event *e)
{
    // Only the window under the pointer may change the cursor image
    if (e->seat_client == m_muwm.seat()->pointer_state.focused_client)
        wlr_cursor_set_surface(m_cursor, e->surface, e->hotspot_x,
                               e->hotspot_y);
}

void
Cursor::begin_grab(Toplevel &t, Grab mode, uint32_t edges)
{
    if (t.is_fullscreen() || t.xdg_toplevel()->scheduled.maximized)
        return;

    m_grabbed_is_tiled = t.is_tiled();
    const wlr_box &geo = t.xdg_toplevel()->base->geometry;

    m_grab       = mode;
    m_grabbed    = &t;
    m_grab_edges = edges;
    m_grab_x     = m_cursor->x;
    m_grab_y     = m_cursor->y;
    m_grab_box   = {t.tree()->node.x, t.tree()->node.y, geo.width, geo.height};

    if (m_grabbed_is_tiled && mode == Grab::Resize)
    {
        m_master_ratio_on_grab = t.workspace()->master_ratio();

        if (auto [upper, lower] = resize_pair(); upper)
        {
            m_upper_weight_on_grab = upper->height_weight();
            m_lower_weight_on_grab = lower->height_weight();
        }
    }

    // Each output's layers are separate siblings under the scene root, so a
    // window left in its own output's tree is hidden behind the layers of
    // outputs created later. Carry it in the root, above all of them, in
    // layout coordinates until the grab ends
    if (mode == Grab::Move)
    {
        int lx = 0, ly = 0;
        wlr_scene_node_coords(&t.tree()->node, &lx, &ly);

        m_grab_box.x = lx;
        m_grab_box.y = ly;

        if (t.is_tiled())
        {
            t.set_float_box(m_grab_box);
            t.set_floating(true);
        }

        wlr_scene_node_reparent(&t.tree()->node, &m_muwm.scene()->tree);
        wlr_scene_node_set_position(&t.tree()->node, lx, ly);
        wlr_scene_node_raise_to_top(&t.tree()->node);
    }

    if (mode == Grab::Resize)
        wlr_xdg_toplevel_set_resizing(t.xdg_toplevel(), true);

    wlr_seat_pointer_clear_focus(m_muwm.seat());
    wlr_cursor_set_xcursor(
        m_cursor, m_xcursor_manager,
        mode == Grab::Move
            ? "grabbing"
            : wlr_xcursor_get_resize_name(static_cast<wlr_edges>(edges)));
}

void
Cursor::end_grab()
{
    if (m_grab == Grab::None)
        return;

    if (m_grab == Grab::Resize)
        wlr_xdg_toplevel_set_resizing(m_grabbed->xdg_toplevel(), false);

    Toplevel &t = *m_grabbed;
    if (t.workspace())
    {
        // Positions are relative to the parent tree, so note where the window
        // is on screen before it changes parent
        int lx = 0, ly = 0;
        wlr_scene_node_coords(&t.tree()->node, &lx, &ly);

        Output *dest = m_muwm.output_under_cursor();
        if (dest && t.workspace()->output() != dest)
            dest->move_to_workspace(t, dest->active_workspace());
        else if (m_grab == Grab::Move)
            wlr_scene_node_reparent(&t.tree()->node, t.get_tree());

        int px = 0, py = 0;
        wlr_scene_node_coords(&t.tree()->node.parent->node, &px, &py);
        wlr_scene_node_set_position(&t.tree()->node, lx - px, ly - py);
    }

    if (m_grabbed_is_tiled)
    {
        if (m_grab == Grab::Move)
        {
            m_grabbed->set_floating(false);
            m_grabbed->reset_float_box();
        }
    }

    m_grab             = Grab::None;
    m_grabbed          = nullptr;
    m_grabbed_is_tiled = false;
}

void
Cursor::update_grab()
{
    const int &dx = m_cursor->x - m_grab_x;
    const int &dy = m_cursor->y - m_grab_y;

    if (m_grab == Grab::Move)
    {
        wlr_scene_node_set_position(&m_grabbed->tree()->node, m_grab_box.x + dx,
                                    m_grab_box.y + dy);
        return;
    }

    int width  = m_grab_box.width;
    int height = m_grab_box.height;

    if (m_grabbed_is_tiled)
    {
        Workspace &ws      = *m_grabbed->workspace();
        const wlr_box area = ws.usable_area();

        if (auto [upper, lower] = resize_pair(); upper)
        {
            float total = 0.0f;
            for (const Toplevel *t : ws.column_of(*m_grabbed))
                total += t->height_weight();

            constexpr float min_weight = 0.1f;
            const float delta
                = std::clamp(dy / static_cast<float>(area.height) * total,
                             min_weight - m_upper_weight_on_grab,
                             m_lower_weight_on_grab - min_weight);

            upper->set_height_weight(m_upper_weight_on_grab + delta);
            lower->set_height_weight(m_lower_weight_on_grab - delta);
        }

        // This also re-arranges, which applies the new weights
        ws.set_master_ratio(m_master_ratio_on_grab
                            + dx / static_cast<float>(area.width));
        return;
    }

    if (m_grab_edges & WLR_EDGE_LEFT)
        width -= dx;
    if (m_grab_edges & WLR_EDGE_RIGHT)
        width += dx;
    if (m_grab_edges & WLR_EDGE_TOP)
        height -= dy;
    if (m_grab_edges & WLR_EDGE_BOTTOM)
        height += dy;

    auto *xdg_toplevel = m_grabbed->xdg_toplevel();
    const auto &limits = xdg_toplevel->current;
    width              = std::max({width, limits.min_width, 100});
    height             = std::max({height, limits.min_height, 100});

    const auto &asked = xdg_toplevel->scheduled;
    if (width == asked.width && height == asked.height)
        return;

    wlr_xdg_toplevel_set_size(xdg_toplevel, width, height);
}

void
Cursor::on_toplevel_commit(Toplevel &t)
{
    if (m_grab != Grab::Resize || m_grabbed != &t || m_grabbed_is_tiled)
        return;

    const wlr_box &geo = t.xdg_toplevel()->base->geometry;
    int x = t.tree()->node.x, y = t.tree()->node.y;

    if (m_grab_edges & WLR_EDGE_LEFT)
        x = m_grab_box.x + m_grab_box.width - geo.width;
    if (m_grab_edges & WLR_EDGE_TOP)
        y = m_grab_box.y + m_grab_box.height - geo.height;

    wlr_scene_node_set_position(&t.tree()->node, x, y);
}

void
Cursor::on_set_cursor_shape(
    wlr_cursor_shape_manager_v1_request_set_shape_event *e)
{
    if (e->seat_client == m_muwm.seat()->pointer_state.focused_client)
        if (e->device_type == WLR_CURSOR_SHAPE_MANAGER_V1_DEVICE_TYPE_POINTER)
            wlr_cursor_set_xcursor(m_cursor, m_xcursor_manager,
                                   wlr_cursor_shape_v1_name(e->shape));
}

void
Cursor::reload_theme()
{
    wlr_xcursor_manager *old = m_xcursor_manager;

    m_xcursor_manager = wlr_xcursor_manager_create(
        m_muwm.config.cursor.theme.c_str(), m_muwm.config.cursor.size);
    if (!m_xcursor_manager)
    {
        wlr_log(WLR_ERROR, "Failed to reload the cursor theme");
        m_xcursor_manager = old;
        return;
    }

    // wlr_cursor keeps a pointer to the manager it was last given, so hand
    // it the new one before the old one is destroyed
    wlr_cursor_set_xcursor(m_cursor, m_xcursor_manager, "default");
    wlr_xcursor_manager_destroy(old);
}

void
Cursor::on_pinch_begin(wlr_pointer_pinch_begin_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_begin(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_pinch_update(wlr_pointer_pinch_update_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_update(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->dx, e->dy,
        e->scale, e->rotation);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_pinch_end(wlr_pointer_pinch_end_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_end(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_swipe_begin(wlr_pointer_swipe_begin_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_begin(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_swipe_update(wlr_pointer_swipe_update_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_update(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->dx, e->dy);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_swipe_end(wlr_pointer_swipe_end_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_end(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_hold_begin(wlr_pointer_hold_begin_event *e)
{
    wlr_pointer_gestures_v1_send_hold_begin(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

void
Cursor::on_hold_end(wlr_pointer_hold_end_event *e)
{
    wlr_pointer_gestures_v1_send_hold_end(
        m_muwm.pointer_gestures(), m_muwm.seat(), e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(m_muwm.idle_notifier(), m_muwm.seat());
}

nlohmann::json
Cursor::to_json() const
{
    nlohmann::json j;
    j["x"]     = m_cursor->x;
    j["y"]     = m_cursor->y;
    j["theme"] = m_muwm.config.cursor.theme;
    j["size"]  = m_muwm.config.cursor.size;
    return j;
}

std::pair<Toplevel *, Toplevel *>
Cursor::resize_pair() const
{
    const auto column = m_grabbed->workspace()->column_of(*m_grabbed);
    if (column.size() < 2)
        return {nullptr, nullptr};

    const size_t i
        = std::find(column.begin(), column.end(), m_grabbed) - column.begin();

    // Move the border on the grabbed side, or the other one if there is no
    // neighbour there
    const bool use_above
        = i > 0 && ((m_grab_edges & WLR_EDGE_TOP) || i == column.size() - 1);
    const size_t upper = use_above ? i - 1 : i;

    return {column[upper], column[upper + 1]};
}
