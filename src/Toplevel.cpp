#include "Toplevel.hpp"

#include "CairoBuffer.hpp"
#include "Cursor.hpp"
#include "Output.hpp"

#include <algorithm>

Toplevel::Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel)
    : m_muwm(muwm), m_xdg_toplevel(xdg_toplevel)
{
    m_tree = wlr_scene_tree_create(&m_muwm.scene()->tree);
    // Created first, so they draw below the window: shadow, then blur on top
#ifdef WITH_SCENEFX
    m_shadow_tree = wlr_scene_tree_create(m_tree);
    m_blur_tree   = wlr_scene_tree_create(m_tree);
#endif
    m_border_tree   = wlr_scene_tree_create(m_tree);
    m_titlebar_tree = wlr_scene_tree_create(m_tree);

    // The window and its popups are separate branches, so that on_commit can
    // crop the window alone. Popups are created second, so they draw on top
    m_surface_tree = wlr_scene_tree_create(m_tree);
    m_content_tree
        = wlr_scene_xdg_surface_create(m_surface_tree, m_xdg_toplevel->base);
    m_popup_tree = wlr_scene_tree_create(m_surface_tree);

    // Popup.cpp parents popups under this
    m_xdg_toplevel->base->data          = m_popup_tree;
    m_xdg_toplevel->base->surface->data = this;

    // tree is our own container, so wlroots won't hide it for us: keep the
    // borders hidden until the window maps
    wlr_scene_node_set_enabled(&m_tree->node, false);

    m_commit.connect(&m_xdg_toplevel->base->surface->events.commit, this,
                     &Toplevel::on_commit);
    m_destroy.connect(&m_xdg_toplevel->events.destroy, this,
                      &Toplevel::on_destroy);
    m_map.connect(&m_xdg_toplevel->base->surface->events.map, this,
                  &Toplevel::on_map);
    m_unmap.connect(&m_xdg_toplevel->base->surface->events.unmap, this,
                    &Toplevel::on_unmap);
    m_request_move.connect(&m_xdg_toplevel->events.request_move, this,
                           &Toplevel::on_request_move);
    m_request_resize.connect(&m_xdg_toplevel->events.request_resize, this,
                             &Toplevel::on_request_resize);
    m_request_maximize.connect(&m_xdg_toplevel->events.request_maximize, this,
                               &Toplevel::on_request_maximize);
    m_request_fullscreen.connect(&m_xdg_toplevel->events.request_fullscreen,
                                 this, &Toplevel::on_request_fullscreen);
    m_request_minimize.connect(&m_xdg_toplevel->events.request_minimize, this,
                               &Toplevel::on_request_minimize);

    m_title_changed.connect(&m_xdg_toplevel->events.set_title, this,
                            &Toplevel::on_title_or_appid_change);
    m_appid_changed.connect(&m_xdg_toplevel->events.set_app_id, this,
                            &Toplevel::on_title_or_appid_change);

    m_titlebar_rect = wlr_scene_rect_create(
        m_titlebar_tree, 0, 0, m_muwm.config.border.unfocused_color);

    for (auto &rect : m_border)
        rect = wlr_scene_rect_create(m_border_tree, 0, 0,
                                     m_muwm.config.border.unfocused_color);
}

void
Toplevel::on_commit(void * /*data */)
{
    if (m_xdg_toplevel->base->initial_commit)
    {
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, 0, 0);
    }

    // A client can draw bigger than the cell it was given (e.g. its minimum
    // size), so crop tiled windows to the cell. An empty box disables the clip
    wlr_box clip{};
    if (is_tiled() && m_assigned_size.width > 0 && m_assigned_size.height > 0)
    {
        const wlr_box &geo = m_xdg_toplevel->base->geometry;
        clip = {geo.x, geo.y, m_assigned_size.width, m_assigned_size.height};
    }
    wlr_scene_subsurface_tree_set_clip(&m_content_tree->node, &clip);

    m_muwm.cursor().on_toplevel_commit(*this);
    update_border();
