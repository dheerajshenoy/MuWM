#include "Workspace.hpp"

#include "Output.hpp"
#include "Toplevel.hpp"

#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <utility>

Workspace::Workspace(const Config &config) : config(config) {}

void
Workspace::add(Toplevel &t)
{
    toplevels.push_back(&t);
    t.workspace = this;

    wlr_scene_node_reparent(&t.tree->node, t.get_tree());

    if (t.toplevel_handle && output)
        wlr_foreign_toplevel_handle_v1_output_enter(t.toplevel_handle,
                                                    output->output);

    update_ws_handle();
    t.update_geometry();
}

void
Workspace::remove(Toplevel &t)
{
    std::erase(toplevels, &t);
    t.workspace = nullptr;

    if (t.toplevel_handle && output)
        wlr_foreign_toplevel_handle_v1_output_leave(t.toplevel_handle,
                                                    output->output);

    if (focused == &t)
        focused = toplevels.empty() ? nullptr : toplevels.back();

    update_ws_handle();
}

void
Workspace::set_enabled(bool enabled)
{
    wlr_scene_node_set_enabled(&tree->node, enabled);
    wlr_scene_node_set_enabled(&fullscreen_tree->node, enabled);
    wlr_scene_node_set_enabled(&floating_tree->node, enabled);
    output->muwm->update_idle_inhibit();

    if (handle)
        wlr_ext_workspace_handle_v1_set_active(handle, enabled);
}

void
Workspace::arrange()
{
    switch (layout)
    {
        case LayoutType::Floating:
            // TODO: Reposition floating windows to avoid overlap
            return;

        case LayoutType::MasterStack:
            arrange_master_stack();
            return;

        case LayoutType::Monocle:
            arrange_monocle();
            return;
    }
}

std::vector<Toplevel *>
Workspace::tiled_toplevels() const
{
    std::vector<Toplevel *> tiled;
    for (Toplevel *t : toplevels)
    {
        if (t->is_tiled())
            tiled.push_back(t);
    }

    return tiled;
}

void
Workspace::arrange_master_stack()
{
    if (toplevels.empty())
        return;

    auto inner_gap = config.gaps.inner;

    // If there's only one window (non-floating)
    wlr_box area = usable_area(true);
    int width    = area.width;
    int height   = area.height;

    // The stack takes what the master leaves, so the two always add up to the
    // full width even when it isn't divisible by 3
    const int master_width = width * 2 / 3;
    const int stack_width  = width - master_width;

    auto tiled_windows = tiled_toplevels();
    int n              = static_cast<int>(tiled_windows.size());

    for (Toplevel *t : tiled_windows)
    {
        const int bw = t->hides_border() ? 0 : config.border.width;

        if (n == 1)
        {
            wlr_xdg_toplevel_set_size(t->xdg_toplevel, width - 2 * bw,
                                      height - 2 * bw);
            wlr_scene_node_set_position(&t->tree->node, area.x + bw,
                                        area.y + bw);
            return;
        }

        if (t == tiled_windows.front())
        {
            wlr_xdg_toplevel_set_size(t->xdg_toplevel, master_width - 2 * bw,
                                      height - 2 * bw);
            wlr_scene_node_set_position(&t->tree->node, area.x + bw,
                                        area.y + bw);
        }
        else
        {
            // Split the column evenly; the last window also takes the
            // remainder, so the stack fills the whole height
            const int stack_count  = n - 1;
            const int stack_height = height / stack_count;
            const int index        = static_cast<int>(
                std::distance(tiled_windows.begin() + 1,
                              std::ranges::find(tiled_windows, t)));
            const bool last = index == stack_count - 1;
            const int cell_height
                = last ? height - stack_height * index : stack_height;

            // The gap goes between windows, so the last one has none below it
            const int gap_below = last ? 0 : inner_gap;

            wlr_xdg_toplevel_set_size(t->xdg_toplevel,
                                      stack_width - 2 * bw - inner_gap,
                                      cell_height - 2 * bw - gap_below);
            wlr_scene_node_set_position(&t->tree->node,
                                        area.x + master_width + bw + inner_gap,
                                        area.y + bw + stack_height * index);
        }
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
            || t->is_fullscreen())
            continue;

        const int bw = t->hides_border() ? 0 : config.border.width;

        wlr_box area = usable_area(false);
        wlr_xdg_toplevel_set_size(t->xdg_toplevel, area.width - 2 * bw,
                                  area.height - 2 * bw);
        wlr_scene_node_set_position(&t->tree->node, area.x + bw, area.y + bw);
    }
}

