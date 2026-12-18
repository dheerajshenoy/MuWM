#include "CairoBuffer.hpp"

#include <cmath>
#include <memory>

extern "C"
{
#include <drm_fourcc.h>
#include <pango/pangocairo.h>
}

const wlr_buffer_impl CairoBuffer::m_impl = {
    .destroy               = CairoBuffer::handle_destroy,
    .begin_data_ptr_access = CairoBuffer::handle_begin_access,
    .end_data_ptr_access   = CairoBuffer::handle_end_access,
};

void
CairoBuffer::handle_destroy(struct wlr_buffer *buffer)
{
    auto *cairo_buffer = reinterpret_cast<CairoWlrBuffer *>(buffer);
    cairo_surface_destroy(cairo_buffer->surface);
    delete cairo_buffer;
}

bool
CairoBuffer::handle_begin_access(wlr_buffer *buffer, uint32_t flags,
                                 void **data, uint32_t *format,
                                 std::size_t *stride)
{
    if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE)
        return false;

    auto *cairo_buffer = reinterpret_cast<CairoWlrBuffer *>(buffer);
    cairo_surface_flush(cairo_buffer->surface);

    *data   = cairo_image_surface_get_data(cairo_buffer->surface);
    *stride = cairo_image_surface_get_stride(cairo_buffer->surface);
    *format = DRM_FORMAT_ARGB8888;

    return true;
}

void
CairoBuffer::handle_end_access(wlr_buffer * /*wlr_buf*/)
{
}

wlr_buffer *
CairoBuffer::create(const std::string &text, float scale, const Style &style,
                    int &width, int &height)
{
    using SurfacePtr
        = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>;
    using CairoPtr  = std::unique_ptr<cairo_t, decltype(&cairo_destroy)>;
    using LayoutPtr = std::unique_ptr<PangoLayout, decltype(&g_object_unref)>;
    using FontPtr   = std::unique_ptr<PangoFontDescription,
                                      decltype(&pango_font_description_free)>;

    FontPtr font_desc(pango_font_description_from_string(style.font.c_str()),
                      pango_font_description_free);

    SurfacePtr dummy_surf(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1),
                          cairo_surface_destroy);
    CairoPtr dummy_cr(cairo_create(dummy_surf.get()), cairo_destroy);
    LayoutPtr dummy_layout(pango_cairo_create_layout(dummy_cr.get()),
                           g_object_unref);

    pango_layout_set_font_description(dummy_layout.get(), font_desc.get());
    pango_layout_set_text(dummy_layout.get(), text.c_str(), -1);

    if (style.max_width > 0)
    {
        pango_layout_set_width(dummy_layout.get(),
                               style.max_width * PANGO_SCALE);
        pango_layout_set_ellipsize(dummy_layout.get(), PANGO_ELLIPSIZE_END);
    }

    pango_layout_get_pixel_size(dummy_layout.get(), &width, &height);

    if (width <= 0)
        width = 1;
    if (height <= 0)
        height = 1;

    int phys_w = static_cast<int>(std::ceil(width * scale));
    int phys_h = static_cast<int>(std::ceil(height * scale));

    SurfacePtr surface(
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, phys_w, phys_h),
        cairo_surface_destroy);
    cairo_surface_set_device_scale(surface.get(), scale, scale);

    CairoPtr cr(cairo_create(surface.get()), cairo_destroy);

    cairo_set_source_rgba(cr.get(), style.bg[0], style.bg[1], style.bg[2],
                          style.bg[3]);
    cairo_paint(cr.get());

    cairo_set_source_rgba(cr.get(), style.color[0], style.color[1],
                          style.color[2], style.color[3]);
    LayoutPtr layout(pango_cairo_create_layout(cr.get()), g_object_unref);
    pango_layout_set_font_description(layout.get(), font_desc.get());
    pango_layout_set_text(layout.get(), text.c_str(), -1);

    if (style.max_width > 0)
    {
        pango_layout_set_width(layout.get(), style.max_width * PANGO_SCALE);
        pango_layout_set_ellipsize(layout.get(), PANGO_ELLIPSIZE_END);
    }

    pango_cairo_show_layout(cr.get(), layout.get());
    cairo_surface_flush(surface.get());

    auto *buf = new CairoWlrBuffer{};
    wlr_buffer_init(&buf->base, &m_impl, phys_w, phys_h);
    buf->surface = surface.release();

    return &buf->base;
}
