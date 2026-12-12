#include "Cursor.hpp"

#include "Toplevel.hpp"

#include <algorithm>
#include <cmath>
#include <libinput.h>
#include <linux/input-event-codes.h>

Cursor::Cursor(MuWM &muwm) : muwm(muwm), cursor(wlr_cursor_create())
{
    xcursor_manager = wlr_xcursor_manager_create(
        muwm.config.cursor.theme.c_str(), muwm.config.cursor.size);

    cursor_shape_manager
        = wlr_cursor_shape_manager_v1_create(muwm.display(), 2);

    wlr_cursor_attach_output_layout(cursor, muwm.output_layout());
    motion.connect(&cursor->events.motion, this, &Cursor::on_motion);
    motion_absolute.connect(&cursor->events.motion_absolute, this,
                            &Cursor::on_motion_absolute);
    button.connect(&cursor->events.button, this, &Cursor::on_button);
    axis.connect(&cursor->events.axis, this, &Cursor::on_axis);
    frame.connect(&cursor->events.frame, this, &Cursor::on_frame);
    set_cursor.connect(&muwm.seat()->events.request_set_cursor, this,
                       &Cursor::on_set_cursor);
    request_set_shape.connect(&cursor_shape_manager->events.request_set_shape,
                              this, &Cursor::on_set_cursor_shape);
    pinch_begin.connect(&cursor->events.pinch_begin, this,
                        &Cursor::on_pinch_begin);
    pinch_update.connect(&cursor->events.pinch_update, this,
                         &Cursor::on_pinch_update);
    pinch_end.connect(&cursor->events.pinch_end, this, &Cursor::on_pinch_end);

    swipe_begin.connect(&cursor->events.swipe_begin, this,
                        &Cursor::on_swipe_begin);
    swipe_update.connect(&cursor->events.swipe_update, this,
                         &Cursor::on_swipe_update);
    swipe_end.connect(&cursor->events.swipe_end, this, &Cursor::on_swipe_end);
    hold_begin.connect(&cursor->events.hold_begin, this,
                       &Cursor::on_hold_begin);
    hold_end.connect(&cursor->events.hold_end, this, &Cursor::on_hold_end);
}

Cursor::~Cursor()
{
    motion.disconnect();
    motion_absolute.disconnect();
    button.disconnect();
    axis.disconnect();
    frame.disconnect();
    set_cursor.disconnect();
    request_set_shape.disconnect();
    pinch_begin.disconnect();
    pinch_update.disconnect();
    pinch_end.disconnect();
    swipe_begin.disconnect();
    swipe_update.disconnect();
    swipe_end.disconnect();
    hold_begin.disconnect();
    hold_end.disconnect();

    wlr_xcursor_manager_destroy(xcursor_manager);
    wlr_cursor_destroy(cursor);
}

void
Cursor::on_motion(wlr_pointer_motion_event *e)
{
    wlr_relative_pointer_manager_v1_send_relative_motion(
        muwm.relative_pointer_manager(), muwm.seat(),
        static_cast<uint64_t>(e->time_msec) * 1000, e->delta_x, e->delta_y,
        e->unaccel_dx, e->unaccel_dy);

    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());

    const auto *constraint = muwm.active_pointer_constraint();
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

    wlr_cursor_move(cursor, &e->pointer->base, dx, dy);
    process_motion(e->time_msec);
}