#ifdef WITH_SCENEFX
    update_shadow();
    update_blur();
    update_opacity();
#endif
}

void
Toplevel::on_map(void * /*data */)
{
    wlr_scene_node_set_enabled(&m_tree->node, true);
    m_muwm.update_idle_inhibit();

    Toplevel *p = parent();
    if (p && p->workspace())
    {
        p->workspace()->add(*this);

        const wlr_box &mine   = m_xdg_toplevel->base->geometry;
        const wlr_box &theirs = p->xdg_toplevel()->base->geometry;
        wlr_scene_node_set_position(
            &m_tree->node, p->tree()->node.x + (theirs.width - mine.width) / 2,
            p->tree()->node.y + (theirs.height - mine.height) / 2);

        if (m_xdg_toplevel->parent)
        {
            m_float_box = wlr_box{m_tree->node.x, m_tree->node.y, mine.width,
                                  mine.height};
            set_floating(true);
        }
    }
    else if (Output *o = m_muwm.current_output())
    {
        auto &current_workspace = o->current_workspace();
        current_workspace.add(*this);

        const wlr_box &area = current_workspace.usable_area(false);
        const wlr_box &mine = m_xdg_toplevel->base->geometry;
        auto current        = m_xdg_toplevel->current;
        if (current.min_width == current.max_width
            && current.min_height == current.max_height && current.min_width > 0
            && current.min_height > 0)
        {
            wlr_scene_node_set_position(&m_tree->node,
                                        (area.width - mine.width) / 2,
                                        (area.height - mine.height) / 2);
            // The client has requested a fixed size, so float it
            m_float_box = wlr_box{m_tree->node.x, m_tree->node.y, mine.width,
                                  mine.height};
            set_floating(true);
        }
    }

    // Capturing a single window, for screenshot etc.
    wlr_ext_foreign_toplevel_handle_v1_state state{
        .title  = m_xdg_toplevel->title,
        .app_id = m_xdg_toplevel->app_id,
    };
    m_foreign_handle = wlr_ext_foreign_toplevel_handle_v1_create(
        m_muwm.foreign_toplevel_list(), &state);
    if (m_foreign_handle)
        m_foreign_handle->data = this;

    m_toplevel_handle = wlr_foreign_toplevel_handle_v1_create(
        m_muwm.foreign_toplevel_manager());

    if (m_toplevel_handle)
    {
        m_foreign_request_activate.connect(
            &m_toplevel_handle->events.request_activate, this,
            &Toplevel::on_toplevel_request_activate);

        m_foreign_request_close.connect(
            &m_toplevel_handle->events.request_close, this,
            &Toplevel::on_toplevel_request_close);

        m_foreign_request_maximize.connect(
            &m_toplevel_handle->events.request_maximize, this,
            &Toplevel::on_toplevel_request_maximize);

        m_foreign_request_fullscreen.connect(
            &m_toplevel_handle->events.request_fullscreen, this,
            &Toplevel::on_toplevel_request_fullscreen);

        m_toplevel_handle->data = this;

        if (m_xdg_toplevel->title)
            wlr_foreign_toplevel_handle_v1_set_title(m_toplevel_handle,
                                                     m_xdg_toplevel->title);

        if (m_xdg_toplevel->app_id)
            wlr_foreign_toplevel_handle_v1_set_app_id(m_toplevel_handle,
                                                      m_xdg_toplevel->app_id);

        // Workspace::add ran above, before this handle existed
        if (m_workspace && m_workspace->output())
            wlr_foreign_toplevel_handle_v1_output_enter(
                m_toplevel_handle, m_workspace->output()->output());
    }

    if (!m_workspace)
    {
        // No output to put it on yet: park it like a window whose output went
        // away, so adopt_orphans places it on workspace 1 when one appears
        m_orphan_workspace = 1;
        return;
    }

    if (m_xdg_toplevel->requested.maximized)
        set_maximized(true);
    if (m_xdg_toplevel->requested.fullscreen)
        set_fullscreen(true);

    if (m_workspace && m_workspace->tree()->node.enabled)
        m_muwm.focus(m_xdg_toplevel->base->surface);
    else if (m_workspace)
        m_workspace->set_focused(this);

    // TODO: Config option to unmaximize/unfullscreen all windows on a workspace
    // when a new one appears
    for (Toplevel *t : m_workspace->toplevels())
    {
        if (t == this)
            continue;

        if (t->xdg_toplevel()->scheduled.maximized)
            t->set_maximized(false);
        if (t->is_fullscreen())
            t->set_fullscreen(false);
    }

    m_workspace->arrange();
}