wlr_box
Workspace::usable_area(bool include_outer_gap) const
{
    wlr_box usable = output->usable_area;

    // Not arranged yet: fall back to the whole output
    if (usable.width <= 0 || usable.height <= 0)
    {
        usable = {};
        wlr_output_effective_resolution(output->output, &usable.width,
                                        &usable.height);
    }

    if (include_outer_gap)
    {
        const int gap = (config.gaps.smart && tiled_windows_count() <= 1)
                            ? 0
                            : config.gaps.outer;
        if (gap > 0)
        {
            usable.x += gap;
            usable.y += gap;
            usable.width  = std::max(0, usable.width - 2 * gap);
            usable.height = std::max(0, usable.height - 2 * gap);
        }
    }

    return usable;
}

Toplevel *
Workspace::find_adjacent(Toplevel &from, wlr_direction direction)
{
    const bool horizontal
        = direction == WLR_DIRECTION_LEFT || direction == WLR_DIRECTION_RIGHT;
    const int dir
        = (direction == WLR_DIRECTION_LEFT || direction == WLR_DIRECTION_UP)
              ? -1
              : 1;
    if (dir == 0)
        return nullptr;

    // A window's extent along the movement axis and across it. Tree positions
    // are comparable because every window is a child of this workspace's tree
    struct Span
    {
        int start, end;
        int center() const
        {
            return (start + end) / 2;
        }
    };
    auto spans = [horizontal](Toplevel *t)
    {
        const wlr_box &g = t->xdg_toplevel->base->geometry;
        const int x = t->tree->node.x, y = t->tree->node.y;
        const Span sx{x, x + g.width}, sy{y, y + g.height};
        return horizontal ? std::pair{sx, sy} : std::pair{sy, sx};
    };

    const auto [along, across] = spans(&from);

    Toplevel *best = nullptr;
    // Ranked by: overlapping across the axis first, then the gap along it,
    // then how far the centres are apart across it
    std::tuple<bool, int, int> best_score;

    for (Toplevel *t : toplevels)
    {
        if (t == &from)
            continue;

        const auto [c_along, c_across] = spans(t);

        // Must lie in the requested direction
        if ((c_along.center() - along.center()) * dir <= 0)
            continue;

        const bool overlaps
            = c_across.start < across.end && across.start < c_across.end;
        const int gap    = std::max(0, dir > 0 ? c_along.start - along.end
                                               : along.start - c_along.end);
        const int offset = std::abs(c_across.center() - across.center());

        const std::tuple<bool, int, int> score{!overlaps, gap, offset};
        if (!best || score < best_score)
        {
            best       = t;
            best_score = score;
        }
    }

    return best;
}

void
Workspace::update_ws_handle()
{
    if (!handle)
        return;

    wlr_ext_workspace_handle_v1_set_active(
        handle, output->active == output->index_of(*this));
    wlr_ext_workspace_handle_v1_set_urgent(
        handle,
        std::ranges::any_of(toplevels, [](Toplevel *t) { return t->urgent; }));
}

int
Workspace::tiled_windows_count() const
{
    return std::ranges::count_if(toplevels,
                                 [](Toplevel *t) { return t->is_tiled(); });
}

void
Workspace::move_focused(wlr_direction direction)
{
    if (!focused)
        return;

    Toplevel *next = find_adjacent(*focused, direction);
    if (!next)
    {
        Output *o = output->find_adjacent(direction);
        if (!o)
            return;

        o->move_to_workspace(*focused, o->active);
        o->workspaces[o->active].arrange();

        // TODO: Config option to focus the window on the new output, or keep it
        // on the current one

        return;
    }

    // Only tiled windows have a place in the layout to swap
    if (!focused->is_tiled() || !next->is_tiled())
        return;

    // Swap the slots in our own list, not in a copy
    std::iter_swap(std::ranges::find(toplevels, focused),
                   std::ranges::find(toplevels, next));

    arrange();
}

void
Workspace::set_layout(LayoutType layout)
{
    if (this->layout == layout)
        return;

    this->layout = layout;
    arrange();
}
