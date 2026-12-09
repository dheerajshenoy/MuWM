#pragma once

#include <string>

struct Config
{
    std::string default_layout{"tile"};

    struct Border
    {
        int width{2};
        float focused_color[4]{1.0f, 0.0f, 0.0f, 1.0f};
        float unfocused_color[4]{0.5f, 0.5f, 0.5f, 1.0f};
        bool smart{false};
    } border;

    struct Gaps
    {
        bool smart{false};
        int inner{10};
        int outer{10};
    } gaps;
};
