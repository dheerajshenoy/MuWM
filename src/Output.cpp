#include "Output.hpp"

#include "Cursor.hpp"
#include "LayerSurface.hpp"
#include "MuWM.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"
#include "wlroots.hpp"

#include <format>

// Order of layers in the scene tree, from bottom to top:
// BACKGROUND, BOTTOM, [all workspaces' tiled trees], [all floating trees], TOP,
// [all fullscreen trees], OVERLAY

namespace
{

wl_output_transform
transform_from_rotation(int rotation)
{
    switch (rotation)
    {
        case 0:
            return WL_OUTPUT_TRANSFORM_NORMAL;
        case 90:
            return WL_OUTPUT_TRANSFORM_90;
        case 180:
            return WL_OUTPUT_TRANSFORM_180;
        case 270:
            return WL_OUTPUT_TRANSFORM_270;
        case -1:
            return WL_OUTPUT_TRANSFORM_FLIPPED;
        case -90:
            return WL_OUTPUT_TRANSFORM_FLIPPED_90;
        case -180:
            return WL_OUTPUT_TRANSFORM_FLIPPED_180;
        case -270:
            return WL_OUTPUT_TRANSFORM_FLIPPED_270;
        default:
            wlr_log(WLR_ERROR, "Invalid rotation %d, using normal", rotation);
            return WL_OUTPUT_TRANSFORM_NORMAL;
    }
}

} // namespace

Output::Output(MuWM *muwm, wlr_output *output) : m_muwm(muwm), m_output(output)
{
    m_ws_group_handle = wlr_ext_workspace_group_handle_v1_create(
        m_muwm->workspace_manager(), 0);
    if (!m_ws_group_handle)
    {
        wlr_log(WLR_ERROR,
                "Failed to create wlr_ext_workspace_group_handle_v1");
        return;
    }

    wlr_ext_workspace_group_handle_v1_output_enter(m_ws_group_handle, m_output);
}

Output::~Output()
{
    for (auto &[n, ws] : m_workspaces)
        if (ws.handle())
            wlr_ext_workspace_handle_v1_destroy(ws.handle());

    if (m_ws_group_handle)
    {
        wlr_ext_workspace_group_handle_v1_destroy(m_ws_group_handle);
    }
}

bool
Output::init()
{
    // An output without an entry still gets the defaults, so it is enabled
    const auto it = m_muwm->config.outputs.find(m_output->name);
    const Config::OutputConfig opconfig = it != m_muwm->config.outputs.end()
                                              ? it->second
                                              : Config::OutputConfig{};

    if (!apply_config(opconfig))
        return false;

    // apply_config only places the output when a position is configured
    if (!m_layout_output)
    {
        m_layout_output
            = wlr_output_layout_add_auto(m_muwm->output_layout(), m_output);
        if (!m_layout_output)
        {
            wlr_log(WLR_ERROR, "Failed to add output to layout");
            return false;
        }
    }

    m_scene_output = wlr_scene_output_create(m_muwm->scene(), m_output);
    if (!m_scene_output)
    {
        wlr_log(WLR_ERROR, "Failed to create scene output");
        return false;
    }
    wlr_scene_output_layout_add_output(m_muwm->scene_layout_output(),
                                       m_layout_output, m_scene_output);

    m_frame_listener.connect(&m_output->events.frame, this, &Output::on_frame);
    m_destroy_listener.connect(&m_output->events.destroy, this,
                               &Output::on_destroy);
    m_request_state_listener.connect(&m_output->events.request_state, this,
                                     &Output::on_request_state);
    m_commit_listener.connect(&m_output->events.commit, this,
                              &Output::on_commit);

    wlr_scene_tree *tree = &m_muwm->scene()->tree;

    auto make_layer = [&](int l)
    {
        m_layers[l] = wlr_scene_tree_create(tree);
        wlr_scene_node_set_position(&m_layers[l]->node, m_layout_output->x,
                                    m_layout_output->y);
    };

    auto make_tree = [&](wlr_scene_tree *&layer)
    {
        layer = wlr_scene_tree_create(tree);
        wlr_scene_node_set_position(&layer->node, m_layout_output->x,
                                    m_layout_output->y);
    };

    make_layer(ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND);
    make_layer(ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM);

    make_tree(m_tiled_layer);
    make_tree(m_floating_layer);
    make_layer(ZWLR_LAYER_SHELL_V1_LAYER_TOP);
    make_tree(m_fullscreen_layer);

    if (!m_muwm->config.workspace.on_demand)
        for (int n = 1;
             n <= static_cast<int>(m_muwm->config.workspace.names.size()); ++n)
            create_workspace(n);

    // The active workspace always exists, even when the rest are on demand
    create_workspace(m_active_workspace);

    make_layer(ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY);

    // Hotplugged while locked: cover the new output too
    if (auto *t = m_muwm->lock_tree())
    {
        wlr_scene_node_raise_to_top(&t->node);

        const float black[4] = {0, 0, 0, 1};
        wlr_box box;
        wlr_output_layout_get_box(m_muwm->output_layout(), m_output, &box);
        auto *r = wlr_scene_rect_create(t, box.width, box.height, black);
        wlr_scene_node_set_position(&r->node, box.x, box.y);
    }

    return true;
}

