#include "Workspace.hpp"

#include "Output.hpp"
#include "Toplevel.hpp"
#include "util.hpp"

#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <utility>

namespace
{
// The box for window `index` of `count` stacked vertically in a column that
// starts at `x` and is `column_width` wide. The column is split evenly; the
// last window also takes the remainder so the column fills the whole height.
// The gap goes between windows, so the last one has none below it.
wlr_box
column_cell(const wlr_box &area, int x, int column_width, int count, int index,
            int inner_gap, int bw)
{
    const int cell        = area.height / count;
    const bool last       = index == count - 1;
    const int cell_height = last ? area.height - cell * index : cell;
    const int gap_below   = last ? 0 : inner_gap;

    return {x + bw, area.y + cell * index + bw, column_width - 2 * bw,
            cell_height - 2 * bw - gap_below};
}

} // namespace

Workspace::Workspace(const Config &config) : m_config(config)
{
    m_master_count = m_config.layout.master_stack.master_count;

    if (m_master_count < 1)
        m_master_count = 1;

    m_master_ratio
        = std::clamp(m_config.layout.master_stack.master_ratio, 0.1f, 0.9f);

    if (m_master_ratio < 0.1f || m_master_ratio > 0.9f)
        m_master_ratio = 0.5f;
}

void
Workspace::add(Toplevel &t)
{
    m_toplevels.push_back(&t);
    t.set_workspace(this);

    wlr_scene_node_reparent(&t.tree()->node, t.get_tree());

    if (t.toplevel_handle() && m_output)
        wlr_foreign_toplevel_handle_v1_output_enter(t.toplevel_handle(),
                                                    m_output->output());

    update_ws_handle();
    t.update_geometry();
}

void
Workspace::remove(Toplevel &t)
{
    std::erase(m_toplevels, &t);
    t.set_workspace(nullptr);

    if (t.toplevel_handle() && m_output)
        wlr_foreign_toplevel_handle_v1_output_leave(t.toplevel_handle(),
                                                    m_output->output());

    if (m_focused == &t)
        m_focused = m_toplevels.empty() ? nullptr : m_toplevels.back();

    update_ws_handle();
}

void
Workspace::swap_toplevels(Toplevel &a, Toplevel &b)
{
    std::iter_swap(std::ranges::find(m_toplevels, &a),
                   std::ranges::find(m_toplevels, &b));
}

void
Workspace::set_enabled(bool enabled)
{
    wlr_scene_node_set_enabled(&m_tree->node, enabled);
    wlr_scene_node_set_enabled(&m_fullscreen_tree->node, enabled);
    wlr_scene_node_set_enabled(&m_floating_tree->node, enabled);
    m_output->muwm()->update_idle_inhibit();

    if (m_handle)
        wlr_ext_workspace_handle_v1_set_active(m_handle, enabled);
}

void
Workspace::arrange()
{
    switch (m_layout)
    {
        case LayoutType::Floating:
            // TODO: Reposition floating windows to avoid overlap
            break;

        case LayoutType::MasterStack:
            arrange_master_stack();
            break;

        case LayoutType::Monocle:
            arrange_monocle();
            break;

        default:
            return;
    }
}

std::vector<Toplevel *>
Workspace::tiled_toplevels() const
{
    std::vector<Toplevel *> tiled;
    for (Toplevel *t : m_toplevels)
    {
        if (t->is_tiled())
            tiled.push_back(t);
    }

    return tiled;
}

void
Workspace::arrange_master_stack()
{
    if (m_toplevels.empty())
        return;

    auto inner_gap = m_config.gaps.inner;

    wlr_box area = usable_area(true);
    int width    = area.width;
    int height   = area.height;

    auto tiled_windows = tiled_toplevels();
    int n              = static_cast<int>(tiled_windows.size());
    if (n == 0)
        return;

    int master_width;
    if (m_master_count > 0 && n > m_master_count)
    {
        // Keep both columns usable even if the configured ratio is extreme
        master_width = static_cast<int>(width * m_master_ratio);
    }
    else
        master_width = width;

    const int stack_width = width - master_width;

    // The gap goes between the two columns, so it only exists when there is a
    // stack. It comes out of the stack column's side of the split
    const int column_gap = stack_width > 0 ? inner_gap : 0;

    const int bw
        = tiled_windows.front()->hides_border() ? 0 : m_config.border.width;
    for (int i = 0; i < n; i++)
    {
        Toplevel *t = tiled_windows[i];

        if (n == 1)
        {
            const wlr_box box{area.x + bw, area.y + bw, width - 2 * bw,
                              height - 2 * bw};

            t->set_assigned_size(box);
            wlr_scene_node_set_position(&t->tree()->node, box.x, box.y);
            return;
        }

        wlr_box box;
        if (m_master_count > 0 && i < m_master_count)
        {
            // With fewer windows than master slots, split among those present
            box = column_cell(area, area.x, master_width,
                              std::min(m_master_count, n), i, inner_gap, bw);
        }
        else
        {
            box = column_cell(area, area.x + master_width + column_gap,
                              stack_width - column_gap, n - m_master_count,
                              i - m_master_count, inner_gap, bw);
        }

        t->set_assigned_size(box);
        wlr_scene_node_set_position(&t->tree()->node, box.x, box.y);
    }
}