void
Toplevel::on_unmap(void *)
{
    if (m_muwm.cursor().grabbed() == this)
        m_muwm.cursor().end_grab();

    wlr_scene_node_set_enabled(&m_tree->node, false);
    m_muwm.update_idle_inhibit();

    if (m_foreign_handle)
    {
        wlr_ext_foreign_toplevel_handle_v1_destroy(m_foreign_handle);
        m_foreign_handle = nullptr;
    }

    if (m_toplevel_handle)
    {
        m_foreign_request_activate.disconnect();
        m_foreign_request_close.disconnect();
        m_foreign_request_maximize.disconnect();
        m_foreign_request_fullscreen.disconnect();

        wlr_foreign_toplevel_handle_v1_destroy(m_toplevel_handle);
        m_toplevel_handle = nullptr;
    }

    m_orphan_workspace = -1; // an unmapped window must not be adopted later

    Workspace *ws = m_workspace;
    if (!ws)
        return;

    const bool visible = ws->tree()->node.enabled;

    Toplevel *p            = parent();
    const bool was_focused = ws->focused() == this;

    ws->remove(*this);

    if (was_focused && p && p->workspace() == ws)
        ws->set_focused(p);

    if (!visible)
    {
        // A window closing on a workspace you aren't looking at may empty it
        ws->output()->destroy_if_empty(*ws);
        return;
    }

    if (ws->focused())
        m_muwm.focus(ws->focused()->xdg_toplevel()->base->surface);
    else
        m_muwm.clear_focus();

    ws->arrange();
}

void
Toplevel::on_destroy(void * /*data */)
{
    // wlroots only destroys surface_tree; the container and the borders in
    // it are ours to destroy
    wlr_scene_node_destroy(&m_tree->node);

    set_icon(nullptr);

    m_xdg_toplevel->base->surface->data = nullptr;
    m_muwm.remove_toplevel(this);
}

void
Toplevel::on_request_move(void *)
{
    if (m_muwm.is_dragging(*this))
    {
        if (auto *kb = wlr_seat_get_keyboard(m_muwm.seat()))
        {
            if (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_LOGO)
            {
                m_muwm.cursor().begin_grab(*this, Cursor::Grab::Move, 0);
            }
        }
    }
}

void
Toplevel::on_request_resize(wlr_xdg_toplevel_resize_event *event)
{
    if (m_muwm.is_dragging(*this))
        m_muwm.cursor().begin_grab(*this, Cursor::Grab::Resize, event->edges);
}

