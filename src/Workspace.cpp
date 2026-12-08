#include "Workspace.hpp"

#include "Output.hpp"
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

void
Workspace::arrange()
{
    switch (layout)
    {
        case LayoutType::Floating:
            return;

        case LayoutType::MasterStack:
            arrange_master_stack();
            return;

        case LayoutType::Monocle:
            arrange_monocle();
            return;
    }
}

void
Workspace::arrange_master_stack()
{
    if (toplevels.empty())
        return;

    for (Toplevel *t : toplevels)
    {
        if (t->floating || t->xdg_toplevel->scheduled.maximized
            || t->xdg_toplevel->scheduled.fullscreen)
            continue;
    }
}

void
Workspace::arrange_monocle()
{
    if (toplevels.empty())
        return;

    for (Toplevel *t : toplevels)
    {
        if (t->floating || t->xdg_toplevel->scheduled.maximized
            || t->xdg_toplevel->scheduled.fullscreen)
            continue;

        int width, height;
        wlr_output_effective_resolution(output->output, &width, &height);
        wlr_xdg_toplevel_set_size(t->xdg_toplevel, width, height);
        wlr_scene_node_set_position(&t->tree->node, 0, 0);
    }
}
