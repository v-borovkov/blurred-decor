#include "decor_render.hpp"
#include <pango/pangocairo.h>
#include <cmath>
#include <algorithm>

void build_superellipse_path(cairo_t *cr, double x, double y, double w, double h, double rx, double ry, double n)
{
    rx = std::min(rx, w * 0.5);
    ry = std::min(ry, h * 0.5);
    if (rx <= 0.5 || ry <= 0.5)
    {
        cairo_rectangle(cr, x, y, w, h);
        return;
    }

    const int steps = 96;
    const double exp_val = 2.0 / n;

    double cx_tr = x + w - rx, cy_tr = y + ry;
    double cx_br = x + w - rx, cy_br = y + h - ry;
    double cx_bl = x + rx, cy_bl = y + h - ry;
    double cx_tl = x + rx, cy_tl = y + ry;

    cairo_new_sub_path(cr);

    for (int i = 0; i <= steps; i++)
    {
        double t = -M_PI_2 + (M_PI_2 * i) / steps;
        double ct = std::cos(t), st = std::sin(t);
        double px = cx_tr + rx * std::copysign(std::pow(std::fabs(ct), exp_val), ct);
        double py = cy_tr + ry * std::copysign(std::pow(std::fabs(st), exp_val), st);
        if (i == 0)
            cairo_move_to(cr, px, py);
        else
            cairo_line_to(cr, px, py);
    }
    for (int i = 0; i <= steps; i++)
    {
        double t = (M_PI_2 * i) / steps;
        double ct = std::cos(t), st = std::sin(t);
        cairo_line_to(cr,
                      cx_br + rx * std::copysign(std::pow(std::fabs(ct), exp_val), ct),
                      cy_br + ry * std::copysign(std::pow(std::fabs(st), exp_val), st));
    }
    for (int i = 0; i <= steps; i++)
    {
        double t = M_PI_2 + (M_PI_2 * i) / steps;
        double ct = std::cos(t), st = std::sin(t);
        cairo_line_to(cr,
                      cx_bl + rx * std::copysign(std::pow(std::fabs(ct), exp_val), ct),
                      cy_bl + ry * std::copysign(std::pow(std::fabs(st), exp_val), st));
    }
    for (int i = 0; i <= steps; i++)
    {
        double t = M_PI + (M_PI_2 * i) / steps;
        double ct = std::cos(t), st = std::sin(t);
        cairo_line_to(cr,
                      cx_tl + rx * std::copysign(std::pow(std::fabs(ct), exp_val), ct),
                      cy_tl + ry * std::copysign(std::pow(std::fabs(st), exp_val), st));
    }
    cairo_close_path(cr);
}

static void draw_suite_button(cairo_t *cr,
                              double cx, double cy, double r,
                              bool is_light,
                              bool hovered,
                              const BlurredDecorTheme &theme,
                              RgbaColor glyph_col,
                              int kind)
{
    cairo_save(cr);
    cairo_new_path(cr);

    if (hovered)
    {
        cairo_arc(cr, cx, cy, r + 4.2, 0, 2.0 * M_PI);
        cairo_set_source_rgba(cr, theme.accent_start.r, theme.accent_start.g, theme.accent_start.b, 0.28);
        cairo_fill(cr);
        cairo_arc(cr, cx, cy, r + 2.2, 0, 2.0 * M_PI);
        cairo_set_source_rgba(cr, theme.accent_mid.r, theme.accent_mid.g, theme.accent_mid.b, 0.42);
        cairo_fill(cr);
    }

    cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
    cairo_pattern_t *fill = cairo_pattern_create_linear(cx - r, cy - r, cx + r, cy + r);
    if (is_light)
    {
        cairo_pattern_add_color_stop_rgba(fill, 0.0, 1.0, 1.0, 1.0, 0.96);
        cairo_pattern_add_color_stop_rgba(fill, 1.0, 0.89, 0.91, 0.95, 0.96);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(fill, 0.0, 0.31, 0.35, 0.43, 0.95);
        cairo_pattern_add_color_stop_rgba(fill, 1.0, 0.19, 0.22, 0.28, 0.95);
    }
    cairo_set_source(cr, fill);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(fill);

    if (hovered)
    {
        cairo_pattern_t *rim = cairo_pattern_create_linear(cx - r, cy - r, cx + r, cy + r);
        cairo_pattern_add_color_stop_rgba(rim, 0.0, theme.accent_start.r, theme.accent_start.g, theme.accent_start.b, 0.95);
        cairo_pattern_add_color_stop_rgba(rim, 1.0, theme.accent_end.r, theme.accent_end.g, theme.accent_end.b, 0.95);
        cairo_set_source(cr, rim);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
        cairo_pattern_destroy(rim);
    }
    else
    {
        cairo_set_source_rgba(cr, is_light ? 0.55 : 0.65, is_light ? 0.60 : 0.72, is_light ? 0.70 : 0.84, 0.45);
        cairo_set_line_width(cr, 1.1);
        cairo_stroke(cr);
    }

    cairo_set_source_rgba(cr, glyph_col.r, glyph_col.g, glyph_col.b, 0.96);
    cairo_set_line_width(cr, 1.7);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);

    cairo_new_path(cr);
    if (kind == 0)
    {
        cairo_move_to(cr, cx - 4.0, cy + 0.5);
        cairo_line_to(cr, cx + 4.0, cy + 0.5);
        cairo_stroke(cr);
    }
    else if (kind == 1)
    {
        cairo_rectangle(cr, cx - 3.6, cy - 3.6, 7.2, 7.2);
        cairo_stroke(cr);
    }
    else
    {
        cairo_move_to(cr, cx - 3.5, cy - 3.5);
        cairo_line_to(cr, cx + 3.5, cy + 3.5);
        cairo_move_to(cr, cx + 3.5, cy - 3.5);
        cairo_line_to(cr, cx - 3.5, cy + 3.5);
        cairo_stroke(cr);
    }

    cairo_restore(cr);
}

