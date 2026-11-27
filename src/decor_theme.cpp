#include "decor_theme.hpp"
#include <glib.h>
#include <algorithm>
#include <cstdlib>

RgbaColor parse_hex_color(const std::string &hex, const RgbaColor &fallback)
{
    if (hex.size() < 7 || hex[0] != '#')
        return fallback;

    char *endptr = nullptr;
    unsigned long val = std::strtoul(hex.c_str() + 1, &endptr, 16);
    if (!endptr || *endptr != '\0')
        return fallback;

    RgbaColor out = fallback;
    if (hex.size() == 7)
    {
        out.r = ((val >> 16) & 0xFF) / 255.0;
        out.g = ((val >> 8) & 0xFF) / 255.0;
        out.b = (val & 0xFF) / 255.0;
        out.a = 0.95;
    }
    return out;
}

std::string get_blurred_theme_dir()
{
    char *dir = g_build_filename(g_get_user_config_dir(), "blurred", nullptr);
    std::string res(dir);
    g_free(dir);
    return res;
}

std::string get_blurred_theme_file()
{
    char *path = g_build_filename(g_get_user_config_dir(), "blurred", "theme.ini", nullptr);
    std::string res(path);
    g_free(path);
    return res;
}

BlurredDecorTheme load_blurred_decor_theme()
{
    BlurredDecorTheme theme;
    std::string path = get_blurred_theme_file();

    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path.c_str(), G_KEY_FILE_NONE, nullptr))
    {
        if (g_key_file_has_key(kf, "Appearance", "mode", nullptr))
        {
            char *mode = g_key_file_get_string(kf, "Appearance", "mode", nullptr);
            theme.is_light = (g_strcmp0(mode, "light") == 0);
            g_free(mode);
        }
        if (g_key_file_has_key(kf, "Appearance", "blur_enabled", nullptr))
            theme.blur_enabled = g_key_file_get_boolean(kf, "Appearance", "blur_enabled", nullptr);
        if (g_key_file_has_key(kf, "Appearance", "glass_opacity", nullptr))
            theme.glass_opacity = std::clamp(g_key_file_get_double(kf, "Appearance", "glass_opacity", nullptr), 0.25, 0.98);
        if (g_key_file_has_key(kf, "Appearance", "shadow_enabled", nullptr))
            theme.shadow_enabled = g_key_file_get_boolean(kf, "Appearance", "shadow_enabled", nullptr);
        if (g_key_file_has_key(kf, "Appearance", "shadow_intensity", nullptr))
            theme.shadow_intensity = std::clamp(g_key_file_get_double(kf, "Appearance", "shadow_intensity", nullptr), 0.0, 2.0);

        char *s = g_key_file_get_string(kf, "Appearance", "accent_start", nullptr);
        char *m = g_key_file_get_string(kf, "Appearance", "accent_mid", nullptr);
        char *e = g_key_file_get_string(kf, "Appearance", "accent_end", nullptr);
        if (s)
            theme.accent_start = parse_hex_color(s, theme.accent_start);
        if (m)
            theme.accent_mid = parse_hex_color(m, theme.accent_mid);
        if (e)
            theme.accent_end = parse_hex_color(e, theme.accent_end);
        g_free(s);
        g_free(m);
        g_free(e);

        /* Scale and safely clamp SSD radii so bottom client content stays readable */
        if (g_key_file_has_key(kf, "Geometry", "ry", nullptr))
        {
            double raw_ry = g_key_file_get_double(kf, "Geometry", "ry", nullptr);
            theme.ry = std::clamp(raw_ry * 0.30, 10.0, 34.0);
            theme.rx = std::clamp(raw_ry * 0.34, 12.0, 38.0);
        }
        if (g_key_file_has_key(kf, "Geometry", "exponent_n", nullptr))
        {
            theme.exponent_n = std::clamp(g_key_file_get_double(kf, "Geometry", "exponent_n", nullptr), 2.0, 6.5);
        }
    }

    g_key_file_free(kf);
    return theme;
}