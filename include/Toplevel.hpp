#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "wlroots.hpp"

#include <optional>

struct Workspace;

struct Toplevel
{
    MuWM &muwm;
    wlr_xdg_toplevel *xdg_toplevel{nullptr};
    wlr_scene_tree *tree{nullptr};
    Workspace *workspace{nullptr};
    Listener<Toplevel> map, unmap, destroy, commit;
    Listener<Toplevel> request_move;
    Listener<Toplevel, wlr_xdg_toplevel_resize_event> request_resize;
    std::array<wlr_scene_rect *, 4> border{};

    bool floating{false};
    bool sticky{false};

    // workspace index it had when its output went away
    int orphan_workspace{-1};

    Toplevel *parent(); // nullptr if this isn't a child window

    void update_border();
    void on_request_move(void *);
    void on_request_resize(wlr_xdg_toplevel_resize_event *event);
    void on_commit(void *data);
    void on_map(void *data);
    void on_unmap(void *data);
    void on_destroy(void *data);
    void on_request_maximize(void *);
    void on_request_fullscreen(void *);
    void on_request_minimize(void *);

    bool is_sticky();
    void set_sticky(bool sticky);
    void set_maximized(bool maximized);
    void set_fullscreen(bool fullscreen);
    void set_floating(bool floating);
    void update_geometry();

    Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel);

    std::optional<wlr_box> saved;     // set while maximized or fullscreen
    std::optional<wlr_box> float_box; // last floating position and size
    Listener<Toplevel> request_maximize, request_fullscreen, request_minimize;
};