void
Toplevel::set_maximized(bool maximized)
{
    wlr_xdg_toplevel_set_maximized(m_xdg_toplevel, maximized);

    if (m_toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_maximized(m_toplevel_handle,
                                                     maximized);

    update_geometry();
    if (m_workspace)
        m_workspace->arrange();
}

void
Toplevel::set_sticky(bool s)
{
    m_sticky = s;

    // Child windows take their sticky colour from this one, so redraw them too
    std::vector<Toplevel *> family;
    m_muwm.collect_family(*this, family);
    for (Toplevel *t : family)
        t->update_border();
}

void
Toplevel::set_fullscreen(bool fullscreen)
{
    // A real fullscreen change, or the client leaving fullscreen, ends the fake
    // kind
    m_fake_fullscreen = false;

    wlr_xdg_toplevel_set_fullscreen(m_xdg_toplevel, fullscreen);

    if (m_toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_fullscreen(m_toplevel_handle,
                                                      fullscreen);
    update_geometry();
    if (m_workspace)
        m_workspace->arrange();
}

void
Toplevel::set_fake_fullscreen(bool ff)
{
    m_fake_fullscreen = ff;

    wlr_xdg_toplevel_set_fullscreen(m_xdg_toplevel, ff);

    if (m_toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_fullscreen(m_toplevel_handle, ff);

    // Going from real to fake fullscreen restores the window to its tile
    update_geometry();
    if (m_workspace)
        m_workspace->arrange();
}

void
Toplevel::set_floating(bool f)
{
    if (!m_workspace || m_floating == f)
        return;

    // Do not allow floating if the window is maximized or fullscreen, since
    // that would conflict with the geometry set by those states
    if (m_xdg_toplevel->scheduled.maximized || is_fullscreen())
        return;

    m_floating = f;

    wlr_scene_tree *parent_tree = get_tree();

    if (m_floating)
    {
        if (!m_float_box)
        {
            int width, height;
            wlr_output_effective_resolution(m_workspace->output()->output(),
                                            &width, &height);
            const int w = width * 3 / 5, h = height * 3 / 5;
            m_float_box = wlr_box{(width - w) / 2, (height - h) / 2, w, h};
        }

        wlr_scene_node_reparent(&m_tree->node, parent_tree);
        wlr_scene_node_set_position(&m_tree->node, m_float_box->x,
                                    m_float_box->y);
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, m_float_box->width,
                                  m_float_box->height);
        m_muwm.raise(*this);
    }
    else
    {
        const wlr_box &geo = m_xdg_toplevel->base->geometry;
        m_float_box
            = wlr_box{m_tree->node.x, m_tree->node.y, geo.width, geo.height};
        wlr_scene_node_reparent(&m_tree->node, parent_tree);
    }

    if (m_workspace)
        m_workspace->arrange();
}

void
Toplevel::set_assigned_size(const wlr_box &box)
{
    m_assigned_size = box;
    wlr_xdg_toplevel_set_size(m_xdg_toplevel, box.width, box.height);
}

void
Toplevel::update_geometry()
{
    if (!m_workspace)
        return;

    Output *output = m_workspace->output();
    if (!output)
        return;

    wlr_scene_tree *parent_tree = get_tree();

    // Fullscreen first: a window can be both, and fullscreen wins
    if (is_fullscreen())
    {
        if (!m_saved)
        {
            const wlr_box &geo = m_xdg_toplevel->base->geometry;
            m_saved = wlr_box{m_tree->node.x, m_tree->node.y, geo.width,
                              geo.height};
        }

        int width, height;
        wlr_output_effective_resolution(output->output(), &width, &height);

        // Above the TOP layer, so it covers panels
        wlr_scene_node_reparent(&m_tree->node, parent_tree);
        wlr_scene_node_set_position(&m_tree->node, 0, 0);
        wlr_scene_node_raise_to_top(&m_tree->node);
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, width, height);
    }

    else if (m_xdg_toplevel->scheduled.maximized)
    {
        if (!m_saved)
        {
            const wlr_box &geo = m_xdg_toplevel->base->geometry;
            m_saved = wlr_box{m_tree->node.x, m_tree->node.y, geo.width,
                              geo.height};
        }

        int bw = hides_border() ? 0 : m_muwm.config.border.width;

        wlr_box usable = m_workspace->usable_area(false);

        // Not arranged yet: fall back to the whole output
        if (usable.width <= 0 || usable.height <= 0)
        {
            usable = {};
            wlr_output_effective_resolution(output->output(), &usable.width,
                                            &usable.height);
        }

        // May be leaving fullscreen while still maximized
        wlr_scene_node_reparent(&m_tree->node, parent_tree);
        wlr_scene_node_set_position(&m_tree->node, usable.x + bw,
                                    usable.y + bw);

        wlr_scene_node_raise_to_top(&m_tree->node);
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, usable.width - 2 * bw,
                                  usable.height - 2 * bw);
    }

    else if (m_saved)
    {
        // The window may have moved to a smaller output since this was saved,
        // so keep it and its border inside the usable area
        const int bw   = hides_border() ? 0 : m_muwm.config.border.width;
        wlr_box usable = m_workspace->usable_area(false);
        wlr_box box    = *m_saved;

        // Size first: std::clamp needs the low bound to not exceed the high one
        box.width  = std::min(box.width, usable.width - 2 * bw);
        box.height = std::min(box.height, usable.height - 2 * bw);
        box.x      = std::clamp(box.x, usable.x + bw,
                                usable.x + usable.width - bw - box.width);
        box.y      = std::clamp(box.y, usable.y + bw,
                                usable.y + usable.height - bw - box.height);

        wlr_scene_node_reparent(&m_tree->node, parent_tree);
        wlr_scene_node_set_position(&m_tree->node, box.x, box.y);
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, box.width, box.height);
        m_saved.reset();
    }

