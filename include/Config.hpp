#pragma once

#include <string>

struct Config
{
    std::string layout         = "master_stack";
    bool allow_tearing         = false; // TODO: Implement tearing handling
    bool modal_parent_blocking = true;  // TODO: Implement modal parent blocking
    bool resize_on_border      = false; // TODO: Implement resize on border
    bool focus_follows_mouse   = true;
    bool client_side_decorations = false;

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
        std::string theme         = "";
        int size                  = 24; // pixels
        bool left_handed          = false;
        bool natural_scroll       = false;
        int rotation              = 0; // degrees
        float scroll_factor       = 1.0f;
        float sensitivity         = 0.0f; // [-1, 1], 0 = device default
    } mouse;

    struct Touchpad
    {
        std::string tap_button_map = "lrm";
        bool drag_lock             = true;
        bool drag                  = true;
        bool tap_to_click          = true;
        bool natural_scroll        = false;
        int drag_3fg               = 0;
        float scroll_factor        = 1.0f;
        float sensitivity          = 0.0f; // [-1, 1], 0 = device default
    } touchpad;

    struct Border
    {
        int width                       = 2;
        float focused_color[4]          = {1.0f, 0.0f, 0.0f, 1.0f};
        float unfocused_color[4]        = {0.5f, 0.5f, 0.5f, 1.0f};
        float sticky_focused_color[4]   = {0.0f, 1.0f, 0.0f, 1.0f};
        float sticky_unfocused_color[4] = {0.0f, 0.5f, 0.0f, 1.0f};
        bool smart                      = false;
    } border;

    struct Gaps
    {
        bool smart = false;
        int inner  = 10;
        int outer  = 10;
    } gaps;
};