void
Workspace::arrange_monocle()
{
    if (m_toplevels.empty())
        return;

    for (Toplevel *t : m_toplevels)
    {
        if (t->floating() || t->xdg_toplevel()->scheduled.maximized
            || t->is_fullscreen())
            continue;

        const int bw = t->hides_border() ? 0 : m_config.border.width;

        wlr_box area = usable_area(false);
        const wlr_box box{area.x + bw, area.y + bw, area.width - 2 * bw,
                          area.height - 2 * bw};

        t->set_assigned_size(box);
        wlr_scene_node_set_position(&t->tree()->node, box.x, box.y);
    }
}

wlr_box
Workspace::usable_area(bool include_outer_gap) const
{
    wlr_box usable = m_output->usable_area();

    // Not arranged yet: fall back to the whole output
    if (usable.width <= 0 || usable.height <= 0)
    {
        usable = {};
        wlr_output_effective_resolution(m_output->output(), &usable.width,
                                        &usable.height);
    }

    if (include_outer_gap)
    {
        const int gap = (m_config.gaps.smart && tiled_windows_count() <= 1)
                            ? 0
                            : m_config.gaps.outer;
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
        const wlr_box &g = t->xdg_toplevel()->base->geometry;
        const int x = t->tree()->node.x, y = t->tree()->node.y;
        const Span sx{x, x + g.width}, sy{y, y + g.height};
        return horizontal ? std::pair{sx, sy} : std::pair{sy, sx};
    };

    const auto [along, across] = spans(&from);

    Toplevel *best = nullptr;
    // Ranked by: overlapping across the axis first, then the gap along it,
    // then how far the centres are apart across it
    std::tuple<bool, int, int> best_score;

    for (Toplevel *t : m_toplevels)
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
    if (!m_handle)
        return;

    wlr_ext_workspace_handle_v1_set_active(
        m_handle, m_output->active_workspace() == m_output->number_of(*this));
    wlr_ext_workspace_handle_v1_set_urgent(
        m_handle, std::ranges::any_of(m_toplevels,
                                      [](Toplevel *t) { return t->urgent(); }));
}

int
Workspace::tiled_windows_count() const
{
    return std::ranges::count_if(m_toplevels,
                                 [](Toplevel *t) { return t->is_tiled(); });
}

void
Workspace::move_focused(wlr_direction direction)
{
    if (!m_focused)
        return;

    Toplevel *next = find_adjacent(*m_focused, direction);
    if (!next)
    {
        Output *o = m_output->find_adjacent(direction);
        if (!o)
            return;

        o->move_to_workspace(*m_focused, o->active_workspace());
        o->current_workspace().arrange();

        if (m_config.follow_moved_window)
            o->muwm()->focus(o);

        return;
    }

    // Only tiled windows have a place in the layout to swap
    if (!m_focused->is_tiled() || !next->is_tiled())
        return;

    // Swap the slots in our own list, not in a copy
    std::iter_swap(std::ranges::find(m_toplevels, m_focused),
                   std::ranges::find(m_toplevels, next));

    arrange();
}

void
Workspace::set_layout(LayoutType layout)
{
    if (m_layout == layout)
        return;

    m_layout = layout;
    arrange();
}

nlohmann::json
Workspace::to_json() const
{
    nlohmann::json j;
    j["id"]     = m_id;
    j["name"]   = m_name;
    j["layout"] = util::layout_to_string(m_layout);

    std::vector<nlohmann::json> windows;
    for (Toplevel *t : m_toplevels)
        windows.push_back(t->to_json());
    j["windows"] = std::move(windows);

    return j;
}

void
Workspace::set_master_count(int count)
{
    m_master_count = std::max(1, count);
    arrange();
}

void
Workspace::set_master_ratio(float ratio)
{
    m_master_ratio = std::clamp(ratio, 0.1f, 0.9f);
    arrange();
}
