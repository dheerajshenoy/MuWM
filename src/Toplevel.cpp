#include "Toplevel.hpp"

#include "Cursor.hpp"
#include "Output.hpp"

Toplevel::Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel)
    : muwm(muwm), xdg_toplevel(xdg_toplevel)
{
    tree         = wlr_scene_tree_create(&muwm.scene()->tree);
    surface_tree = wlr_scene_xdg_surface_create(tree, xdg_toplevel->base);
    border_tree  = wlr_scene_tree_create(tree);
    xdg_toplevel->base->data = surface_tree;

    // tree is our own container, so wlroots won't hide it for us: keep the
    // borders hidden until the window maps
    wlr_scene_node_set_enabled(&tree->node, false);

    commit.connect(&xdg_toplevel->base->surface->events.commit, this,
                   &Toplevel::on_commit);
    destroy.connect(&xdg_toplevel->events.destroy, this, &Toplevel::on_destroy);
    map.connect(&xdg_toplevel->base->surface->events.map, this,
                &Toplevel::on_map);
    unmap.connect(&xdg_toplevel->base->surface->events.unmap, this,
                  &Toplevel::on_unmap);
    request_move.connect(&xdg_toplevel->events.request_move, this,
                         &Toplevel::on_request_move);
    request_resize.connect(&xdg_toplevel->events.request_resize, this,
                           &Toplevel::on_request_resize);
    request_maximize.connect(&xdg_toplevel->events.request_maximize, this,
                             &Toplevel::on_request_maximize);
    request_fullscreen.connect(&xdg_toplevel->events.request_fullscreen, this,
                               &Toplevel::on_request_fullscreen);
    request_minimize.connect(&xdg_toplevel->events.request_minimize, this,
                             &Toplevel::on_request_minimize);

    title_changed.connect(&xdg_toplevel->events.set_title, this,
                          &Toplevel::on_title_or_appid_change);
    appid_changed.connect(&xdg_toplevel->events.set_app_id, this,
                          &Toplevel::on_title_or_appid_change);

    for (auto &rect : border)
        rect = wlr_scene_rect_create(border_tree, 0, 0,
                                     muwm.config.border.unfocused_color);
}

void
Toplevel::on_commit(void *data)
{
    if (xdg_toplevel->base->initial_commit)
    {
        wlr_xdg_toplevel_set_size(xdg_toplevel, 0, 0);
    }

    // A client can draw bigger than the cell it was given (e.g. its minimum
    // size), so crop tiled windows to the cell. An empty box disables the clip
    wlr_box clip{};
    if (is_tiled() && assigned_size.width > 0 && assigned_size.height > 0)
    {
        const wlr_box &geo = xdg_toplevel->base->geometry;
        clip = {geo.x, geo.y, assigned_size.width, assigned_size.height};
    }
    wlr_scene_subsurface_tree_set_clip(&surface_tree->node, &clip);

    muwm.cursor().on_toplevel_commit(*this);
    update_border();
}

