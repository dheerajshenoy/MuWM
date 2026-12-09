#pragma once

struct Config
{
    struct Border
    {
        bool smart{false};
        int width{2};
        float focused_color[4]{1.0f, 0.0f, 0.0f, 1.0f};
        float unfocused_color[4]{0.5f, 0.5f, 0.5f, 1.0f};
    } border;

    struct Gaps
    {
        bool smart{false};
        int inner{10};
        int outer{10};
    } gaps;
};
