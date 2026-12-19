#pragma once

#include "Listener.hpp"
#include "MuWM.hpp"
#include "nlohmann/json.hpp"
#include "wlroots.hpp"

#include <array>
#include <optional>
#include <string>

class Workspace;

class Toplevel
{
public:
    Toplevel(MuWM &muwm, wlr_xdg_toplevel *xdg_toplevel);

    wlr_xdg_toplevel *xdg_toplevel() const
    {
        return m_xdg_toplevel;
    }

    void reset_float_box()
    {
        m_float_box.reset();
    }

    float height_weight() const
    {
        return m_height_weight;
    }

    void set_height_weight(float weight)
    {
        m_height_weight = weight;
    }

    void set_float_box(wlr_box float_box)
    {
        m_float_box = float_box;
    }

    wlr_scene_tree *tree() const
    {
        return m_tree;
    }

    wlr_scene_tree *surface_tree() const
    {
        return m_surface_tree;
    }

    Workspace *workspace() const
    {
        return m_workspace;
    }

    void set_workspace(Workspace *workspace)
    {
        m_workspace = workspace;
    }

    wlr_foreign_toplevel_handle_v1 *toplevel_handle() const
    {
        return m_toplevel_handle;
    }

    wlr_ext_image_capture_source_v1 *capture_source() const
    {
        return m_capture_source;
    }

    void set_capture_source(wlr_ext_image_capture_source_v1 *source)
    {
        m_capture_source = source;
    }

    bool floating() const
    {
        return m_floating;
    }

    // This window's own flag; is_sticky() also counts its parents
    bool sticky() const
    {
        return m_sticky;
    }

    bool urgent() const
    {
        return m_urgent;
    }

    bool fake_fullscreen() const
    {
        return m_fake_fullscreen;
    }

    // Workspace index it had when its output went away
    int orphan_workspace() const
    {
        return m_orphan_workspace;
    }

    void set_orphan_workspace(int workspace)
    {
        m_orphan_workspace = workspace;
    }

    Toplevel *parent() const;
    Toplevel *modal_child();

    void set_icon(wlr_xdg_toplevel_icon_v1 *icon);
    void set_tag(const std::string &tag);
    void set_description(const std::string &description);

    wlr_scene_tree *get_tree() const;
    bool is_tiled() const;
    // Really fullscreen: scheduled fullscreen state, but not the fake kind
    bool is_fullscreen() const;

    bool is_sticky() const;
    void set_sticky(bool sticky);
    void set_maximized(bool maximized);
    void set_fullscreen(bool fullscreen);
    void set_fake_fullscreen(bool fake_fullscreen);
    void set_floating(bool floating);
    void set_urgent(bool urgent);
    // Asks the client for box's size and remembers the whole box
    void set_assigned_size(const wlr_box &box);
    void update_geometry();
    void update_border();
    void update_blur();
    void update_opacity();
    void update_shadow();
    bool hides_border() const;
    int titlebar_height() const;
    nlohmann::json to_json() const;
    void update_titlebar_title(float scale = 1.0f);

#ifdef WITH_XWAYLAND
    Toplevel(MuWM &muwm, wlr_xwayland_surface *xsurface);
    // Re-sends the window's layout position (X11 clients must know it)
    void sync_x11_position();
#endif
    wlr_surface *surface() const; // null for X11 until associated
    wlr_box geometry() const;     // by value
    const char *title() const;
    const char *app_id() const;
    bool maximized() const; // scheduled state
    bool fullscreen_scheduled() const;
    bool requested_maximized() const;
    bool requested_fullscreen() const;
    bool activated() const;
    bool initialized() const;
    bool is_modal() const;
    bool wants_float() const;
    void min_size(int &w, int &h) const;
    void scheduled_size(int &w, int &h) const;
    void send_size(int w, int h);
    void send_maximized(bool m);
    void send_fullscreen(bool f);
    void send_resizing(bool r);
    void activate(bool a);
    void close();

private:
    void init_scene();
    void on_request_move(void *);
    void on_request_resize(wlr_xdg_toplevel_resize_event *event);
    void on_commit(void *data);
    void on_map(void *data);
    void on_unmap(void *data);
    void on_destroy(void *data);
    void on_request_maximize(void *);
    void on_request_fullscreen(void *);
    void on_request_minimize(void *);
    void on_title_or_appid_change(void *);

