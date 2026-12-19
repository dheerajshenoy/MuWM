#pragma once

#include "LayoutType.hpp"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// What to do when a window asks to be activated
enum class FocusOnActivation
{
    Smart,  // focus it if its workspace is shown, otherwise mark it urgent
    Urgent, // only mark it urgent
    Focus,
    None,
};

enum class TitleBarIconPosition
{
    Left,
    Right,
};

struct Config
{
    LayoutType default_layout             = LayoutType::MasterStack;
    FocusOnActivation focus_on_activation = FocusOnActivation::Urgent;
    bool allow_tearing         = false; // TODO: Implement tearing handling
    bool modal_parent_blocking = true;  // TODO: Implement modal parent blocking
    bool focus_follows_mouse   = true;
    bool client_side_decorations      = false;
    bool follow_moved_window          = true;
    // Warp the pointer to the output that gains focus
    bool cursor_warp_on_output_switch = true;

    struct Titlebar
    {
        bool enabled            = true;
        int height              = 24;
        int font_size           = 12;
        bool smart              = true;
        std::string font_family = "sans-serif";
        bool floating_only      = false;

        struct Icon
        {
            bool enabled                  = true;
            int size                      = 24;
            std::string theme             = "";
            TitleBarIconPosition position = TitleBarIconPosition::Left;
        } icon;
    } titlebar;

    struct Layout
    {
        struct MasterStack
        {
            int master_count   = 1;
            float master_ratio = 0.5f;
        } master_stack;

        struct Monocle
        {
        } monocle;

    } layout;

    /* SceneFX required */
    struct Blur
    {
        bool enabled = true;
        int radius   = 10;
    } blur;

    /* SceneFX required */
    struct Shadow
    {
        bool enabled       = true;
        float color[4]     = {0.5f, 0.0f, 0.0f, 0.5f};
        int blur_radius    = 10;
        int offset_x       = 0;
        int offset_y       = 0;
        bool floating_only = false;
    } shadow;

    struct Opacity
    {
        bool enabled    = true;
        float focused   = 1.0f;
        float unfocused = 0.8f;
    } opacity;

    struct Workspace
    {
        bool on_demand = false;
        std::vector<std::string> names
            = {"1", "2", "3", "4", "5", "6", "7", "8", "9"};
    } workspace;

    struct Cursor
    {
        std::string theme = "";
        int size          = 24;
    } cursor;

    struct Keyboard
    {
        int repeat_rate          = 25;  // keys per second
        int repeat_delay         = 600; // milliseconds
        std::string model        = "";
        std::string variant      = "";
        std::string options      = "";
        std::string options_file = "";
        std::string layout       = "us";
    } keyboard;

    struct Mouse
    {
        std::string accel_profile = "";
        bool left_handed          = false;
        bool natural_scroll       = false;
        bool scroll_button        = false; // true = scroll with middle button
        int rotation              = 0;     // degrees
        float scroll_factor       = 1.0f;
        float sensitivity         = 0.0f; // [-1, 1], 0 = device default
    } mouse;

    struct Touchpad
    {
        std::string accel_profile  = "";
        std::string tap_button_map = "lrm";
        bool drag_lock             = true;
        bool drag                  = true;
        bool tap_to_click          = true;
        bool natural_scroll        = false;
        int drag_3fg               = 0;
        float scroll_factor        = 1.0f;
        float sensitivity          = 0.0f; // [-1, 1], 0 = device default
        bool disable_while_typing  = false;
        bool middle_emulation      = false;
    } touchpad;

    struct Border
    {
        int width                       = 2;
        float focused_color[4]          = {1.0f, 0.0f, 0.0f, 1.0f};
        float unfocused_color[4]        = {0.5f, 0.5f, 0.5f, 1.0f};
        float sticky_focused_color[4]   = {0.0f, 1.0f, 0.0f, 1.0f};
        float sticky_unfocused_color[4] = {0.0f, 0.5f, 0.0f, 1.0f};
        float urgent_color[4]           = {1.0f, 0.0f, 1.0f, 1.0f};
        bool smart                      = false;
    } border;

    struct Gaps
    {
        bool smart = false;
        int inner  = 10;
        int outer  = 10;
    } gaps;

    struct IPC
    {
        bool enabled = true;
        std::string socket_path{""};
    } ipc;

    struct OutputConfig
    {
        struct Mode
        {
            int width   = 0;
            int height  = 0;
            int refresh = 0; // mHz, 0 lets the backend pick

            bool operator==(const Mode &) const = default;
        };

        struct Position
        {
            int x = 0; // layout coordinates
            int y = 0;

            bool operator==(const Position &) const = default;
        };

        std::optional<bool> adaptive_sync;
        std::optional<float> scale;
        std::optional<int> rotation; // degrees: 0, 90, 180 or 270
        std::optional<Mode> mode;
        std::optional<Position> position;
        std::optional<bool> enabled;

        bool operator==(const OutputConfig &) const = default;
    };

    std::unordered_map<std::string, OutputConfig> outputs;
};