#ifdef WITH_SCENEFX
    update_shadow();
#endif
}

void
Toplevel::on_request_maximize(void *)
{
    // Before the first commit there's nothing to configure; on_map handles it
    if (m_xdg_toplevel->base->initialized)
        set_maximized(m_xdg_toplevel->requested.maximized);
}

void
Toplevel::on_request_fullscreen(void *)
{
    if (m_xdg_toplevel->base->initialized)
        set_fullscreen(m_xdg_toplevel->requested.fullscreen);
}

void
Toplevel::on_request_minimize(void *)
{
    // Not supported, but still answer
    if (m_xdg_toplevel->base->initialized)
        wlr_xdg_surface_schedule_configure(m_xdg_toplevel->base);
}

// nullptr if this isn't a child window
Toplevel *
Toplevel::parent() const
{
    wlr_xdg_toplevel *p = m_xdg_toplevel->parent;
    return p ? m_muwm.toplevel_for(p->base->surface) : nullptr;
}

// Smart borders: a maximized window has none, and neither has the only tiled
// window of a workspace. A lone floating window keeps its border, since it
// shows where the window ends. Uses the scheduled maximized state so it agrees
// with update_geometry(), which sizes the window from the same answer.
bool
Toplevel::hides_border() const
{
    if (is_fullscreen())
        return true;

    if (!m_muwm.config.border.smart)
        return false;

    if (m_xdg_toplevel->scheduled.maximized)
        return true;

    return !m_floating && m_workspace
           && m_workspace->tiled_windows_count() == 1;
}

