#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

struct Cursor
{
    enum class Grab
    {
        None = 0,
        Move,
        Resize
    };

    explicit Cursor(MuWM &muwm);
    ~Cursor();

    // Rebuild the xcursor theme from the config (theme and size changed)
    void reload_theme();

    MuWM &muwm;
    wlr_cursor *cursor{nullptr};
    wlr_xcursor_manager *xcursor_manager{nullptr};
    wlr_cursor_shape_manager_v1 *cursor_shape_manager{nullptr};

    Grab grab{Grab::None};
    Toplevel *grabbed{nullptr};
    double grab_x{0}, grab_y{0}; // pointer position at the start
    wlr_box grab_box{};          // window position and size at the start
    uint32_t grab_edges{0};      // edges being resized

    Listener<Cursor, wlr_pointer_motion_event> motion;
    Listener<Cursor, wlr_pointer_motion_absolute_event> motion_absolute;
    Listener<Cursor, wlr_pointer_button_event> button;
    Listener<Cursor, wlr_pointer_axis_event> axis;
    Listener<Cursor> frame;
    Listener<Cursor, wlr_seat_pointer_request_set_cursor_event> set_cursor;
    Listener<Cursor, wlr_cursor_shape_manager_v1_request_set_shape_event>
        request_set_shape;
    Listener<Cursor, wlr_pointer_pinch_begin_event> pinch_begin;
    Listener<Cursor, wlr_pointer_pinch_update_event> pinch_update;
    Listener<Cursor, wlr_pointer_pinch_end_event> pinch_end;
    Listener<Cursor, wlr_pointer_swipe_begin_event> swipe_begin;
    Listener<Cursor, wlr_pointer_swipe_update_event> swipe_update;
    Listener<Cursor, wlr_pointer_swipe_end_event> swipe_end;
    Listener<Cursor, wlr_pointer_hold_begin_event> hold_begin;
    Listener<Cursor, wlr_pointer_hold_end_event> hold_end;

    void on_motion(wlr_pointer_motion_event *);
    void on_motion_absolute(wlr_pointer_motion_absolute_event *);
    void on_button(wlr_pointer_button_event *);
    void on_axis(wlr_pointer_axis_event *);
    void on_frame(void *);
    void on_set_cursor(wlr_seat_pointer_request_set_cursor_event *);
    void begin_grab(Toplevel &t, Grab mode, uint32_t edges);
    void end_grab();
    void update_grab();
    void on_toplevel_commit(Toplevel &t);
    void
    on_set_cursor_shape(wlr_cursor_shape_manager_v1_request_set_shape_event *e);
    void on_pinch_begin(wlr_pointer_pinch_begin_event *e);
    void on_pinch_update(wlr_pointer_pinch_update_event *e);
    void on_pinch_end(wlr_pointer_pinch_end_event *e);
    void on_swipe_begin(wlr_pointer_swipe_begin_event *e);
    void on_swipe_update(wlr_pointer_swipe_update_event *e);
    void on_swipe_end(wlr_pointer_swipe_end_event *e);
    void on_hold_begin(wlr_pointer_hold_begin_event *e);
    void on_hold_end(wlr_pointer_hold_end_event *e);

    void process_motion(uint32_t time);
    wlr_surface *surface_at(double *sx, double *sy);
};
