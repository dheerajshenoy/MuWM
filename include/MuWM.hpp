#pragma once

#include "Listener.hpp"
#include "wlroots.hpp"

#include <memory>
#include <vector>

struct Output;

class MuWM
{
public:
    MuWM();
    ~MuWM();

    wlr_output_layout *output_layout() const
    {
        return m_output_layout;
    }

    wlr_scene *scene() const
    {
        return m_scene;
    }

    void remove_output(Output *output);

private:
    void init();

    // slots
    void on_new_output(wlr_output *output);
    void on_new_xdg_toplevel(wlr_xdg_toplevel *xdg_toplevel);

    // listeners
    Listener<MuWM, wlr_output> m_new_output_listener;
    Listener<MuWM, wlr_xdg_toplevel> m_new_xdg_toplevel_listener;

    wlr_xdg_shell *m_xdg_shell{nullptr};
    wl_event_loop *m_event_loop{nullptr};
    wl_display *m_display{nullptr};
    wlr_allocator *m_allocator{nullptr};
    wlr_output_layout *m_output_layout{nullptr};
    wlr_scene *m_scene{nullptr};
    wlr_renderer *m_renderer{nullptr};
    wlr_backend *m_backend{nullptr};
    wlr_cursor *m_cursor{nullptr};
    wlr_xcursor_manager *m_xcursor_manager{nullptr};
    wlr_compositor *m_compositor{nullptr};
    wlr_output *m_output{nullptr};
    wlr_scene_output_layout *m_scene_output_layout{nullptr};

    std::vector<std::unique_ptr<Output>> m_outputs;
};
