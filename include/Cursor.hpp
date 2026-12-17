#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

class Cursor
{
public:
    enum class Grab
    {
        None = 0,
        Move,
        Resize
    };

    explicit Cursor(MuWM &muwm);
    ~Cursor();

    wlr_cursor *cursor() const
    {
        return m_cursor;
    }

    Toplevel *grabbed() const
    {
        return m_grabbed;
    }

    nlohmann::json to_json() const;

    // Rebuild the xcursor theme from the config (theme and size changed)
    void reload_theme();

    void begin_grab(Toplevel &t, Grab mode, uint32_t edges);
    void end_grab();
    void on_toplevel_commit(Toplevel &t);
    void process_motion(uint32_t time);
    std::pair<Toplevel *, Toplevel *> resize_pair() const;

private:
    void on_motion(wlr_pointer_motion_event *);
    void on_motion_absolute(wlr_pointer_motion_absolute_event *);
    void on_button(wlr_pointer_button_event *);
    void on_axis(wlr_pointer_axis_event *);
    void on_frame(void *);
    void on_set_cursor(wlr_seat_pointer_request_set_cursor_event *);
    void update_grab();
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

    wlr_surface *surface_at(double *sx, double *sy);

    MuWM &m_muwm;
    wlr_cursor *m_cursor{nullptr};
    wlr_xcursor_manager *m_xcursor_manager{nullptr};
    wlr_cursor_shape_manager_v1 *m_cursor_shape_manager{nullptr};

    Grab m_grab{Grab::None};
    Toplevel *m_grabbed{nullptr};
    double m_grab_x{0}, m_grab_y{0};
    wlr_box m_grab_box{};
    uint32_t m_grab_edges{0};
    bool m_grabbed_is_tiled{false};
    float m_master_ratio_on_grab{0.5f};
    float m_upper_weight_on_grab{1.0f};
    float m_lower_weight_on_grab{1.0f};

    Listener<Cursor, wlr_pointer_motion_event> m_motion;
    Listener<Cursor, wlr_pointer_motion_absolute_event> m_motion_absolute;
    Listener<Cursor, wlr_pointer_button_event> m_button;
    Listener<Cursor, wlr_pointer_axis_event> m_axis;
    Listener<Cursor> m_frame;
    Listener<Cursor, wlr_seat_pointer_request_set_cursor_event> m_set_cursor;
    Listener<Cursor, wlr_cursor_shape_manager_v1_request_set_shape_event>
        m_request_set_shape;
    Listener<Cursor, wlr_pointer_pinch_begin_event> m_pinch_begin;
    Listener<Cursor, wlr_pointer_pinch_update_event> m_pinch_update;
    Listener<Cursor, wlr_pointer_pinch_end_event> m_pinch_end;
    Listener<Cursor, wlr_pointer_swipe_begin_event> m_swipe_begin;
    Listener<Cursor, wlr_pointer_swipe_update_event> m_swipe_update;
    Listener<Cursor, wlr_pointer_swipe_end_event> m_swipe_end;
    Listener<Cursor, wlr_pointer_hold_begin_event> m_hold_begin;
    Listener<Cursor, wlr_pointer_hold_end_event> m_hold_end;
};
