#include "Output.hpp"

#include "MuWM.hpp"
#include "Toplevel.hpp"
#include "Workspace.hpp"
#include "wlroots.hpp"

Output::Output(MuWM *muwm, wlr_output *output) : muwm(muwm), output(output)
{
    wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_enabled(&state, true);

    if (wlr_output_mode *mode = wlr_output_preferred_mode(output))
    {
        wlr_output_state_set_mode(&state, mode);
    }

    if (!wlr_output_commit_state(output, &state))
    {
        throw std::runtime_error("Failed to commit output state");
    }

    wlr_output_state_finish(&state);

    layout_output = wlr_output_layout_add_auto(muwm->output_layout(), output);
    if (!layout_output)
    {
        throw std::runtime_error("Failed to add output to layout");
    }

    scene_output = wlr_scene_output_create(muwm->scene(), output);
    wlr_scene_output_layout_add_output(muwm->scene_layout_output(),
                                       layout_output, scene_output);

    frame_listener.connect(&output->events.frame, this, &Output::on_frame);
    destroy_listener.connect(&output->events.destroy, this,
                             &Output::on_destroy);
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
Output::on_destroy(void *data)
{
    wlr_scene_output_destroy(scene_output);
    muwm->remove_output(this); // deletes this, so it must be last
}
