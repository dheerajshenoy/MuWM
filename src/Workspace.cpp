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

    const int n  = static_cast<int>(toplevels.size());
    const int bw = focused->muwm.config.border.width;

    for (Toplevel *t : toplevels)
    {
        if (t->floating || t->xdg_toplevel->scheduled.maximized
            || t->xdg_toplevel->scheduled.fullscreen)
            continue;

        wlr_box area = usable_area();
        int width    = area.width;
        int height   = area.height;

        if (n == 1)
        {
            wlr_xdg_toplevel_set_size(t->xdg_toplevel, width - 2 * bw,
                                      height - 2 * bw);
            wlr_scene_node_set_position(&t->tree->node, area.x + bw,
                                        area.y + bw);
            return;
        }

        if (t == toplevels.front())
        {
            wlr_xdg_toplevel_set_size(t->xdg_toplevel, width * 2 / 3 - 2 * bw,
                                      height - 2 * bw);
            wlr_scene_node_set_position(&t->tree->node, area.x + bw,
                                        area.y + bw);
        }
        else
        {
            const int stack_height = height / (n - 1);
            wlr_xdg_toplevel_set_size(t->xdg_toplevel, width / 3 - 2 * bw,
                                      stack_height - 2 * bw);
            wlr_scene_node_set_position(
                &t->tree->node, area.x + width * 2 / 3 + bw,
                area.y + bw
                    + stack_height
                          * static_cast<int>(std::distance(
                              toplevels.begin() + 1,
                              std::ranges::find(toplevels,
                                                t)))); // index in stack
        }
    }
}

void
Workspace::arrange_monocle()
{
    if (toplevels.empty())
        return;

    int bw = focused->muwm.config.border.width;

    for (Toplevel *t : toplevels)
    {
        if (t->floating || t->xdg_toplevel->scheduled.maximized
            || t->xdg_toplevel->scheduled.fullscreen)
            continue;

        wlr_box area = usable_area();
        wlr_xdg_toplevel_set_size(t->xdg_toplevel, area.width - 2 * bw,
                                  area.height - 2 * bw);
        wlr_scene_node_set_position(&t->tree->node, area.x + bw, area.y + bw);
    }
}

wlr_box
Workspace::usable_area()
{
    if (output->usable_area.width > 0 && output->usable_area.height > 0)
        return output->usable_area;

    wlr_box usable{0, 0, 0, 0};
    wlr_output_effective_resolution(output->output, &usable.width,
                                    &usable.height);
    return usable;
}
