#pragma once

#include "decor_theme.hpp"
#include <cairo.h>
#include <string>

enum class DecorButtonHover
{
    NONE,
    MINIMIZE,
    MAXIMIZE,
    CLOSE
};

struct DecorFrameMetrics
{
    int width = 0;
    int height = 0;
    int title_height = 40;
    int border_size = 3;
    int shadow_pad = 0;
    bool active = true;
    bool maximized = false;
    DecorButtonHover hover = DecorButtonHover::NONE;
    std::string title;
    std::string font = "Sans Bold 10";
};

void build_superellipse_path(cairo_t *cr, double x, double y, double w, double h, double rx, double ry, double n);
void render_blurred_ssd_back(cairo_t *cr, const DecorFrameMetrics &m, const BlurredDecorTheme &g_theme);
void render_blurred_ssd_front(cairo_t *cr, const DecorFrameMetrics &m, const BlurredDecorTheme &g_theme);
