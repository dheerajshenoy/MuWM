#include "Toplevel.hpp"

#include "CairoBuffer.hpp"
#include "Cursor.hpp"
#include "Output.hpp"

#include <algorithm>

void
Toplevel::init_scene()
{
    m_tree = wlr_scene_tree_create(&m_muwm.scene()->tree);
#ifdef WITH_SCENEFX
    m_shadow_tree = wlr_scene_tree_create(m_tree);
    m_blur_tree   = wlr_scene_tree_create(m_tree);
#endif
    m_border_tree   = wlr_scene_tree_create(m_tree);
    m_titlebar_tree = wlr_scene_tree_create(m_tree);
    m_surface_tree  = wlr_scene_tree_create(m_tree);

    wlr_scene_node_set_enabled(&m_tree->node, false);

    m_titlebar_rect = wlr_scene_rect_create(
        m_titlebar_tree, 0, 0, m_muwm.config.border.unfocused_color);
    for (auto &rect : m_border)
        rect = wlr_scene_rect_create(m_border_tree, 0, 0,
                                     m_muwm.config.border.unfocused_color);
}

Toplevel::Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel)
    : m_muwm(muwm), m_xdg_toplevel(xdg_toplevel)
{
    init_scene();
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

#ifdef WITH_XWAYLAND
Toplevel::Toplevel(MuWM &muwm, wlr_xwayland_surface *xs)
    : m_muwm(muwm), m_xsurface(xs)
{
    init_scene();
    xs->data = this;

    m_associate.connect(&xs->events.associate, this, &Toplevel::on_x_associate);
    m_dissociate.connect(&xs->events.dissociate, this,
                         &Toplevel::on_x_dissociate);
    m_destroy.connect(&xs->events.destroy, this, &Toplevel::on_destroy);
    m_request_move.connect(&xs->events.request_move, this,
                           &Toplevel::on_request_move);
    m_x_request_resize.connect(&xs->events.request_resize, this,
                               &Toplevel::on_x_request_resize);
    m_x_request_configure.connect(&xs->events.request_configure, this,
                                  &Toplevel::on_x_request_configure);
    m_x_request_activate.connect(&xs->events.request_activate, this,
                                 &Toplevel::on_x_request_activate);
    m_request_maximize.connect(&xs->events.request_maximize, this,
                               &Toplevel::on_request_maximize);
    m_request_fullscreen.connect(&xs->events.request_fullscreen, this,
                                 &Toplevel::on_request_fullscreen);
    m_request_minimize.connect(&xs->events.request_minimize, this,
                               &Toplevel::on_request_minimize);
    m_title_changed.connect(&xs->events.set_title, this,
                            &Toplevel::on_title_or_appid_change);
    m_appid_changed.connect(&xs->events.set_class, this,
                            &Toplevel::on_title_or_appid_change);

    if (xs->surface) // already associated
        on_x_associate(nullptr);
}
#endif

void
Toplevel::on_commit(void * /*data */)
{
    // Size 0x0 lets an xdg client pick its own size
    if (m_xdg_toplevel && m_xdg_toplevel->base->initial_commit)
        wlr_xdg_toplevel_set_size(m_xdg_toplevel, 0, 0);

    sync_x11_position();

    // A client can draw bigger than the cell it was given (e.g. its minimum
    // size), so crop tiled windows to the cell. An empty box disables the clip
    wlr_box clip{};
    if (is_tiled() && m_assigned_size.width > 0 && m_assigned_size.height > 0)
    {
        const wlr_box &geo = geometry();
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

        const wlr_box &mine   = geometry();
        const wlr_box &theirs = p->geometry();
        wlr_scene_node_set_position(
            &m_tree->node, p->tree()->node.x + (theirs.width - mine.width) / 2,
            p->tree()->node.y + (theirs.height - mine.height) / 2);

        m_float_box
            = wlr_box{m_tree->node.x, m_tree->node.y, mine.width, mine.height};
        set_floating(true);
    }
    else if (Output *o = m_muwm.current_output())
    {
        auto &current_workspace = o->current_workspace();
        current_workspace.add(*this);

        const wlr_box &area = current_workspace.usable_area(false);
        const wlr_box &mine = geometry();
        if (wants_float())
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
        .title  = title(),
        .app_id = app_id(),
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

        if (title())
            wlr_foreign_toplevel_handle_v1_set_title(m_toplevel_handle,
                                                     title());

        if (app_id())
            wlr_foreign_toplevel_handle_v1_set_app_id(m_toplevel_handle,
                                                      app_id());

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

    if (requested_maximized())
        set_maximized(true);
    if (requested_fullscreen())
        set_fullscreen(true);

    if (m_workspace && m_workspace->tree()->node.enabled)
        m_muwm.focus(surface());
    else if (m_workspace)
        m_workspace->set_focused(this);

    // TODO: Config option to unmaximize/unfullscreen all windows on a workspace
    // when a new one appears
    for (Toplevel *t : m_workspace->toplevels())
    {
        if (t == this)
            continue;

        if (t->maximized())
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
        m_muwm.focus(ws->focused()->surface());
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

    // An X11 window already cleared it when it was dissociated
    if (m_xdg_toplevel)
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
    send_maximized(maximized);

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

    send_fullscreen(fullscreen);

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

    send_fullscreen(ff);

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
    if (maximized() || is_fullscreen())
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
        send_size(m_float_box->width,
                                  m_float_box->height);
        m_muwm.raise(*this);
    }
    else
    {
        const wlr_box &geo = geometry();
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
    send_size(box.width, box.height);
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
            const wlr_box &geo = geometry();
            m_saved = wlr_box{m_tree->node.x, m_tree->node.y, geo.width,
                              geo.height};
        }

        int width, height;
        wlr_output_effective_resolution(output->output(), &width, &height);

        // Above the TOP layer, so it covers panels
        wlr_scene_node_reparent(&m_tree->node, parent_tree);
        wlr_scene_node_set_position(&m_tree->node, 0, 0);
        wlr_scene_node_raise_to_top(&m_tree->node);
        send_size(width, height);
    }

    else if (maximized())
    {
        if (!m_saved)
        {
            const wlr_box &geo = geometry();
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
        send_size(usable.width - 2 * bw,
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
        send_size(box.width, box.height);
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
    if (initialized())
        set_maximized(requested_maximized());
}

void
Toplevel::on_request_fullscreen(void *)
{
    if (initialized())
        set_fullscreen(requested_fullscreen());
}

void
Toplevel::on_request_minimize(void *)
{
    // Not supported, but still answer
    if (m_xdg_toplevel && initialized())
        wlr_xdg_surface_schedule_configure(m_xdg_toplevel->base);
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

    if (maximized())
        return true;

    return !m_floating && m_workspace
           && m_workspace->tiled_windows_count() == 1;
}

void
Toplevel::update_border()
{
    wlr_box geo = geometry();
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
                                 activated() ? focused
                                                                   : unfocused);
    }

    // Re-render only when the width changed; title changes are handled
    // in on_title_or_appid_change
    if (geo.width != m_titlebar_width)
    {
        m_titlebar_width = geo.width;
        update_titlebar_title();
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
        wlr_scene_rect_set_color(m_border[i], activated()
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

    wlr_box geo = geometry();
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

    float opacity = activated()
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

    wlr_box geo = geometry();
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
            .title  = title(),
            .app_id = app_id(),
        };
        wlr_ext_foreign_toplevel_handle_v1_update_state(m_foreign_handle,
                                                        &state);
    }

    update_titlebar_title();

    if (m_toplevel_handle)
    {
        if (title())
            wlr_foreign_toplevel_handle_v1_set_title(m_toplevel_handle,
                                                     title());

        if (app_id())
            wlr_foreign_toplevel_handle_v1_set_app_id(m_toplevel_handle,
                                                      app_id());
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

    m_muwm.focus(surface());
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
    close();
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
    return !m_floating && !maximized()
           && !is_fullscreen();
}

bool
Toplevel::is_fullscreen() const
{
    return fullscreen_scheduled() && !m_fake_fullscreen;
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
        if (child->parent() == this && child->is_modal())
        {
            if (auto *mc = child->modal_child())
                return mc;
            return child;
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
    j["title"]           = title() ? title() : "";
    j["app_id"]          = app_id() ? app_id() : "";
    j["floating"]        = m_floating;
    j["sticky"]          = is_sticky();
    j["urgent"]          = m_urgent;
    j["fake_fullscreen"] = m_fake_fullscreen;
    j["maximized"]       = maximized();
    j["fullscreen"]      = fullscreen_scheduled();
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

    if (titlebar.floating_only && !m_floating)
        return 0;

    return titlebar.height;
}

void
Toplevel::update_titlebar_title(float scale)
{
    constexpr int padding = 8;

    const auto &cfg   = m_muwm.config.titlebar;
    const int th      = titlebar_height();
    // Title can be null until the client sets it
    const char *text = title() ? title() : "";

    int width  = 0;
    int height = 0;

    CairoBuffer::Style style;
    style.font      = cfg.font_family + " " + std::to_string(cfg.font_size);
    style.max_width = std::max(1, m_titlebar_width - 2 * padding);

    wlr_buffer *buf = CairoBuffer::create(text, scale, style, width, height);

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

#ifdef WITH_XWAYLAND
void
Toplevel::on_x_associate(void *)
{
    wlr_surface *s = m_xsurface->surface;
    s->data        = this;

    m_content_tree = wlr_scene_subsurface_tree_create(m_surface_tree, s);

    m_commit.connect(&s->events.commit, this, &Toplevel::on_commit);
    m_map.connect(&s->events.map, this, &Toplevel::on_map);
    m_unmap.connect(&s->events.unmap, this, &Toplevel::on_unmap);
}

void
Toplevel::on_x_dissociate(void *)
{
    // The surface may go without a final unmap: make sure we left the workspace
    if (m_workspace)
        on_unmap(nullptr);

    m_commit.disconnect();
    m_map.disconnect();
    m_unmap.disconnect();

    if (m_xsurface->surface)
        m_xsurface->surface->data = nullptr;
    if (m_content_tree)
    {
        wlr_scene_node_destroy(&m_content_tree->node);
        m_content_tree = nullptr;
    }
}

void
Toplevel::configure_x11(int w, int h)
{
    int lx = 0, ly = 0;
    wlr_scene_node_coords(&m_tree->node, &lx, &ly);
    wlr_xwayland_surface_configure(m_xsurface, lx, ly, std::max(w, 1),
                                   std::max(h, 1));
}

void
Toplevel::sync_x11_position()
{
    if (!m_xsurface)
        return;
    int lx = 0, ly = 0;
    wlr_scene_node_coords(&m_tree->node, &lx, &ly);
    if (lx != m_xsurface->x || ly != m_xsurface->y)
        wlr_xwayland_surface_configure(m_xsurface, lx, ly, m_xsurface->width,
                                       m_xsurface->height);
}

void
Toplevel::on_x_request_configure(wlr_xwayland_surface_configure_event *e)
{
    // Not mapped yet: grant what it asks for. Mapped: we decide the geometry
    if (!m_xsurface->surface || !m_xsurface->surface->mapped)
    {
        wlr_xwayland_surface_configure(m_xsurface, e->x, e->y, e->width,
                                       e->height);
        return;
    }
    const wlr_box g = geometry();
    configure_x11(g.width, g.height);
}

void
Toplevel::on_x_request_resize(wlr_xwayland_resize_event *e)
{
    if (m_muwm.is_dragging(*this))
        m_muwm.cursor().begin_grab(*this, Cursor::Grab::Resize, e->edges);
}

void
Toplevel::on_x_request_activate(void *)
{
    if (m_muwm.focused_toplevel() != this)
        set_urgent(true);
}

wlr_surface *
Toplevel::surface() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->surface;
#endif
    return m_xdg_toplevel->base->surface;
}

wlr_box
Toplevel::geometry() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
    {
        const wlr_surface *s = m_xsurface->surface;
        return {0, 0, s ? s->current.width : m_xsurface->width,
                s ? s->current.height : m_xsurface->height};
    }
#endif
    return m_xdg_toplevel->base->geometry;
}

const char *
Toplevel::title() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->title;
#endif
    return m_xdg_toplevel->title;
}

const char *
Toplevel::app_id() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->_class;
#endif
    return m_xdg_toplevel->app_id;
}

bool
Toplevel::maximized() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
        return m_xsurface->maximized_horz && m_xsurface->maximized_vert;
#endif
    return m_xdg_toplevel->scheduled.maximized;
}