void
Output::on_commit(wlr_output_event_commit *event)
{
    // The size or position changed (mode switch, VT switch back, transform,
    // enabled)
    constexpr uint32_t geometry = WLR_OUTPUT_STATE_MODE | WLR_OUTPUT_STATE_SCALE
                                  | WLR_OUTPUT_STATE_TRANSFORM
                                  | WLR_OUTPUT_STATE_ENABLED;
    if (event->state->committed & geometry)
    {
        m_muwm->update_output_configuration();
        arrange_layers();
    }
}

void
Output::arrange_layers()
{
    // The output may have moved in the layout
    if (m_layout_output)
    {
        for (auto *t : m_layers)
            if (t)
                wlr_scene_node_set_position(&t->node, m_layout_output->x,
                                            m_layout_output->y);

        for (auto *t : {m_tiled_layer, m_floating_layer, m_fullscreen_layer})
            if (t)
                wlr_scene_node_set_position(&t->node, m_layout_output->x,
                                            m_layout_output->y);
    }

    wlr_box full{};
    wlr_output_effective_resolution(m_output, &full.width, &full.height);
    wlr_box usable{full};

    for (int pass = 0; pass < 2; pass++) // 0: exclusive zones, 1: the rest
    {
        for (int l = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
             l >= ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND; l--)
        {
            for (auto &ls : m_muwm->layer_surfaces())
            {
                if (&ls->output() != this || !ls->scene_ls()
                    || (int)ls->layer_surface()->current.layer != l)
                    continue;
                bool exclusive
                    = ls->layer_surface()->current.exclusive_zone > 0;
                if (exclusive != (pass == 0))
                    continue;
                wlr_scene_layer_surface_v1_configure(ls->scene_ls(), &full,
                                                     &usable);
            }
        }
    }

    LayerSurface *excl = nullptr;
    for (int l = ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
         l >= ZWLR_LAYER_SHELL_V1_LAYER_TOP && !excl; l--)
        for (auto &ls : m_muwm->layer_surfaces())
            if (&ls->output() == this && ls->mapped()
                && (int)ls->layer_surface()->current.layer == l
                && ls->layer_surface()->current.keyboard_interactive
                       == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
            {
                excl = ls.get();
                break;
            }

    LayerSurface *cur = m_muwm->exclusive_layer();
    if (excl)
        m_muwm->set_exclusive_layer(excl);
    else if (cur && &cur->output() == this)
        m_muwm->set_exclusive_layer(nullptr);

    if (wlr_box_equal(&m_usable_area, &usable))
        return;

    m_usable_area = usable;

    for (auto &[n, ws] : m_workspaces)
        ws.arrange();
}

void
Output::on_frame(void * /*data*/)
{
    wlr_scene_output_commit(m_scene_output, nullptr);

    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    wlr_scene_output_send_frame_done(m_scene_output, &now);
}

void
Output::on_destroy(void *)
{
    wlr_log(WLR_INFO, "Output %s destroyed", m_output->name);

    m_layout_output = nullptr;

    std::vector<wlr_layer_surface_v1 *> closing;
    for (auto &ls : m_muwm->layer_surfaces())
        if (&ls->output() == this)
            closing.push_back(ls->layer_surface());

    for (auto *layer_surface : closing)
        wlr_layer_surface_v1_destroy(layer_surface);

    // Prefer an output that is on. If the last one is gone, a disabled one
    // still keeps the windows until it is enabled again
    Output *other = find_other();
    if (!other)
        other = find_other(false);

    evacuate(other);

    for (auto *group : {m_tiled_layer, m_floating_layer, m_fullscreen_layer})
        wlr_scene_node_destroy(&group->node);
    m_tiled_layer = m_floating_layer = m_fullscreen_layer = nullptr;

    for (auto &[n, ws] : m_workspaces)
        ws.set_trees(nullptr, nullptr, nullptr);

    wlr_scene_output_destroy(m_scene_output);

    if (other)
    {
        for (auto &[n, ws] : other->workspaces())
            ws.arrange();
    }

    // remove_output deletes this, so keep muwm in a local. Refocus only once
    // this output is gone, or current_output() could still pick it
    MuWM *m = m_muwm;
    m->remove_output(this);

    if (other && !m->shutting_down())
        m->refocus();
}

void
Output::show_workspace(int n)
{
    if (n == m_active_workspace
        || n > static_cast<int>(m_muwm->config.workspace.names.size()))
        return;

    Workspace *target_ws = get_or_create_workspace(n);
    if (!target_ws)
        return;

    Workspace &previous_ws = current_workspace();
    previous_ws.set_enabled(false);

    std::vector<Toplevel *> sticky;
    for (Toplevel *t : previous_ws.toplevels())
        if (t->is_sticky())
            sticky.push_back(t);

    Workspace &new_ws = *target_ws;

    for (Toplevel *t : sticky)
    {
        previous_ws.remove(*t);
        new_ws.add(*t);
    }

    if (!new_ws.focused() && !sticky.empty())
        new_ws.set_focused(sticky.back());

    m_active_workspace = n;

    // Moving the sticky windows above re-lit the old workspace's handle, while
    // active still pointed at it
    previous_ws.update_ws_handle();

    new_ws.set_enabled(true);

    if (Toplevel *t = new_ws.focused())
        m_muwm->focus(t->xdg_toplevel()->base->surface);
    else
        m_muwm->clear_focus();

    new_ws.arrange();

    // Leaving it empty ends it. previous_ws may be gone after this
    destroy_if_empty(previous_ws);

    m_muwm->cursor().process_motion(m_muwm->now_ms());
}

void
Output::on_request_state(wlr_output_event_request_state *event)
{
    wlr_output_commit_state(m_output, event->state);
}

void
Output::move_to_workspace(Toplevel &toplevel, int index)
{
    Workspace *target_ws = get_or_create_workspace(index);
    if (!target_ws)
        return;

    Workspace *old    = toplevel.workspace();
    Workspace &target = *target_ws;
    if (!old || old == &target)
        return;

    Toplevel *root = &toplevel;
    while (Toplevel *p = root->parent())
        root = p;

    // An explicit move pins the window to the target workspace
    root->set_sticky(false);

    std::vector<Toplevel *> family;
    m_muwm->collect_family(*root, family);

    for (Toplevel *t : family)
    {
        // Skip windows that aren't mapped yet
        if (!t->workspace())
            continue;

        t->workspace()->remove(*t);
        target.add(*t);
    }

    target.set_focused(&toplevel); // the one you were using

    if (old->focused())
        m_muwm->focus(old->focused()->xdg_toplevel()->base->surface);
    else
        m_muwm->clear_focus();

    if (old)
    {
        old->arrange();
        old->output()->destroy_if_empty(*old);
    }
}

int
Output::number_of(Workspace &workspace)
{
    for (auto &[n, ws] : m_workspaces)
        if (&ws == &workspace)
            return n;

    return -1;
}

Output *
Output::find_adjacent(wlr_direction direction)
{
    int dx = 0, dy = 0;
    switch (direction)
    {
        case WLR_DIRECTION_UP:
            dy = -1;
            break;
        case WLR_DIRECTION_DOWN:
            dy = 1;
            break;
        case WLR_DIRECTION_LEFT:
            dx = -1;
            break;
        case WLR_DIRECTION_RIGHT:
            dx = 1;
            break;
    }

    const bool horizontal = dx != 0;
    const int dir         = horizontal ? dx : dy;

    // An output's extent along the movement axis and across it, in layout
    // coordinates (effective resolution: scale and transform applied)
    struct Span
    {
        int start, end;
        int center() const
        {
            return (start + end) / 2;
        }
    };
    auto spans = [horizontal](const wlr_box &b)
    {
        const Span sx{b.x, b.x + b.width}, sy{b.y, b.y + b.height};
        return horizontal ? std::pair{sx, sy} : std::pair{sy, sx};
    };

    wlr_box mine;
    wlr_output_layout_get_box(m_muwm->output_layout(), m_output, &mine);
    if (wlr_box_empty(&mine))
        return nullptr;

    const auto [along, across] = spans(mine);

    Output *best = nullptr;
    // Ranked by: overlapping across the axis first, then the gap along it,
    // then how far the centres are apart across it
    std::tuple<bool, int, int> best_score;

    for (auto &o : m_muwm->outputs())
    {
        if (o.get() == this || !o->output()->enabled)
            continue;

        wlr_box b;
        wlr_output_layout_get_box(m_muwm->output_layout(), o->output(), &b);
        if (wlr_box_empty(&b))
            continue;

        const auto [c_along, c_across] = spans(b);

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
            best       = o.get();
            best_score = score;
        }
    }

    return best;
}