void render_blurred_ssd_back(cairo_t *cr, const DecorFrameMetrics &m, const BlurredDecorTheme &theme)
{
    if (m.width <= 0 || m.height <= 0)
        return;

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    double w = (double)m.width;
    double h = (double)m.height;
    double rx = m.maximized ? 0.0 : theme.rx;
    double ry = m.maximized ? 0.0 : theme.ry;
    double n = theme.exponent_n;
    double alpha = theme.blur_enabled ? std::clamp(theme.glass_opacity + 0.40, 0.84, 0.97) : 0.98;

    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);
    if (theme.shadow_enabled && theme.shadow_intensity > 0.01 && !m.maximized)
    {
        double sh = theme.shadow_intensity;
        for (int i = 6; i >= 1; i--)
        {
            double inset = (double)i * 0.65;
            double a = (0.014 + (6.0 - i) * 0.004) * sh;
            cairo_save(cr);
            build_superellipse_path(cr, inset, inset, w - inset * 2.0, h - inset * 2.0,
                                    std::max(0.0, rx - inset), std::max(0.0, ry - inset), n);
            cairo_set_source_rgba(cr, 0.02, 0.03, 0.05, std::min(0.45, a));
            cairo_set_line_width(cr, 2.2);
            cairo_stroke(cr);
            cairo_restore(cr);
        }
    }
    build_superellipse_path(cr, 0.5, 0.5, w - 1.0, h - 1.0, rx, ry, n);
    cairo_clip(cr);

    cairo_pattern_t *bg = cairo_pattern_create_linear(0, 0, w, h);
    if (theme.is_light)
    {
        cairo_pattern_add_color_stop_rgba(bg, 0.0, 0.96, 0.97, 0.99, alpha);
        cairo_pattern_add_color_stop_rgba(bg, 1.0, 0.87, 0.89, 0.94, alpha);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(bg, 0.0, 0.14, 0.16, 0.21, alpha);
        cairo_pattern_add_color_stop_rgba(bg, 1.0, 0.07, 0.09, 0.13, std::min(0.99, alpha + 0.04));
    }
    cairo_set_source(cr, bg);
    cairo_paint(cr);
    cairo_pattern_destroy(bg);
}

