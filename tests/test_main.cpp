#include "../src/decor_theme.hpp"
#include "../src/decor_render.hpp"
#include <glib.h>
#include <glib/gstdio.h>
#include <cassert>
#include <cmath>
#include <cstdio>

static void test_parse_hex_color()
{
    RgbaColor fb{0.1, 0.2, 0.3, 0.5};
    RgbaColor c = parse_hex_color("#FF6B00", fb);
    g_assert_cmpfloat_with_epsilon(c.r, 1.0, 0.01);
    g_assert_cmpfloat_with_epsilon(c.g, 107.0 / 255.0, 0.01);
    g_assert_cmpfloat_with_epsilon(c.b, 0.0, 0.01);

    RgbaColor bad = parse_hex_color("not-a-color", fb);
    g_assert_cmpfloat_with_epsilon(bad.r, fb.r, 0.001);
    g_assert_cmpfloat_with_epsilon(bad.g, fb.g, 0.001);
}

static void test_load_theme_clamping()
{
    char *tmp_dir = g_dir_make_tmp("blurred-decor-test-XXXXXX", nullptr);
    g_assert_nonnull(tmp_dir);
    g_setenv("XDG_CONFIG_HOME", tmp_dir, TRUE);

    char *cfg_dir = g_build_filename(tmp_dir, "blurred", nullptr);
    g_mkdir_with_parents(cfg_dir, 0755);
    char *ini = g_build_filename(cfg_dir, "theme.ini", nullptr);

    const char *sample =
        "[Appearance]\n"
        "mode=light\n"
        "blur_enabled=true\n"
        "glass_opacity=0.05\n"
        "shadow_enabled=true\n"
        "shadow_intensity=9.5\n"
        "accent_start=#112233\n"
        "accent_mid=#445566\n"
        "accent_end=#778899\n"
        "[Geometry]\n"
        "ry=200.0\n"
        "exponent_n=12.0\n";
    g_file_set_contents(ini, sample, -1, nullptr);

    BlurredDecorTheme t = load_blurred_decor_theme();
    g_assert_true(t.is_light);
    g_assert_cmpfloat(t.glass_opacity, >=, 0.25);
    g_assert_cmpfloat(t.shadow_intensity, <=, 2.0);
    g_assert_cmpfloat(t.ry, <=, 34.0);
    g_assert_cmpfloat(t.rx, <=, 38.0);
    g_assert_cmpfloat(t.exponent_n, <=, 6.5);

    g_unlink(ini);
    g_rmdir(cfg_dir);
    g_rmdir(tmp_dir);
    g_free(ini);
    g_free(cfg_dir);
    g_free(tmp_dir);
}

static void test_render_ssd_frames()
{
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 860, 620);
    cairo_t *cr = cairo_create(surf);

    BlurredDecorTheme theme = load_blurred_decor_theme();
    DecorFrameMetrics m;
    m.width = 860;
    m.height = 620;
    m.title_height = 40;
    m.border_size = 3;
    m.shadow_pad = 16;
    m.active = true;
    m.maximized = false;
    m.title = "Blurred Decor Sanitize Test";

    const DecorButtonHover hovers[] = {
        DecorButtonHover::NONE,
        DecorButtonHover::MINIMIZE,
        DecorButtonHover::MAXIMIZE,
        DecorButtonHover::CLOSE
    };

    for (auto h : hovers)
    {
        m.hover = h;
        render_blurred_ssd_back(cr, m, theme);
        render_blurred_ssd_front(cr, m, theme);
    }

    /* Maximized & light mode pass */
    m.maximized = true;
    m.shadow_pad = 0;
    theme.is_light = true;
    render_blurred_ssd_back(cr, m, theme);
    render_blurred_ssd_front(cr, m, theme);

    /* Zero-size safety guard */
    m.width = 0;
    m.height = 0;
    render_blurred_ssd_back(cr, m, theme);
    render_blurred_ssd_front(cr, m, theme);

    g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
    cairo_destroy(cr);
    cairo_surface_destroy(surf);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, nullptr);
    g_test_add_func("/decor/parse_hex_color", test_parse_hex_color);
    g_test_add_func("/decor/load_theme_clamping", test_load_theme_clamping);
    g_test_add_func("/decor/render_ssd_frames", test_render_ssd_frames);
    return g_test_run();
}
