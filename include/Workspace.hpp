#pragma once

#include "LayoutType.hpp"
#include "wlroots.hpp"

#include <vector>

struct Output;
struct Toplevel;

struct Workspace
{
    wlr_scene_tree *tree{nullptr};

    std::vector<Toplevel *> toplevels;
    Toplevel *focused{nullptr};
    LayoutType layout{LayoutType::MasterStack};
    Output *output{nullptr};

    wlr_box usable_area();
    void add(Toplevel &);
    void remove(Toplevel &);
    void set_enabled(bool enabled);
    void arrange();
    void arrange_master_stack();
    void arrange_monocle();
};