void
Toplevel::on_map(void *data)
{
    wlr_scene_node_set_enabled(&tree->node, true);
    muwm.update_idle_inhibit();

    Toplevel *p = parent();
    if (p && p->workspace)
    {
        p->workspace->add(*this);

        const wlr_box &mine   = xdg_toplevel->base->geometry;
        const wlr_box &theirs = p->xdg_toplevel->base->geometry;
        wlr_scene_node_set_position(
            &tree->node, p->tree->node.x + (theirs.width - mine.width) / 2,
            p->tree->node.y + (theirs.height - mine.height) / 2);

        if (xdg_toplevel->parent)
        {
            float_box
                = wlr_box{tree->node.x, tree->node.y, mine.width, mine.height};
            set_floating(true);
        }
    }
    else if (Output *o = muwm.current_output())
    {
        auto &current_workspace = o->current_workspace();
        current_workspace.add(*this);

        const wlr_box &area = current_workspace.usable_area(false);
        const wlr_box &mine = xdg_toplevel->base->geometry;
        auto current        = this->xdg_toplevel->current;
        if (current.min_width == current.max_width
            && current.min_height == current.max_height && current.min_width > 0
            && current.min_height > 0)
        {
            wlr_scene_node_set_position(&tree->node,
                                        (area.width - mine.width) / 2,
                                        (area.height - mine.height) / 2);
            // The client has requested a fixed size, so float it
            float_box
                = wlr_box{tree->node.x, tree->node.y, mine.width, mine.height};
            set_floating(true);
        }
    }

    // Capturing a single window, for screenshot etc.
    wlr_ext_foreign_toplevel_handle_v1_state state{
        .title  = xdg_toplevel->title,
        .app_id = xdg_toplevel->app_id,
    };
    foreign_handle = wlr_ext_foreign_toplevel_handle_v1_create(
        muwm.foreign_toplevel_list(), &state);
    if (foreign_handle)
        foreign_handle->data = this;

    toplevel_handle = wlr_foreign_toplevel_handle_v1_create(
        muwm.foreign_toplevel_manager());

    if (toplevel_handle)
    {
        foreign_request_activate.connect(
            &toplevel_handle->events.request_activate, this,
            &Toplevel::on_toplevel_request_activate);

        foreign_request_close.connect(&toplevel_handle->events.request_close,
                                      this,
                                      &Toplevel::on_toplevel_request_close);

        foreign_request_maximize.connect(
            &toplevel_handle->events.request_maximize, this,
            &Toplevel::on_toplevel_request_maximize);

        foreign_request_fullscreen.connect(
            &toplevel_handle->events.request_fullscreen, this,
            &Toplevel::on_toplevel_request_fullscreen);

        toplevel_handle->data = this;

        if (xdg_toplevel->title)
            wlr_foreign_toplevel_handle_v1_set_title(toplevel_handle,
                                                     xdg_toplevel->title);

        if (xdg_toplevel->app_id)
            wlr_foreign_toplevel_handle_v1_set_app_id(toplevel_handle,
                                                      xdg_toplevel->app_id);

        // Workspace::add ran above, before this handle existed
        if (workspace && workspace->output)
            wlr_foreign_toplevel_handle_v1_output_enter(
                toplevel_handle, workspace->output->output);
    }

    if (!workspace)
    {
        // No output to put it on yet: park it like a window whose output went
        // away, so adopt_orphans places it on workspace 1 when one appears
        orphan_workspace = 1;
        return;
    }

    if (xdg_toplevel->requested.maximized)
        set_maximized(true);
    if (xdg_toplevel->requested.fullscreen)
        set_fullscreen(true);

    if (workspace && workspace->tree->node.enabled)
        muwm.focus(xdg_toplevel->base->surface);
    else if (workspace)
        workspace->focused = this;

    // TODO: Config option to unmaximize/unfullscreen all windows on a workspace
    // when a new one appears
    for (Toplevel *t : workspace->toplevels)
    {
        if (t->xdg_toplevel->scheduled.maximized)
            t->set_maximized(false);
        if (t->is_fullscreen())
            t->set_fullscreen(false);
    }

    workspace->arrange();
}

void
Toplevel::on_unmap(void *)
{
    if (muwm.cursor().grabbed == this)
        muwm.cursor().end_grab();

    wlr_scene_node_set_enabled(&tree->node, false);
    muwm.update_idle_inhibit();

    if (foreign_handle)
    {
        wlr_ext_foreign_toplevel_handle_v1_destroy(foreign_handle);
        foreign_handle = nullptr;
    }

    if (toplevel_handle)
    {
        foreign_request_activate.disconnect();
        foreign_request_close.disconnect();
        foreign_request_maximize.disconnect();
        foreign_request_fullscreen.disconnect();

        wlr_foreign_toplevel_handle_v1_destroy(toplevel_handle);
        toplevel_handle = nullptr;
    }

    orphan_workspace = -1; // an unmapped window must not be adopted later

    Workspace *ws = workspace;
    if (!ws)
        return;

    const bool visible = ws->tree->node.enabled;

    Toplevel *p            = parent();
    const bool was_focused = ws->focused == this;

    ws->remove(*this);

    if (was_focused && p && p->workspace == ws)
        ws->focused = p;

    if (!visible)
    {
        // A window closing on a workspace you aren't looking at may empty it
        ws->output->destroy_if_empty(*ws);
        return;
    }

    if (ws->focused)
        muwm.focus(ws->focused->xdg_toplevel->base->surface);
    else
        muwm.clear_focus();

    ws->arrange();
}