bool
Output::apply_config(const Config::OutputConfig &opconfig)
{
    wlr_output_state state;
    wlr_output_state_init(&state);

    if (opconfig.mode)
    {
        int height  = opconfig.mode->height;
        int width   = opconfig.mode->width;
        int refresh = opconfig.mode->refresh;

        wlr_output_state_set_custom_mode(&state, width, height, refresh);
    }
    else
    {
        if (wlr_output_mode *mode = wlr_output_preferred_mode(m_output))
        {
            wlr_output_state_set_mode(&state, mode);
        }
    }

    wlr_output_state_set_enabled(&state,
                                 opconfig.enabled ? *opconfig.enabled : true);

    // A nested output (Wayland backend) rejects the whole commit if it carries
    // scale, transform or a disabled adaptive sync, so leave them out there
    const bool nested = wlr_output_is_wl(m_output);

    if (!nested)
    {
        wlr_output_state_set_scale(&state,
                                   opconfig.scale ? *opconfig.scale : 1.0f);

        wlr_output_state_set_adaptive_sync_enabled(
            &state, opconfig.adaptive_sync ? *opconfig.adaptive_sync : false);
    }

    // TODO: Look into this
    // wlr_output_state_set_damage(&state, nullptr);

    if (!nested)
        wlr_output_state_set_transform(
            &state, transform_from_rotation(
                        opconfig.rotation ? *opconfig.rotation : 0));

    if (opconfig.position)
    {
        m_layout_output
            = wlr_output_layout_add(m_muwm->output_layout(), m_output,
                                    opconfig.position->x, opconfig.position->y);
        if (!m_layout_output)
        {
            wlr_log(WLR_ERROR, "Failed to add output to layout");
            // return false;
        }
    }

    const bool committed = wlr_output_commit_state(m_output, &state);
    wlr_output_state_finish(&state);

    if (!committed)
        wlr_log(WLR_ERROR, "Failed to commit output state for %s",
                m_output->name);

    return committed;
}