bool
Toplevel::fullscreen_scheduled() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->fullscreen;
#endif
    return m_xdg_toplevel->scheduled.fullscreen;
}

// For X11 the fields already hold what the client asked for
bool Toplevel::requested_maximized() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return maximized();
#endif
    return m_xdg_toplevel->requested.maximized;
}

bool Toplevel::requested_fullscreen() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return fullscreen_scheduled();
#endif
    return m_xdg_toplevel->requested.fullscreen;
}

bool
Toplevel::activated() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_x_activated;
#endif
    return m_xdg_toplevel->current.activated;
}

bool
Toplevel::initialized() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->surface != nullptr;
#endif
    return m_xdg_toplevel->base->initialized;
}

bool
Toplevel::is_modal() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) return m_xsurface->modal;
#endif
    auto *d = wlr_xdg_dialog_v1_try_from_wlr_xdg_toplevel(m_xdg_toplevel);
    return d && d->modal;
}

bool
Toplevel::wants_float() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
    {
        for (auto t : {WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DIALOG,
                       WLR_XWAYLAND_NET_WM_WINDOW_TYPE_UTILITY,
                       WLR_XWAYLAND_NET_WM_WINDOW_TYPE_SPLASH,
                       WLR_XWAYLAND_NET_WM_WINDOW_TYPE_TOOLBAR})
            if (wlr_xwayland_surface_has_window_type(m_xsurface, t))
                return true;

        const xcb_size_hints_t *h = m_xsurface->size_hints;
        return h && (h->flags & XCB_ICCCM_SIZE_HINT_P_MIN_SIZE)
               && (h->flags & XCB_ICCCM_SIZE_HINT_P_MAX_SIZE)
               && h->min_width == h->max_width
               && h->min_height == h->max_height;
    }
