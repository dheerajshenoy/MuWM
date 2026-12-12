#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

#include <optional>

struct Workspace;

struct Toplevel
{
    Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel);

    MuWM &muwm;
    wlr_xdg_toplevel *xdg_toplevel{nullptr};
    // for the border rectangles (so that it's not captured when
    // screenrecording etc.)
    wlr_box assigned_size{};
    wlr_scene_tree *border_tree{nullptr};
    wlr_scene_tree *surface_tree{nullptr};
    wlr_scene_tree *tree{nullptr};
    Workspace *workspace{nullptr};
    Listener<Toplevel> map, unmap, destroy, commit;
    Listener<Toplevel> request_move;
    Listener<Toplevel, wlr_xdg_toplevel_resize_event> request_resize;
    std::array<wlr_scene_rect *, 4> border{};
    wlr_ext_foreign_toplevel_handle_v1 *foreign_handle{nullptr};
    wlr_foreign_toplevel_handle_v1 *toplevel_handle{nullptr};
    wlr_ext_image_capture_source_v1 *capture_source{nullptr};
    bool floating{false};
    bool sticky{false};
    bool urgent{false};
    bool fake_fullscreen{false};
    // workspace index it had when its output went away
    int orphan_workspace{-1};
    Toplevel *parent();
    std::optional<wlr_box> saved;     // set while maximized or fullscreen
    std::optional<wlr_box> float_box; // last floating position and size
    wlr_xdg_toplevel_icon_v1 *icon{nullptr};
    Toplevel *modal_child();
    std::string tag;
    std::string description;

    void set_icon(wlr_xdg_toplevel_icon_v1 *icon);
    void set_tag(const std::string &tag);
    void set_description(const std::string &description);

    wlr_scene_tree *get_tree() const;
    bool is_tiled() const;
    // Really fullscreen: scheduled fullscreen state, but not the fake kind
    bool is_fullscreen() const;
    void on_request_move(void *);
    void on_request_resize(wlr_xdg_toplevel_resize_event *event);
    void on_commit(void *data);
    void on_map(void *data);
    void on_unmap(void *data);
    void on_destroy(void *data);
    void on_request_maximize(void *);
    void on_request_fullscreen(void *);
    void on_request_minimize(void *);
    void on_title_or_appid_change(void *);

    void on_toplevel_request_activate(
        wlr_foreign_toplevel_handle_v1_activated_event *event);
    void on_toplevel_request_maximize(
        wlr_foreign_toplevel_handle_v1_maximized_event *event);
    void on_toplevel_request_fullscreen(
        wlr_foreign_toplevel_handle_v1_fullscreen_event *event);
    void on_toplevel_request_close(void *);

    bool is_sticky();
    void set_sticky(bool sticky);
    void set_maximized(bool maximized);
    void set_fullscreen(bool fullscreen);
    void set_fake_fullscreen(bool fake_fullscreen);
    void set_floating(bool floating);
    void set_urgent(bool urgent);
    // Asks the client for box's size and remembers the whole box
    void set_assigned_size(const wlr_box &box);
    void update_geometry();
    void update_border();
    bool hides_border() const;

    Listener<Toplevel> request_maximize, request_fullscreen, request_minimize,
        title_changed, appid_changed;

    Listener<Toplevel, void> foreign_request_close;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_maximized_event>
        foreign_request_maximize;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_activated_event>
        foreign_request_activate;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_fullscreen_event>
        foreign_request_fullscreen;
};
