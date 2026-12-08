#include "Output.hpp"

#include "MuWM.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"
#include "wlroots.hpp"

Output::Output(MuWM *muwm, wlr_output *output) : muwm(muwm), output(output) {}

bool
Output::init()
{
    wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_enabled(&state, true);

    if (wlr_output_mode *mode = wlr_output_preferred_mode(output))
    {
        wlr_output_state_set_mode(&state, mode);
    }

    const bool committed = wlr_output_commit_state(output, &state);
    wlr_output_state_finish(&state);

    if (!committed)
    {
        wlr_log(WLR_ERROR, "Failed to commit output state");
        return false;
    }

    layout_output = wlr_output_layout_add_auto(muwm->output_layout(), output);
    if (!layout_output)
    {
        wlr_log(WLR_ERROR, "Failed to add output to layout");
        return false;
    }

    scene_output = wlr_scene_output_create(muwm->scene(), output);
    if (!scene_output)
    {
        wlr_log(WLR_ERROR, "Failed to create scene output");
        return false;
    }
    wlr_scene_output_layout_add_output(muwm->scene_layout_output(),
                                       layout_output, scene_output);

    frame_listener.connect(&output->events.frame, this, &Output::on_frame);
    destroy_listener.connect(&output->events.destroy, this,
                             &Output::on_destroy);
    request_state_listener.connect(&output->events.request_state, this,
                                   &Output::on_request_state);

    for (int i = 0; i < workspaces.size(); ++i)
    {
        workspaces[i].tree = wlr_scene_tree_create(&muwm->scene()->tree);
        wlr_scene_node_set_position(&workspaces[i].tree->node, layout_output->x,
                                    layout_output->y);
        workspaces[i].output = this;
        workspaces[i].set_enabled(i == active);
    }

    return true;
}

void
Output::on_frame(void *data)
{
    wlr_scene_output_commit(scene_output, nullptr);

    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    wlr_scene_output_send_frame_done(scene_output, &now);
}

void
Output::on_destroy(void *)
{
    Output *other = nullptr;
    for (auto &o : muwm->outputs())
        if (o.get() != this)
        {
            other = o.get();
            break;
        }

    for (std::size_t i = 0; i < workspaces.size(); ++i)
    {
        Workspace &ws = workspaces[i];

        while (!ws.toplevels.empty())
        {
            Toplevel *t = ws.toplevels.back();
            ws.remove(*t);

            if (other)
                other->workspaces[i].add(*t);
            else
                wlr_scene_node_reparent(&t->tree->node, &muwm->scene()->tree);
        }

        wlr_scene_node_destroy(&ws.tree->node);
    }

    wlr_scene_output_destroy(scene_output);
    muwm->remove_output(this); // deletes this, so it must be last
}

void
Output::show(std::size_t index)
{
    if (index >= workspaces.size() || index == active)
        return;

    workspaces[active].set_enabled(false);
    active = index;
    workspaces[active].set_enabled(true);

    if (Toplevel *t = workspaces[active].focused)
        muwm->focus(t->xdg_toplevel->base->surface);
    else
        muwm->clear_focus();
}

void
Output::on_request_state(wlr_output_event_request_state *event)
{
    wlr_output_commit_state(output, event->state);
}

void
Output::move_to_workspace(Toplevel &toplevel, size_t index)
{
    if (index >= workspaces.size())
        return;

    Workspace *old    = toplevel.workspace;
    Workspace &target = workspaces[index];
    if (!old || old == &target)
        return;

    Toplevel *root = &toplevel;
    while (Toplevel *p = root->parent())
        root = p;

    std::vector<Toplevel *> family;
    muwm->collect_family(*root, family);

    for (Toplevel *t : family)
    {
        // Skip windows that aren't mapped yet
        if (!t->workspace)
            continue;

        t->workspace->remove(*t);
        target.add(*t);
    }

    target.focused = &toplevel; // the one you were using

    if (old->focused)
        muwm->focus(old->focused->xdg_toplevel->base->surface);
    else
        muwm->clear_focus();
}