void
Toplevel::update_border()
{
    wlr_box geo = m_xdg_toplevel->base->geometry;
    if (is_tiled() && m_assigned_size.width > 0 && m_assigned_size.height > 0)
    {
        geo.width  = m_assigned_size.width;
        geo.height = m_assigned_size.height;
    }

    const int b = m_muwm.config.border.width, w = geo.width, h = geo.height;

    const int th           = titlebar_height();
    const wlr_box boxes[4] = {
        {-b, -b - th, w + 2 * b, b}, // top
        {-b, h, w + 2 * b, b},       // bottom
        {-b, -th, b, h + th},        // left
        {w, -th, b, h + th},         // right
    };

    const bool is_sticky = this->is_sticky();

    float *focused{nullptr}, *unfocused{nullptr};

    if (m_urgent)
    {
        focused   = m_muwm.config.border.urgent_color;
        unfocused = m_muwm.config.border.urgent_color;
    }
    else if (is_sticky)
    {
        focused   = m_muwm.config.border.sticky_focused_color;
        unfocused = m_muwm.config.border.sticky_unfocused_color;
    }
    else
    {
        focused   = m_muwm.config.border.focused_color;
        unfocused = m_muwm.config.border.unfocused_color;
    }

    wlr_scene_node_set_enabled(&m_titlebar_rect->node, th > 0);
    if (th > 0)
    {
        wlr_scene_node_set_position(&m_titlebar_rect->node, 0, -th);
        wlr_scene_rect_set_size(m_titlebar_rect, geo.width, th);
        wlr_scene_rect_set_color(m_titlebar_rect,
                                 m_xdg_toplevel->current.activated ? focused
                                                                   : unfocused);

        // Re-render only when the width changed; title changes are handled
        // in on_title_or_appid_change
        if (geo.width != m_titlebar_width)
        {
            m_titlebar_width = geo.width;
            update_titlebar_title();
        }
    }

    if (m_titlebar_scene_buffer)
        wlr_scene_node_set_enabled(&m_titlebar_scene_buffer->node, th > 0);

    if (hides_border())
    {
        for (int i = 0; i < 4; ++i)
            wlr_scene_node_set_enabled(&m_border[i]->node, false);

        return;
    }

    for (int i = 0; i < 4; ++i)
    {
        wlr_scene_node_set_enabled(&m_border[i]->node, true);
        wlr_scene_node_set_position(&m_border[i]->node, boxes[i].x, boxes[i].y);
        wlr_scene_rect_set_size(m_border[i], boxes[i].width, boxes[i].height);
        wlr_scene_rect_set_color(m_border[i], m_xdg_toplevel->current.activated
                                                  ? focused
                                                  : unfocused);
    }
}

void
Toplevel::update_shadow()
{
#ifdef WITH_SCENEFX
    if (!m_muwm.config.shadow.enabled
        || (m_muwm.config.shadow.floating_only && !m_floating)
        || is_fullscreen())
    {
        if (m_shadow)
            wlr_scene_node_set_enabled(&m_shadow->node, false);
        return;
    }

    const float &br   = m_muwm.config.shadow.blur_radius;
    const auto &color = m_muwm.config.shadow.color;
    const float &ox   = m_muwm.config.shadow.offset_x;
    const float &oy   = m_muwm.config.shadow.offset_y;

    wlr_box geo = m_xdg_toplevel->base->geometry;
    if (is_tiled() && m_assigned_size.width > 0 && m_assigned_size.height > 0)
    {
        geo.width  = m_assigned_size.width;
        geo.height = m_assigned_size.height;
    }

    if (!m_shadow)
    {
        m_shadow = wlr_scene_shadow_create(m_shadow_tree, geo.width, geo.height,
                                           0, br, color);
        if (!m_shadow)
            return;
    }

    wlr_scene_node_set_enabled(&m_shadow->node, true);

    wlr_scene_shadow_set_blur_sigma(m_shadow, br);
    wlr_scene_shadow_set_color(m_shadow, color);

    wlr_scene_shadow_set_size(m_shadow, geo.width + 2 * br,
                              geo.height + 2 * br);

    wlr_scene_shadow_set_clipped_region(
        m_shadow, {{static_cast<int>((br - ox)), static_cast<int>((br - oy)),
                    geo.width, geo.height}});

    wlr_scene_node_set_position(&m_shadow->node, -br + ox, -br + oy);

#endif
}

void
Toplevel::update_opacity()
{
#ifdef WITH_SCENEFX
    if (!m_muwm.config.opacity.enabled)
    {
        wlr_scene_node_for_each_buffer(
            &m_surface_tree->node,
            [](wlr_scene_buffer *buffer, int, int, void * /*data*/)
        { wlr_scene_buffer_set_opacity(buffer, 1.0f); }, nullptr);
        return;
    }

    float opacity = m_xdg_toplevel->current.activated
                        ? m_muwm.config.opacity.focused
                        : m_muwm.config.opacity.unfocused;

    wlr_scene_node_for_each_buffer(
        &m_surface_tree->node,
        [](wlr_scene_buffer *buffer, int, int, void *data)
    {
        float *opacity = static_cast<float *>(data);
        wlr_scene_buffer_set_opacity(buffer, *opacity);
    }, &opacity);
#endif
}