Workspace &
Output::current_workspace()
{
    return m_workspaces.at(m_active_workspace);
}

void
Output::create_workspace(int n)
{
    // The groups fix the stacking and carry the output's offset, so each
    // workspace's trees sit at (0, 0) inside them
    const auto &names = m_muwm->config.workspace.names;
    if (n < 1 || static_cast<std::size_t>(n) > names.size())
        return;

    auto [it, inserted] = m_workspaces.try_emplace(n, m_muwm->config);
    if (!inserted)
        return;

    Workspace &ws        = it->second;
    const std::string id = std::format("{}:{}", m_output->name, n);

    ws.set_output(this);

    // The list is 0-based, the workspace number 1-based
    ws.set_name(names[n - 1]);

    ws.set_id(id);
    ws.set_trees(wlr_scene_tree_create(m_tiled_layer),
                 wlr_scene_tree_create(m_floating_layer),
                 wlr_scene_tree_create(m_fullscreen_layer));
    ws.set_layout(m_muwm->config.default_layout);
    ws.set_handle(wlr_ext_workspace_handle_v1_create(
        m_muwm->workspace_manager(), id.c_str(),
        EXT_WORKSPACE_HANDLE_V1_WORKSPACE_CAPABILITIES_ACTIVATE));

    if (ws.handle())
    {
        ws.handle()->data = &ws;
        wlr_ext_workspace_handle_v1_set_group(ws.handle(), m_ws_group_handle);
        wlr_ext_workspace_handle_v1_set_name(ws.handle(), ws.name().c_str());

        const uint32_t coordinate = n - 1;
        wlr_ext_workspace_handle_v1_set_coordinates(ws.handle(), &coordinate,
                                                    1);
        wlr_ext_workspace_handle_v1_set_active(ws.handle(),
                                               n == m_active_workspace);
    }

    // Needs all three trees to exist
    ws.set_enabled(n == m_active_workspace);
}

