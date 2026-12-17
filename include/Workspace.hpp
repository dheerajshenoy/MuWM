#pragma once

#include "Config.hpp"
#include "LayoutType.hpp"
#include "nlohmann/json.hpp"
#include "wlroots.hpp"

#include <string>
#include <vector>

class Output;
class Toplevel;

class Workspace
{
public:
    Workspace(const Config &config);

    wlr_scene_tree *tree() const
    {
        return m_tree;
    }

    wlr_scene_tree *fullscreen_tree() const
    {
        return m_fullscreen_tree;
    }

    wlr_scene_tree *floating_tree() const
    {
        return m_floating_tree;
    }

    // The three scene trees are created and destroyed together by Output
    void set_trees(wlr_scene_tree *tiled, wlr_scene_tree *floating,
                   wlr_scene_tree *fullscreen)
    {
        m_tree            = tiled;
        m_floating_tree   = floating;
        m_fullscreen_tree = fullscreen;
    }

    const std::vector<Toplevel *> &toplevels() const
    {
        return m_toplevels;
    }

    Toplevel *focused() const
    {
        return m_focused;
    }

    void set_focused(Toplevel *toplevel)
    {
        m_focused = toplevel;
    }

    LayoutType layout() const
    {
        return m_layout;
    }

    Output *output() const
    {
        return m_output;
    }

    void set_output(Output *output)
    {
        m_output = output;
    }

    wlr_ext_workspace_handle_v1 *handle() const
    {
        return m_handle;
    }

    void set_handle(wlr_ext_workspace_handle_v1 *handle)
    {
        m_handle = handle;
    }

    const std::string &id() const
    {
        return m_id;
    }

    void set_id(std::string id)
    {
        m_id = std::move(id);
    }

    const std::string &name() const
    {
        return m_name;
    }

    void set_name(std::string name)
    {
        m_name = std::move(name);
    }

    std::vector<Toplevel *> tiled_toplevels() const;

    void set_layout(LayoutType layout);

    void move_focused(wlr_direction direction);
    void update_ws_handle();
    int tiled_windows_count() const;
    wlr_box usable_area(bool include_outer_gap = true) const;
    void add(Toplevel &);
    void remove(Toplevel &);
    void swap_toplevels(Toplevel &a, Toplevel &b);
    void set_enabled(bool enabled);
    void arrange();
    Toplevel *find_adjacent(Toplevel &from, wlr_direction direction);

    nlohmann::json to_json() const;

    void set_master_count(int count);
    void set_master_ratio(float ratio);

    float master_ratio() const
    {
        return m_master_ratio;
    }

    std::vector<Toplevel *> column_of(Toplevel &t) const;

private:
    void arrange_master_stack();
    void arrange_monocle();

    void arrange_column(const std::vector<Toplevel *> &column, int x, int width,
                        int bw);
    int m_master_count{1};
    float m_master_ratio{0.5f};

    wlr_scene_tree *m_tree{nullptr};
    wlr_scene_tree *m_fullscreen_tree{nullptr};
    wlr_scene_tree *m_floating_tree{nullptr};
    std::vector<Toplevel *> m_toplevels;
    Toplevel *m_focused{nullptr};
    LayoutType m_layout{LayoutType::MasterStack};
    Output *m_output{nullptr};
    wlr_ext_workspace_handle_v1 *m_handle{nullptr};
    const Config &m_config;
    std::string m_id;
    std::string m_name;
};