void
Toplevel::update_blur()
{
#ifdef WITH_SCENEFX
    if (!m_muwm.config.blur.enabled)
    {
        if (m_blur)
            wlr_scene_node_set_enabled(&m_blur->node, false);
        return;
    }

    wlr_box geo = m_xdg_toplevel->base->geometry;
    if (is_tiled() && m_assigned_size.width > 0 && m_assigned_size.height > 0)
    {
        geo.width  = m_assigned_size.width;
        geo.height = m_assigned_size.height;
    }

    if (!m_blur)
    {
        m_blur = wlr_scene_blur_create(m_blur_tree, geo.width, geo.height);
        if (!m_blur)
            return;
    }

    wlr_scene_node_set_enabled(&m_blur->node, true);
    wlr_scene_blur_set_size(m_blur, geo.width, geo.height);
#endif
}

bool
Toplevel::is_sticky() const
{
    for (const Toplevel *t = this; t; t = t->parent())
        if (t->m_sticky)
            return true;
    return false;
}

void
Toplevel::on_title_or_appid_change(void *)
{

    if (m_foreign_handle)
    {
        wlr_ext_foreign_toplevel_handle_v1_state state{
            .title  = m_xdg_toplevel->title,
            .app_id = m_xdg_toplevel->app_id,
        };
        wlr_ext_foreign_toplevel_handle_v1_update_state(m_foreign_handle,
                                                        &state);
    }

    update_titlebar_title();

    if (m_toplevel_handle)
    {
        if (m_xdg_toplevel->title)
            wlr_foreign_toplevel_handle_v1_set_title(m_toplevel_handle,
                                                     m_xdg_toplevel->title);

        if (m_xdg_toplevel->app_id)
            wlr_foreign_toplevel_handle_v1_set_app_id(m_toplevel_handle,
                                                      m_xdg_toplevel->app_id);
    }
}

void
Toplevel::on_toplevel_request_activate(
    wlr_foreign_toplevel_handle_v1_activated_event * /*event*/)
{
    if (!m_workspace || !m_workspace->output())
        return;

    const int n = m_workspace->output()->number_of(*m_workspace);
    if (n < 0)
        return;

    m_workspace->output()->show_workspace(n);

    m_muwm.focus(m_xdg_toplevel->base->surface);
}

void
Toplevel::on_toplevel_request_maximize(
    wlr_foreign_toplevel_handle_v1_maximized_event *event)
{
    set_maximized(event->maximized);
}

void
Toplevel::on_toplevel_request_fullscreen(
    wlr_foreign_toplevel_handle_v1_fullscreen_event *event)
{
    set_fullscreen(event->fullscreen);
}

void
Toplevel::on_toplevel_request_close(void *)
{
    if (auto *toplevel
        = wlr_xdg_toplevel_try_from_wlr_surface(m_xdg_toplevel->base->surface))
    {
        wlr_xdg_toplevel_send_close(toplevel);
    }
}

void
Toplevel::set_urgent(bool urgent)
{
    if (m_urgent == urgent)
        return;

    m_urgent = urgent;
    update_border();

    if (m_workspace)
        m_workspace->update_ws_handle();
}

bool
Toplevel::is_tiled() const
{
    return !m_floating && !m_xdg_toplevel->scheduled.maximized
           && !is_fullscreen();
}

bool
Toplevel::is_fullscreen() const
{
    return m_xdg_toplevel->scheduled.fullscreen && !m_fake_fullscreen;
}