void
Toplevel::on_destroy(void *data)
{
    // wlroots only destroys surface_tree; the container and the borders in
    // it are ours to destroy
    wlr_scene_node_destroy(&tree->node);

    set_icon(nullptr);

    muwm.remove_toplevel(this);
}

void
Toplevel::on_request_move(void *)
{
    if (muwm.is_dragging(*this))
    {
        if (auto *kb = wlr_seat_get_keyboard(muwm.seat()))
        {
            if (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_LOGO)
            {
                muwm.cursor().begin_grab(*this, Cursor::Grab::Move, 0);
            }
        }
    }
}

void
Toplevel::on_request_resize(wlr_xdg_toplevel_resize_event *event)
{
    if (muwm.is_dragging(*this))
        muwm.cursor().begin_grab(*this, Cursor::Grab::Resize, event->edges);
}

void
Toplevel::set_maximized(bool maximized)
{
    wlr_xdg_toplevel_set_maximized(xdg_toplevel, maximized);

    if (toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_maximized(toplevel_handle,
                                                     maximized);

    update_geometry();
    if (workspace)
        workspace->arrange();
}

void
Toplevel::set_sticky(bool s)
{
    sticky = s;

    // Child windows take their sticky colour from this one, so redraw them too
    std::vector<Toplevel *> family;
    muwm.collect_family(*this, family);
    for (Toplevel *t : family)
        t->update_border();
}

void
Toplevel::set_fullscreen(bool fullscreen)
{
    // A real fullscreen change, or the client leaving fullscreen, ends the fake
    // kind
    fake_fullscreen = false;

    wlr_xdg_toplevel_set_fullscreen(xdg_toplevel, fullscreen);

    if (toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_fullscreen(toplevel_handle,
                                                      fullscreen);
    update_geometry();
    if (workspace)
        workspace->arrange();
}

void
Toplevel::set_fake_fullscreen(bool ff)
{
    this->fake_fullscreen = ff;

    wlr_xdg_toplevel_set_fullscreen(xdg_toplevel, ff);

    if (toplevel_handle)
        wlr_foreign_toplevel_handle_v1_set_fullscreen(toplevel_handle, ff);

    // Going from real to fake fullscreen restores the window to its tile
    update_geometry();
    if (workspace)
        workspace->arrange();
}

void
Toplevel::set_floating(bool f)
{
    if (!workspace || floating == f)
        return;

    // Do not allow floating if the window is maximized or fullscreen, since
    // that would conflict with the geometry set by those states
    if (xdg_toplevel->scheduled.maximized || xdg_toplevel->scheduled.fullscreen)
        return;

    floating = f;

    wlr_scene_tree *parent_tree = get_tree();

    if (floating)
    {
        if (!float_box)
        {
            int width, height;
            wlr_output_effective_resolution(workspace->output->output, &width,
                                            &height);
            const int w = width * 3 / 5, h = height * 3 / 5;
            float_box = wlr_box{(width - w) / 2, (height - h) / 2, w, h};
        }

        wlr_scene_node_reparent(&tree->node, parent_tree);
        wlr_scene_node_set_position(&tree->node, float_box->x, float_box->y);
        wlr_xdg_toplevel_set_size(xdg_toplevel, float_box->width,
                                  float_box->height);
        muwm.raise(*this);
    }
    else
    {
        const wlr_box &geo = xdg_toplevel->base->geometry;
        float_box = wlr_box{tree->node.x, tree->node.y, geo.width, geo.height};
        wlr_scene_node_reparent(&tree->node, parent_tree);
    }

    if (workspace)
        workspace->arrange();
}

void
Toplevel::set_assigned_size(const wlr_box &box)
{
    assigned_size = box;
    wlr_xdg_toplevel_set_size(xdg_toplevel, box.width, box.height);
}

void
Toplevel::update_geometry()
{
    if (!workspace)
        return;

    Output *output = workspace->output;
    if (!output)
        return;

    wlr_scene_tree *parent_tree = get_tree();

    // Fullscreen first: a window can be both, and fullscreen wins
    if (is_fullscreen())
    {
        if (!saved)
        {
            const wlr_box &geo = xdg_toplevel->base->geometry;
            saved = wlr_box{tree->node.x, tree->node.y, geo.width, geo.height};
        }

        int width, height;
        wlr_output_effective_resolution(output->output, &width, &height);

        // Above the TOP layer, so it covers panels
        wlr_scene_node_reparent(&tree->node, parent_tree);
        wlr_scene_node_set_position(&tree->node, 0, 0);
        wlr_scene_node_raise_to_top(&tree->node);
        wlr_xdg_toplevel_set_size(xdg_toplevel, width, height);
    }

    else if (xdg_toplevel->scheduled.maximized)
    {
        if (!saved)
        {
            const wlr_box &geo = xdg_toplevel->base->geometry;
            saved = wlr_box{tree->node.x, tree->node.y, geo.width, geo.height};
        }

        int bw = hides_border() ? 0 : muwm.config.border.width;

        wlr_box usable = workspace->usable_area(false);

        // Not arranged yet: fall back to the whole output
        if (usable.width <= 0 || usable.height <= 0)
        {
            usable = {};
            wlr_output_effective_resolution(output->output, &usable.width,
                                            &usable.height);
        }

        // May be leaving fullscreen while still maximized
        wlr_scene_node_reparent(&tree->node, parent_tree);
        wlr_scene_node_set_position(&tree->node, usable.x + bw, usable.y + bw);

        wlr_scene_node_raise_to_top(&tree->node);
        wlr_xdg_toplevel_set_size(xdg_toplevel, usable.width - 2 * bw,
                                  usable.height - 2 * bw);
    }

    else if (saved)
    {
        wlr_scene_node_reparent(&tree->node, parent_tree);
        wlr_scene_node_set_position(&tree->node, saved->x, saved->y);
        wlr_xdg_toplevel_set_size(xdg_toplevel, saved->width, saved->height);
        saved.reset();
    }
}

void
Toplevel::on_request_maximize(void *)
{
    // Before the first commit there's nothing to configure; on_map handles it
    if (xdg_toplevel->base->initialized)
        set_maximized(xdg_toplevel->requested.maximized);
}

void
Toplevel::on_request_fullscreen(void *)
{
    if (xdg_toplevel->base->initialized)
        set_fullscreen(xdg_toplevel->requested.fullscreen);
}

void
Toplevel::on_request_minimize(void *)
{
    // Not supported, but still answer
    if (xdg_toplevel->base->initialized)
        wlr_xdg_surface_schedule_configure(xdg_toplevel->base);
}

// nullptr if this isn't a child window
Toplevel *
Toplevel::parent()
{
    wlr_xdg_toplevel *p = xdg_toplevel->parent;
    return p ? muwm.toplevel_for(p->base->surface) : nullptr;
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

    if (!muwm.config.border.smart)
        return false;

    if (xdg_toplevel->scheduled.maximized)
        return true;

    return workspace && workspace->tiled_windows_count() == 1 && !floating;
}

void
Toplevel::update_border()
{
    wlr_box geo = xdg_toplevel->base->geometry;
    if (is_tiled() && assigned_size.width > 0 && assigned_size.height > 0)
    {
        geo.width  = assigned_size.width;
        geo.height = assigned_size.height;
    }

    const int b = muwm.config.border.width, w = geo.width, h = geo.height;

    const wlr_box boxes[4] = {
        {-b, -b, w + 2 * b, b}, // top
        {-b, h, w + 2 * b, b},  // bottom
        {-b, 0, b, h},          // left
        {w, 0, b, h},           // right
    };

    const bool is_sticky = this->is_sticky();

    float *focused{nullptr}, *unfocused{nullptr};

    if (urgent)
    {
        focused   = muwm.config.border.urgent_color;
        unfocused = muwm.config.border.urgent_color;
    }
    else if (is_sticky)
    {
        focused   = muwm.config.border.sticky_focused_color;
        unfocused = muwm.config.border.sticky_unfocused_color;
    }
    else
    {
        focused   = muwm.config.border.focused_color;
        unfocused = muwm.config.border.unfocused_color;
    }

    if (hides_border())
    {
        for (int i = 0; i < 4; ++i)
            wlr_scene_node_set_enabled(&border[i]->node, false);
        return;
    }

    for (int i = 0; i < 4; ++i)
    {
        // Fake fullscreen tells the client it's fullscreen but keeps the border
        wlr_scene_node_set_enabled(&border[i]->node, true);
        wlr_scene_node_set_position(&border[i]->node, boxes[i].x, boxes[i].y);
        wlr_scene_rect_set_size(border[i], boxes[i].width, boxes[i].height);
        wlr_scene_rect_set_color(
            border[i], xdg_toplevel->current.activated ? focused : unfocused);
    }
}

bool
Toplevel::is_sticky()
{
    for (Toplevel *t = this; t; t = t->parent())
        if (t->sticky)
            return true;
    return false;
}

void
Toplevel::on_title_or_appid_change(void *)
{

    if (foreign_handle)
    {
        wlr_ext_foreign_toplevel_handle_v1_state state{
            .title  = xdg_toplevel->title,
            .app_id = xdg_toplevel->app_id,
        };
        wlr_ext_foreign_toplevel_handle_v1_update_state(foreign_handle, &state);
    }

    if (toplevel_handle)
    {
        if (xdg_toplevel->title)
            wlr_foreign_toplevel_handle_v1_set_title(toplevel_handle,
                                                     xdg_toplevel->title);

        if (xdg_toplevel->app_id)
            wlr_foreign_toplevel_handle_v1_set_app_id(toplevel_handle,
                                                      xdg_toplevel->app_id);
    }
}

void
Toplevel::on_toplevel_request_activate(
    wlr_foreign_toplevel_handle_v1_activated_event *event)
{
    if (!workspace || !workspace->output)
        return;

    const int n = workspace->output->number_of(*workspace);
    if (n < 0)
        return;

    workspace->output->show_workspace(n);

    muwm.focus(xdg_toplevel->base->surface);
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
        = wlr_xdg_toplevel_try_from_wlr_surface(xdg_toplevel->base->surface))
    {
        wlr_xdg_toplevel_send_close(toplevel);
    }
}

void
Toplevel::set_urgent(bool urgent)
{
    if (this->urgent == urgent)
        return;

    this->urgent = urgent;
    update_border();

    if (workspace)
        workspace->update_ws_handle();
}

bool
Toplevel::is_tiled() const
{
    return !floating && !xdg_toplevel->scheduled.maximized && !is_fullscreen();
}

bool
Toplevel::is_fullscreen() const
{
    return xdg_toplevel->scheduled.fullscreen && !fake_fullscreen;
}

wlr_scene_tree *
Toplevel::get_tree() const
{
    if (is_fullscreen())
        return workspace ? workspace->fullscreen_tree : nullptr;
    else if (floating)
        return workspace ? workspace->floating_tree : nullptr;
    else
        return workspace ? workspace->tree : nullptr;
}

// returns the modal child of this toplevel, or nullptr if there is none
Toplevel *
Toplevel::modal_child()
{
    if (!workspace)
        return nullptr;

    for (auto &child : workspace->toplevels)
    {
        if (child->xdg_toplevel->parent == xdg_toplevel)
        {
            auto *xdg_dialog = wlr_xdg_dialog_v1_try_from_wlr_xdg_toplevel(
                child->xdg_toplevel);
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
    if (new_icon == this->icon)
        return;

    if (this->icon)
    {
        wlr_xdg_toplevel_icon_v1_unref(this->icon);
    }

    if (new_icon)
        wlr_xdg_toplevel_icon_v1_ref(new_icon);
    this->icon = new_icon;
}

void
Toplevel::set_tag(const std::string &tag)
{
    this->tag = tag;
}

void
Toplevel::set_description(const std::string &description)
{
    this->description = description;
}