Workspace *
Output::get_or_create_workspace(int n)
{
    create_workspace(n); // does nothing if it exists or n is out of range

    auto it = m_workspaces.find(n);
    return it == m_workspaces.end() ? nullptr : &it->second;
}

void
Output::destroy_if_empty(Workspace &ws)
{
    if (!m_muwm->config.workspace.on_demand || !ws.toplevels().empty())
        return;

    destroy_workspace(number_of(ws));
}

void
Output::destroy_workspace(int n)
{
    auto it = m_workspaces.find(n);
    if (n < 1 || n == m_active_workspace || it == m_workspaces.end())
        return;

    Workspace &ws = it->second;

    if (ws.handle())
        wlr_ext_workspace_handle_v1_destroy(ws.handle());

    wlr_scene_node_destroy(&ws.tree()->node);
    wlr_scene_node_destroy(&ws.floating_tree()->node);
    wlr_scene_node_destroy(&ws.fullscreen_tree()->node);

    m_workspaces.erase(it);
}

// Used to update the workspace list when the output is added to a group, or
// when the group is renamed. (Reloading the config also calls this)
void
Output::sync_workspaces()
{
    const auto &names = m_muwm->config.workspace.names;

    // Workspaces past the end of a shorter list go, and their windows move to
    // the last one that remains
    const int last = static_cast<int>(names.size());
    if (last >= 1)
    {
        // The active workspace can't be destroyed, so leave it first
        if (m_active_workspace > last)
            show_workspace(last);

        std::vector<int> stale;
        for (auto &[n, ws] : m_workspaces)
            if (n > last)
                stale.push_back(n);

        if (!stale.empty())
        {
            Workspace *target = get_or_create_workspace(last);

            for (int n : stale)
            {
                Workspace &ws = m_workspaces.at(n);

                // Front to back, so dialogs stay above their parents
                const std::vector<Toplevel *> moving = ws.toplevels();
                for (Toplevel *t : moving)
                {
                    ws.remove(*t);
                    target->add(*t);
                }

                destroy_workspace(n);
            }

            target->arrange();
        }
    }

    for (auto &[n, ws] : m_workspaces)
    {
        // A workspace past the end of a shorter list keeps its label
        if (static_cast<std::size_t>(n) <= names.size())
            ws.set_name(names[n - 1]);

        if (ws.handle())
        {
            wlr_ext_workspace_handle_v1_set_name(ws.handle(),
                                                 ws.name().c_str());
            const uint32_t coordinate = n - 1;
            wlr_ext_workspace_handle_v1_set_coordinates(ws.handle(),
                                                        &coordinate, 1);
            wlr_ext_workspace_handle_v1_set_active(ws.handle(),
                                                   n == m_active_workspace);
        }
    }

    if (m_muwm->config.workspace.on_demand)
    {
        std::vector<Workspace *> to_destroy;
        for (auto &[n, ws] : m_workspaces)
            if (n != m_active_workspace && ws.toplevels().empty())
                to_destroy.push_back(&ws);

        for (Workspace *ws : to_destroy)
            destroy_if_empty(*ws);
    }
    else
    {
        for (int n = 1;
             n <= static_cast<int>(m_muwm->config.workspace.names.size()); ++n)
            create_workspace(n);
    }
}

