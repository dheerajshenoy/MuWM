#pragma once

#include <cstdint>
#include <string>

extern "C"
{
#include <cairo/cairo.h>
#include <wlr/interfaces/wlr_buffer.h>
#define static
#include <wlr/types/wlr_scene.h>
#undef static
}

class CairoBuffer
{
public:
    struct Style
    {
        std::string font = "Sans Bold 11";
        float color[4]   = {1.0, 1.0, 1.0, 1.0};
        float bg[4]      = {0.0, 0.0, 0.0, 0.0};
        int max_width    = 0;
    };

    static wlr_buffer *create(const std::string &text, float scale,
                              const Style &style, int &width, int &height);

private:
    struct CairoWlrBuffer
    {
        wlr_buffer base;
        cairo_surface_t *surface;
    };

    static void handle_destroy(struct wlr_buffer *buffer);
    static bool handle_begin_access(wlr_buffer *buffer, uint32_t flags,
                                    void **data, uint32_t *format,
                                    std::size_t *stride);

    static void handle_end_access(wlr_buffer *buffer);

    static const wlr_buffer_impl m_impl;
};
