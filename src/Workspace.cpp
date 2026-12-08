#include "Workspace.hpp"

#include "Toplevel.hpp"

void
Workspace::add(Toplevel &t)
{
    toplevels.push_back(&t);
    t.workspace = this;
    wlr_scene_node_reparent(&t.tree->node, tree);
}

void
Workspace::remove(Toplevel &t)
{
    std::erase(toplevels, &t);
    t.workspace = nullptr;
    if (focused == &t)
        focused = toplevels.empty() ? nullptr : toplevels.back();
}

void
Workspace::set_enabled(bool enabled)
{
    wlr_scene_node_set_enabled(&tree->node, enabled);
}