wlr_scene_tree *
Toplevel::get_tree() const
{
    if (is_fullscreen())
        return m_workspace ? m_workspace->fullscreen_tree() : nullptr;
    else if (m_floating)
        return m_workspace ? m_workspace->floating_tree() : nullptr;
    else
        return m_workspace ? m_workspace->tree() : nullptr;
}

// returns the modal child of this toplevel, or nullptr if there is none
Toplevel *
Toplevel::modal_child()
{
    if (!m_workspace)
        return nullptr;

    for (auto &child : m_workspace->toplevels())
    {
        if (child->xdg_toplevel()->parent == m_xdg_toplevel)
        {
            auto *xdg_dialog = wlr_xdg_dialog_v1_try_from_wlr_xdg_toplevel(
                child->xdg_toplevel());
            if (xdg_dialog && xdg_dialog->modal)
            {
                if (auto *mc = child->modal_child())
                    return mc;
                else
                    return child;
            }
        }
    }

    return nullptr;
}

void
Toplevel::set_icon(wlr_xdg_toplevel_icon_v1 *new_icon)
{
    if (new_icon == m_icon)
        return;

    if (m_icon)
    {
        wlr_xdg_toplevel_icon_v1_unref(m_icon);
    }

    if (new_icon)
        wlr_xdg_toplevel_icon_v1_ref(new_icon);
    m_icon = new_icon;
}

void
Toplevel::set_tag(const std::string &tag)
{
    m_tag = tag;
}

void
Toplevel::set_description(const std::string &description)
{
    m_description = description;
}

nlohmann::json
Toplevel::to_json() const
{
    nlohmann::json j;
    j["title"]           = m_xdg_toplevel->title ? m_xdg_toplevel->title : "";
    j["app_id"]          = m_xdg_toplevel->app_id ? m_xdg_toplevel->app_id : "";
    j["floating"]        = m_floating;
    j["sticky"]          = is_sticky();
    j["urgent"]          = m_urgent;
    j["fake_fullscreen"] = m_fake_fullscreen;
    j["maximized"]       = m_xdg_toplevel->scheduled.maximized;
    j["fullscreen"]      = m_xdg_toplevel->scheduled.fullscreen;
    j["tag"]             = m_tag;
    j["description"]     = m_description;

    if (m_workspace)
        j["workspace"] = m_workspace->name();
    else
        j["workspace"] = nullptr;

    return j;
}

int
Toplevel::titlebar_height() const
{
    const auto &titlebar = m_muwm.config.titlebar;

    if (!titlebar.enabled || is_fullscreen())
        return 0;

    if (titlebar.smart && hides_border())
        return 0;

    return titlebar.height;
}

void
Toplevel::update_titlebar_title(float scale)
{
    constexpr int padding = 8;

    const auto &cfg = m_muwm.config.titlebar;
    const int th    = titlebar_height();
    // Title can be null until the client sets it
    const char *title = m_xdg_toplevel->title ? m_xdg_toplevel->title : "";

    int width  = 0;
    int height = 0;

    CairoBuffer::Style style;
    style.font      = cfg.font_family + " " + std::to_string(cfg.font_size);
    style.max_width = std::max(1, m_titlebar_width - 2 * padding);

    wlr_buffer *buf = CairoBuffer::create(title, scale, style, width, height);

    if (!m_titlebar_scene_buffer)
        m_titlebar_scene_buffer = wlr_scene_buffer_create(m_titlebar_tree, buf);
    else
        wlr_scene_buffer_set_buffer(m_titlebar_scene_buffer, buf);

    wlr_scene_buffer_set_dest_size(m_titlebar_scene_buffer, width, height);
    // The titlebar rect sits at y = -th; centre the text vertically in it
    wlr_scene_node_set_position(&m_titlebar_scene_buffer->node, padding,
                                -th + (th - height) / 2);
    wlr_buffer_drop(buf);
}