#endif
    const auto &c = m_xdg_toplevel->current;
    return c.min_width == c.max_width && c.min_height == c.max_height
           && c.min_width > 0 && c.min_height > 0;
}

void
Toplevel::min_size(int &w, int &h) const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
    {
        const xcb_size_hints_t *sh = m_xsurface->size_hints;
        const bool has = sh && (sh->flags & XCB_ICCCM_SIZE_HINT_P_MIN_SIZE);
        w = has ? sh->min_width : 0;
        h = has ? sh->min_height : 0;
        return;
    }
#endif
    w = m_xdg_toplevel->current.min_width;
    h = m_xdg_toplevel->current.min_height;
}

void
Toplevel::scheduled_size(int &w, int &h) const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) { w = m_xsurface->width; h = m_xsurface->height; return; }
#endif
    w = m_xdg_toplevel->scheduled.width;
    h = m_xdg_toplevel->scheduled.height;
}

void
Toplevel::send_size(int w, int h)
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) { configure_x11(w, h); return; }
#endif
    wlr_xdg_toplevel_set_size(m_xdg_toplevel, w, h);
}

void
Toplevel::send_maximized(bool m)
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) { wlr_xwayland_surface_set_maximized(m_xsurface, m, m); return; }
#endif
    wlr_xdg_toplevel_set_maximized(m_xdg_toplevel, m);
}

