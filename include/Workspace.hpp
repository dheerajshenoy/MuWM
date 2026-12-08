#pragma once

#include "wlroots.hpp"

#include <vector>

struct Output;
struct Toplevel;

struct Workspace
{
    wlr_scene_tree *tree{nullptr};
    std::vector<Toplevel *> toplevels;
    Toplevel *focused{nullptr};

    void add(Toplevel &);
    void remove(Toplevel &);
    void set_enabled(bool enabled);
};