void
Cursor::on_motion_absolute(wlr_pointer_motion_absolute_event *e)
{
    const auto *constraint = muwm.active_pointer_constraint();
    if (constraint && constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED)
        return;

    // The nested backend uses this one
    wlr_cursor_warp_absolute(cursor, &e->pointer->base, e->x, e->y);

    process_motion(e->time_msec);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

wlr_surface *
Cursor::surface_at(double *sx, double *sy)
{
    wlr_scene_node *node{nullptr};
    if (muwm.locked())
    {
        node = wlr_scene_node_at(&muwm.lock_tree()->node, cursor->x, cursor->y,
                                 sx, sy);
    }
    else
    {
        wlr_scene_node_set_enabled(&muwm.drag_icon_tree()->node, false);
        node = wlr_scene_node_at(&muwm.scene()->tree.node, cursor->x, cursor->y,
                                 sx, sy);
        wlr_scene_node_set_enabled(&muwm.drag_icon_tree()->node, true);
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
    if (grab != Grab::None)
    {
        update_grab();
        return;
    }

    double sx, sy;
    if (wlr_surface *surface = surface_at(&sx, &sy))
    {
        muwm.focus_lock_surface(surface); // no-op unless locked

        if (muwm.config.focus_follows_mouse)
            muwm.focus(surface);
        wlr_seat_pointer_notify_enter(muwm.seat(), surface, sx, sy);
        wlr_seat_pointer_notify_motion(muwm.seat(), time, sx, sy);

        muwm.set_active_pointer_constraint(
            wlr_pointer_constraints_v1_constraint_for_surface(
                muwm.pointer_constraints(), surface, muwm.seat()));
    }
    else
    {
        wlr_cursor_set_xcursor(cursor, xcursor_manager, "default");
        wlr_seat_pointer_clear_focus(muwm.seat());
        muwm.set_active_pointer_constraint(nullptr);
    }

    wlr_scene_node_set_position(&muwm.drag_icon_tree()->node,
                                static_cast<int>(cursor->x),
                                static_cast<int>(cursor->y));
}

void
Cursor::on_button(wlr_pointer_button_event *e)
{
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());

    if (e->state == WL_POINTER_BUTTON_STATE_RELEASED)
    {
        // Always forward releases, so the seat's button count stays right
        wlr_seat_pointer_notify_button(muwm.seat(), e->time_msec, e->button,
                                       e->state);
        if (grab != Grab::None)
        {
            end_grab();
            process_motion(e->time_msec);
        }
        return;
    }

    if (grab != Grab::None)
        return;

    double sx, sy;
    wlr_surface *surface = surface_at(&sx, &sy);
    if (surface)
        muwm.focus(surface);

    wlr_keyboard *kb = wlr_seat_get_keyboard(muwm.seat());
    if (surface && kb && (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_LOGO))
    {
        if (Toplevel *t = muwm.toplevel_for(surface))
        {
            if (e->button == BTN_LEFT)
            {
                begin_grab(*t, Grab::Move, 0);
                return;
            }
            if (e->button == BTN_RIGHT)
            {
                begin_grab(*t, Grab::Resize, WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM);
                return;
            }
        }
    }

    wlr_seat_pointer_notify_button(muwm.seat(), e->time_msec, e->button,
                                   e->state);
}

void
Cursor::on_axis(wlr_pointer_axis_event *e)
{
    const float factor = e->source == WL_POINTER_AXIS_SOURCE_FINGER
                             ? muwm.config.touchpad.scroll_factor
                             : muwm.config.mouse.scroll_factor;

    wlr_seat_pointer_notify_axis(
        muwm.seat(), e->time_msec, e->orientation, e->delta * factor,
        static_cast<int32_t>(std::lround(e->delta_discrete * factor)),
        e->source, e->relative_direction);

    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_frame(void *)
{
    wlr_seat_pointer_notify_frame(muwm.seat());
}

void
Cursor::on_set_cursor(wlr_seat_pointer_request_set_cursor_event *e)
{
    // Only the window under the pointer may change the cursor image
    if (e->seat_client == muwm.seat()->pointer_state.focused_client)
        wlr_cursor_set_surface(cursor, e->surface, e->hotspot_x, e->hotspot_y);
}

void
Cursor::begin_grab(Toplevel &t, Grab mode, uint32_t edges)
{
    if (t.is_fullscreen() || t.xdg_toplevel->scheduled.maximized)
        return;

    const wlr_box &geo = t.xdg_toplevel->base->geometry;

    grab       = mode;
    grabbed    = &t;
    grab_edges = edges;
    grab_x     = cursor->x;
    grab_y     = cursor->y;
    grab_box   = {t.tree->node.x, t.tree->node.y, geo.width, geo.height};

    if (mode == Grab::Resize)
        wlr_xdg_toplevel_set_resizing(t.xdg_toplevel, true);

    wlr_seat_pointer_clear_focus(muwm.seat());
    wlr_cursor_set_xcursor(cursor, xcursor_manager,
                           mode == Grab::Move ? "grabbing" : "se-resize");
}

void
Cursor::end_grab()
{
    if (grab == Grab::Resize)
        wlr_xdg_toplevel_set_resizing(grabbed->xdg_toplevel, false);

    grab    = Grab::None;
    grabbed = nullptr;
}

void
Cursor::update_grab()
{
    const int dx = cursor->x - grab_x;
    const int dy = cursor->y - grab_y;

    if (grab == Grab::Move)
    {
        wlr_scene_node_set_position(&grabbed->tree->node, grab_box.x + dx,
                                    grab_box.y + dy);
        return;
    }

    int width = grab_box.width, height = grab_box.height;
    if (grab_edges & WLR_EDGE_LEFT)
        width -= dx;
    if (grab_edges & WLR_EDGE_RIGHT)
        width += dx;
    if (grab_edges & WLR_EDGE_TOP)
        height -= dy;
    if (grab_edges & WLR_EDGE_BOTTOM)
        height += dy;

    const auto &limits = grabbed->xdg_toplevel->current;
    width              = std::max({width, limits.min_width, 100});
    height             = std::max({height, limits.min_height, 100});

    wlr_xdg_toplevel_set_size(grabbed->xdg_toplevel, width, height);
}

void
Cursor::on_toplevel_commit(Toplevel &t)
{
    if (grab != Grab::Resize || grabbed != &t)
        return;

    const wlr_box &geo = t.xdg_toplevel->base->geometry;
    int x = t.tree->node.x, y = t.tree->node.y;

    if (grab_edges & WLR_EDGE_LEFT)
        x = grab_box.x + grab_box.width - geo.width;
    if (grab_edges & WLR_EDGE_TOP)
        y = grab_box.y + grab_box.height - geo.height;

    wlr_scene_node_set_position(&t.tree->node, x, y);
}

void
Cursor::on_set_cursor_shape(
    wlr_cursor_shape_manager_v1_request_set_shape_event *e)
{
    if (e->seat_client == muwm.seat()->pointer_state.focused_client)
        if (e->device_type == WLR_CURSOR_SHAPE_MANAGER_V1_DEVICE_TYPE_POINTER)
            wlr_cursor_set_xcursor(cursor, xcursor_manager,
                                   wlr_cursor_shape_v1_name(e->shape));
}

void
Cursor::reload_theme()
{
    wlr_xcursor_manager *old = xcursor_manager;

    xcursor_manager = wlr_xcursor_manager_create(
        muwm.config.cursor.theme.c_str(), muwm.config.cursor.size);
    if (!xcursor_manager)
    {
        wlr_log(WLR_ERROR, "Failed to reload the cursor theme");
        xcursor_manager = old;
        return;
    }

    // wlr_cursor keeps a pointer to the manager it was last given, so hand it
    // the new one before the old one is destroyed
    wlr_cursor_set_xcursor(cursor, xcursor_manager, "default");
    wlr_xcursor_manager_destroy(old);
}

void
Cursor::on_pinch_begin(wlr_pointer_pinch_begin_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_begin(
        muwm.pointer_gestures(), muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_pinch_update(wlr_pointer_pinch_update_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_update(muwm.pointer_gestures(),
                                              muwm.seat(), e->time_msec, e->dx,
                                              e->dy, e->scale, e->rotation);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_pinch_end(wlr_pointer_pinch_end_event *e)
{
    wlr_pointer_gestures_v1_send_pinch_end(muwm.pointer_gestures(), muwm.seat(),
                                           e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_swipe_begin(wlr_pointer_swipe_begin_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_begin(
        muwm.pointer_gestures(), muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_swipe_update(wlr_pointer_swipe_update_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_update(
        muwm.pointer_gestures(), muwm.seat(), e->time_msec, e->dx, e->dy);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_swipe_end(wlr_pointer_swipe_end_event *e)
{
    wlr_pointer_gestures_v1_send_swipe_end(muwm.pointer_gestures(), muwm.seat(),
                                           e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_hold_begin(wlr_pointer_hold_begin_event *e)
{
    wlr_pointer_gestures_v1_send_hold_begin(
        muwm.pointer_gestures(), muwm.seat(), e->time_msec, e->fingers);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}

void
Cursor::on_hold_end(wlr_pointer_hold_end_event *e)
{
    wlr_pointer_gestures_v1_send_hold_end(muwm.pointer_gestures(), muwm.seat(),
                                          e->time_msec, e->cancelled);
    wlr_idle_notifier_v1_notify_activity(muwm.idle_notifier(), muwm.seat());
}