void
Toplevel::send_fullscreen(bool f)
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) { wlr_xwayland_surface_set_fullscreen(m_xsurface, f); return; }
#endif
    wlr_xdg_toplevel_set_fullscreen(m_xdg_toplevel, f);
}

void
Toplevel::send_resizing(bool r)
{
    if (m_xdg_toplevel)
        wlr_xdg_toplevel_set_resizing(m_xdg_toplevel, r);
}

void
Toplevel::activate(bool a)
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
    {
        m_x_activated = a;
        wlr_xwayland_surface_activate(m_xsurface, a);
        return;
    }
#endif
    wlr_xdg_toplevel_set_activated(m_xdg_toplevel, a);
}

void
Toplevel::close()
{
#ifdef WITH_XWAYLAND
    if (m_xsurface) { wlr_xwayland_surface_close(m_xsurface); return; }
#endif
    wlr_xdg_toplevel_send_close(m_xdg_toplevel);
}

Toplevel *
Toplevel::parent() const
{
#ifdef WITH_XWAYLAND
    if (m_xsurface)
    {
        auto *p = m_xsurface->parent;
        return p && p->surface ? m_muwm.toplevel_for(p->surface) : nullptr;
    }
#endif
    wlr_xdg_toplevel *p = m_xdg_toplevel->parent;
    return p ? m_muwm.toplevel_for(p->base->surface) : nullptr;
}
#endif
