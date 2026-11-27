#pragma once

#include <string>
#include <array>

struct RgbaColor
{
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;
    double a = 1.0;
};

struct BlurredDecorTheme
{
    bool is_light = false;
    bool blur_enabled = true;
    double glass_opacity = 0.48;
    bool shadow_enabled = true;
    double shadow_intensity = 1.0;

    RgbaColor accent_start{1.00, 0.72, 0.34, 0.94};
    RgbaColor accent_mid{1.00, 0.42, 0.00, 0.96};
    RgbaColor accent_end{0.82, 0.25, 0.00, 0.92};

    /* Clamped SSD Superellipse Geometry so app content is never cut off */
    double rx = 26.0;
    double ry = 24.0;
    double exponent_n = 3.8;
};

RgbaColor parse_hex_color(const std::string &hex, const RgbaColor &fallback);
std::string get_blurred_theme_dir();
std::string get_blurred_theme_file();
BlurredDecorTheme load_blurred_decor_theme();