    void on_toplevel_request_activate(
        wlr_foreign_toplevel_handle_v1_activated_event *event);
    void on_toplevel_request_maximize(
        wlr_foreign_toplevel_handle_v1_maximized_event *event);
    void on_toplevel_request_fullscreen(
        wlr_foreign_toplevel_handle_v1_fullscreen_event *event);
    void on_toplevel_request_close(void *);

    MuWM &m_muwm;
    wlr_xdg_toplevel *m_xdg_toplevel{nullptr};
    // for the border rectangles (so that it's not captured when
    // screenrecording etc.)
    wlr_box m_assigned_size{};
    wlr_scene_tree *m_titlebar_tree{nullptr};
    wlr_scene_tree *m_border_tree{nullptr};
    wlr_scene_tree *m_surface_tree{nullptr}; // holds the two trees below
    wlr_scene_tree *m_content_tree{nullptr}; // the window itself
    wlr_scene_tree *m_popup_tree{nullptr};
    wlr_scene_tree *m_shadow_tree{nullptr};
    wlr_scene_tree *m_blur_tree{nullptr};
#ifdef WITH_SCENEFX
    wlr_scene_shadow *m_shadow{nullptr};
    wlr_scene_blur *m_blur{nullptr};
#endif
    wlr_scene_tree *m_tree{nullptr};
    Workspace *m_workspace{nullptr};
    wlr_scene_rect *m_titlebar_rect{nullptr};
    std::array<wlr_scene_rect *, 4> m_border{};
    wlr_ext_foreign_toplevel_handle_v1 *m_foreign_handle{nullptr};
    wlr_foreign_toplevel_handle_v1 *m_toplevel_handle{nullptr};
    wlr_ext_image_capture_source_v1 *m_capture_source{nullptr};
    bool m_floating{false};
    bool m_sticky{false};
    bool m_urgent{false};
    bool m_fake_fullscreen{false};
    // workspace index it had when its output went away
    int m_orphan_workspace{-1};
    std::optional<wlr_box> m_saved;     // set while maximized or fullscreen
    std::optional<wlr_box> m_float_box; // last floating position and size
    wlr_xdg_toplevel_icon_v1 *m_icon{nullptr};
    std::string m_tag;
    std::string m_description;

    Listener<Toplevel> m_map, m_unmap, m_destroy, m_commit;
    Listener<Toplevel> m_request_move;
    Listener<Toplevel, wlr_xdg_toplevel_resize_event> m_request_resize;
    Listener<Toplevel> m_request_maximize, m_request_fullscreen,
        m_request_minimize, m_title_changed, m_appid_changed;

    Listener<Toplevel, void> m_foreign_request_close;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_maximized_event>
        m_foreign_request_maximize;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_activated_event>
        m_foreign_request_activate;
    Listener<Toplevel, wlr_foreign_toplevel_handle_v1_fullscreen_event>
        m_foreign_request_fullscreen;

    wlr_scene_buffer *m_titlebar_scene_buffer{nullptr};
    int m_titlebar_width{0}; // width the title was last rendered for

    float m_height_weight{1.0f};

#ifdef WITH_XWAYLAND
    void configure_x11(int w, int h);
    void on_x_associate(void *);
    void on_x_dissociate(void *);
    void on_x_request_configure(wlr_xwayland_surface_configure_event *e);
    void on_x_request_resize(wlr_xwayland_resize_event *e);
    void on_x_request_activate(void *);

    wlr_xwayland_surface *m_xsurface{nullptr};
    bool m_x_activated{false};
    Listener<Toplevel> m_associate, m_dissociate, m_x_request_activate;
    Listener<Toplevel, wlr_xwayland_surface_configure_event>
        m_x_request_configure;
    Listener<Toplevel, wlr_xwayland_resize_event> m_x_request_resize;
#endif
};
