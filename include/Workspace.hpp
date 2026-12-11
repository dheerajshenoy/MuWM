#pragma once

#include "Config.hpp"
#include "LayoutType.hpp"
#include "wlroots.hpp"

#include <vector>

struct Output;
struct Toplevel;

struct Workspace
{
    Workspace(const Config &config);
    wlr_scene_tree *tree{nullptr};
    wlr_scene_tree *fullscreen_tree{nullptr};
    std::vector<Toplevel *> toplevels;
    Toplevel *focused{nullptr};
    LayoutType layout{LayoutType::MasterStack};
    Output *output{nullptr};
    wlr_ext_workspace_handle_v1 *handle{nullptr};
    const Config &config;
    std::string id;

    void update_ws_handle();

    int tiled_windows_count() const;

    wlr_box usable_area(bool include_outer_gap = true) const;
    void add(Toplevel &);
    void remove(Toplevel &);
    void set_enabled(bool enabled);
    void arrange();
    void arrange_master_stack();
    void arrange_monocle();
    // The window next to `from` in the direction (dx, dy), where one of them
    // is -1 or 1 and the other 0; nullptr if there is none
    Toplevel *find_adjacent(Toplevel &from, int dx, int dy);
};
