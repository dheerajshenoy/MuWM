#include "Mouse.hpp"

Mouse::Mouse(MuWM &muwm) : muwm(muwm), cursor(wlr_cursor_create())
{
    // TODO: Make the cursor size configurable
    xcursor_manager = wlr_xcursor_manager_create(nullptr, 24);

    wlr_cursor_attach_output_layout(cursor, muwm.output_layout());
    motion.connect(&cursor->events.motion, this, &Mouse::on_motion);
    motion_absolute.connect(&cursor->events.motion_absolute, this,
                            &Mouse::on_motion_absolute);
    button.connect(&cursor->events.button, this, &Mouse::on_button);
    axis.connect(&cursor->events.axis, this, &Mouse::on_axis);
    frame.connect(&cursor->events.frame, this, &Mouse::on_frame);
    set_cursor.connect(&muwm.seat()->events.request_set_cursor, this,
                       &Mouse::on_set_cursor);
}

Mouse::~Mouse()
{
    // wlroots asserts that no listeners remain on destroy
    motion.disconnect();
    motion_absolute.disconnect();
    button.disconnect();
    axis.disconnect();
    frame.disconnect();
    set_cursor.disconnect();

    wlr_xcursor_manager_destroy(xcursor_manager);
    wlr_cursor_destroy(cursor);
}

void
Mouse::on_motion(wlr_pointer_motion_event *e)
{
    wlr_cursor_move(cursor, &e->pointer->base, e->delta_x, e->delta_y);
    process_motion(e->time_msec);
}

void
Mouse::on_motion_absolute(wlr_pointer_motion_absolute_event *e)
{
    // The nested backend uses this one
    wlr_cursor_warp_absolute(cursor, &e->pointer->base, e->x, e->y);
    process_motion(e->time_msec);
}

wlr_surface *
Mouse::surface_at(double *sx, double *sy)
{
    wlr_scene_node *node = wlr_scene_node_at(&muwm.scene()->tree.node,
                                             cursor->x, cursor->y, sx, sy);
    if (!node || node->type != WLR_SCENE_NODE_BUFFER)
        return nullptr;

    auto *surface
        = wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
    return surface ? surface->surface : nullptr;
}

void
Mouse::process_motion(uint32_t time)
{
    double sx, sy;
    if (wlr_surface *surface = surface_at(&sx, &sy))
    {
        wlr_seat_pointer_notify_enter(muwm.seat(), surface, sx, sy);
        wlr_seat_pointer_notify_motion(muwm.seat(), time, sx, sy);
    }
    else
    {
        wlr_cursor_set_xcursor(cursor, xcursor_manager, "default");
        wlr_seat_pointer_clear_focus(muwm.seat());
    }
}

void
Mouse::on_button(wlr_pointer_button_event *e)
{
    wlr_seat_pointer_notify_button(muwm.seat(), e->time_msec, e->button,
                                   e->state);

    double sx, sy;
    if (e->state == WL_POINTER_BUTTON_STATE_PRESSED)
    {
        if (wlr_surface *surface = surface_at(&sx, &sy))
            muwm.focus(surface);
    }
}

void
Mouse::on_axis(wlr_pointer_axis_event *e)
{
    wlr_seat_pointer_notify_axis(muwm.seat(), e->time_msec, e->orientation,
                                 e->delta, e->delta_discrete, e->source,
                                 e->relative_direction);
}

void
Mouse::on_frame(void *)
{
    wlr_seat_pointer_notify_frame(muwm.seat());
}

void
Mouse::on_set_cursor(wlr_seat_pointer_request_set_cursor_event *e)
{
    // Only the window under the pointer may change the cursor image
    if (e->seat_client == muwm.seat()->pointer_state.focused_client)
        wlr_cursor_set_surface(cursor, e->surface, e->hotspot_x, e->hotspot_y);
}
