#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

struct Mouse
{
    enum class Grab
    {
        None = 0,
        Move,
        Resize
    };

    explicit Mouse(MuWM &muwm);
    ~Mouse();

    MuWM &muwm;
    wlr_cursor *cursor{nullptr};
    wlr_xcursor_manager *xcursor_manager{nullptr};
    Grab grab{Grab::None};
    Toplevel *grabbed{nullptr};
    double grab_x{0}, grab_y{0}; // pointer position at the start
    wlr_box grab_box{};          // window position and size at the start
    uint32_t grab_edges{0};      // edges being resized

    Listener<Mouse, wlr_pointer_motion_event> motion;
    Listener<Mouse, wlr_pointer_motion_absolute_event> motion_absolute;
    Listener<Mouse, wlr_pointer_button_event> button;
    Listener<Mouse, wlr_pointer_axis_event> axis;
    Listener<Mouse> frame;
    Listener<Mouse, wlr_seat_pointer_request_set_cursor_event> set_cursor;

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

    void process_motion(uint32_t time);
    wlr_surface *surface_at(double *sx, double *sy);
};