// Moves every window to `other`, or keeps them as orphans if there is none
void
Output::evacuate(Output *other)
{
    for (auto &[n, ws] : m_workspaces)
    {
        const std::vector<Toplevel *> moving = ws.toplevels();
        for (Toplevel *t : moving)
        {
            ws.remove(*t);

            if (other)
            {
                // sticky windows stay on the current workspace
                Workspace *dest = other->get_or_create_workspace(
                    t->is_sticky() ? other->active_workspace() : n);
                (dest ? *dest : other->current_workspace()).add(*t);
            }
            else
            {
                // Last output: keep the window until one comes back
                t->set_orphan_workspace(n);
                wlr_scene_node_reparent(&t->tree()->node,
                                        &m_muwm->scene()->tree);
            }
        }
    }
}

Output *
Output::find_other(bool enabled_only)
{
    for (auto &o : m_muwm->outputs())
        if (o.get() != this && (!enabled_only || o->output()->enabled))
            return o.get();

    return nullptr;
}

nlohmann::json
Output::to_json() const
{
    nlohmann::json j;
    j["name"]            = m_output->name;
    j["make"]            = m_output->make;
    j["model"]           = m_output->model;
    j["serial"]          = m_output->serial;
    j["description"]     = m_output->description;
    j["enabled"]         = m_output->enabled;
    j["subpixel"]        = m_output->subpixel;
    j["scale"]           = m_output->scale;
    j["transform"]       = m_output->transform;
    j["width"]           = m_output->width;
    j["height"]          = m_output->height;
    j["refresh"]         = m_output->refresh;
    j["physical_width"]  = m_output->phys_width;
    j["physical_height"] = m_output->phys_height;

    if (m_layout_output)
    {
        j["x"] = m_layout_output->x;
        j["y"] = m_layout_output->y;
    }

    return j;
}

void
Output::cycle_workspace(int direction)
{
    if (m_active_workspace + direction < 1
        || m_active_workspace + direction
               > static_cast<int>(m_muwm->config.workspace.names.size()))
        return;

    show_workspace(m_active_workspace + direction);
}