void render_blurred_ssd_front(cairo_t *cr, const DecorFrameMetrics &m, const BlurredDecorTheme &theme)
{
    if (m.width <= 0 || m.height <= 0)
        return;

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    double sp = m.maximized ? 0.0 : (double)m.shadow_pad;
    double w = (double)m.width - sp * 2.0;
    double h = (double)m.height - sp * 2.0;
    if (w <= 0 || h <= 0)
        return;

    double rx = m.maximized ? 0.0 : theme.rx;
    double ry = m.maximized ? 0.0 : theme.ry;
    double n = theme.exponent_n;
    double b = m.maximized ? 0.0 : (double)m.border_size;
    double hdr_h = (double)m.title_height;

    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);

    /* 0. Outer Superellipse Ambient Drop Shadow inside shadow_pad */
    if (!m.maximized && sp > 0.5 && theme.shadow_enabled && theme.shadow_intensity > 0.01)
    {
        double sh = theme.shadow_intensity;
        int steps = 12;
        for (int i = steps; i >= 1; i--)
        {
            double spread = sp * ((double)i / (double)steps) * 0.92;
            double y_off = spread * 0.32;
            double a = (0.010 + (steps - i) * 0.0026) * sh;
            cairo_save(cr);
            build_superellipse_path(cr,
                                    sp - spread,
                                    sp - spread + y_off,
                                    w + spread * 2.0,
                                    h + spread * 2.0,
                                    rx + spread,
                                    ry + spread,
                                    n);
            cairo_set_source_rgba(cr, 0.03, 0.04, 0.07, std::min(0.42, a));
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }

    cairo_save(cr);
    cairo_translate(cr, sp, sp);

    /* Clip to outer superellipse and fill frame (top concave header + sides + bottom mask) */
    cairo_save(cr);
    build_superellipse_path(cr, 0.5, 0.5, w - 1.0, h - 1.0, rx, ry, n);
    cairo_clip(cr);

    cairo_pattern_t *fg = cairo_pattern_create_linear(0, 0, 0, hdr_h + 12.0);
    if (theme.is_light)
    {
        cairo_pattern_add_color_stop_rgba(fg, 0.0, 0.99, 0.99, 1.00, 0.97);
        cairo_pattern_add_color_stop_rgba(fg, 1.0, 0.89, 0.91, 0.95, 0.95);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(fg, 0.0, 0.34, 0.37, 0.44, 0.95);
        cairo_pattern_add_color_stop_rgba(fg, 1.0, 0.19, 0.21, 0.26, 0.92);
    }
    cairo_set_source(cr, fg);
    cairo_paint(cr);
    cairo_pattern_destroy(fg);

    /* Punch inner superellipse hole so client app shows through with bottom corners clipped */
    double client_x = b;
    double client_y = hdr_h;
    double client_w = std::max(1.0, w - b * 2.0);
    double client_h = std::max(1.0, h - hdr_h - b);
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    build_superellipse_path(cr, client_x, client_y, client_w, client_h,
                            std::max(0.0, rx - b), std::max(0.0, ry - b), n);
    cairo_fill(cr);
    cairo_restore(cr);

    /* Window Title */
    if (!m.title.empty())
    {
        PangoLayout *layout = pango_cairo_create_layout(cr);
        PangoFontDescription *desc = pango_font_description_from_string(m.font.c_str());
        pango_layout_set_font_description(layout, desc);
        pango_font_description_free(desc);

        pango_layout_set_text(layout, m.title.c_str(), -1);
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_MIDDLE);
        int max_title_w = std::max(40, (int)(w - 220));
        pango_layout_set_width(layout, max_title_w * PANGO_SCALE);

        int tw = 0, th = 0;
        pango_layout_get_pixel_size(layout, &tw, &th);

        if (theme.is_light)
            cairo_set_source_rgba(cr, 0.09, 0.11, 0.14, m.active ? 0.95 : 0.60);
        else
            cairo_set_source_rgba(cr, 0.95, 0.96, 0.98, m.active ? 0.95 : 0.58);

        cairo_move_to(cr, (w - tw) * 0.5, (hdr_h - th) * 0.5);
        pango_cairo_show_layout(cr, layout);
        g_object_unref(layout);
    }

    /* Circular Suite Window Buttons (Right Side) */
    double btn_r = 10.5;
    double cy = hdr_h * 0.5;
    double right_margin = m.maximized ? 22.0 : std::max(24.0, rx * 0.72);
    double close_cx = w - right_margin;
    double max_cx = close_cx - 26.0;
    double min_cx = max_cx - 26.0;

    draw_suite_button(cr, min_cx, cy, btn_r, theme.is_light,
                      m.hover == DecorButtonHover::MINIMIZE, theme,
                      {0.94, 0.65, 0.16, 1.0}, 0);
    draw_suite_button(cr, max_cx, cy, btn_r, theme.is_light,
                      m.hover == DecorButtonHover::MAXIMIZE, theme,
                      {0.18, 0.80, 0.44, 1.0}, 1);
    draw_suite_button(cr, close_cx, cy, btn_r, theme.is_light,
                      m.hover == DecorButtonHover::CLOSE, theme,
                      {1.00, 0.37, 0.34, 1.0}, 2);

    cairo_restore(cr);

    /* Outer 2px Accent Gradient Rim */
    if (!m.maximized)
    {
        cairo_save(cr);
        build_superellipse_path(cr, 1.0, 1.0, w - 2.0, h - 2.0, rx, ry, n);

        cairo_pattern_t *rim = cairo_pattern_create_linear(0, 0, w, h);
        double rim_a = m.active ? 0.95 : 0.42;
        cairo_pattern_add_color_stop_rgba(rim, 0.0, theme.accent_start.r, theme.accent_start.g, theme.accent_start.b, rim_a);
        cairo_pattern_add_color_stop_rgba(rim, 0.5, theme.accent_mid.r, theme.accent_mid.g, theme.accent_mid.b, rim_a);
        cairo_pattern_add_color_stop_rgba(rim, 1.0, theme.accent_end.r, theme.accent_end.g, theme.accent_end.b, rim_a);

        cairo_set_source(cr, rim);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
        cairo_pattern_destroy(rim);
        cairo_restore(cr);
    }

    cairo_restore(cr);
}
