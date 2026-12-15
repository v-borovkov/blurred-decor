#include <wayfire/plugin.hpp>
#include <wayfire/view.hpp>
#include <wayfire/toplevel-view.hpp>
#include <wayfire/toplevel.hpp>
#include <wayfire/window-manager.hpp>
#include <wayfire/txn/transaction-manager.hpp>
#include <wayfire/core.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/scene-operations.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/scene-input.hpp>
#include <wayfire/scene.hpp>
#include <wayfire/plugins/common/cairo-util.hpp>
#include <wayfire/util/log.hpp>

#include <linux/input-event-codes.h>
#include <glib.h>

#include "decor_theme.hpp"
#include "decor_render.hpp"
#include "decor_clipper.hpp"

#include <sys/inotify.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

static BlurredDecorTheme g_theme;
using RenderInstList = std::vector<wf::scene::render_instance_uptr>;

class BlurredDecorNode : public wf::scene::node_t, public wf::pointer_interaction_t
{
  public:
    wayfire_toplevel_view view;
    wf::option_wrapper_t<std::string> opt_font{"blurred-decor/font"};
    wf::option_wrapper_t<int> opt_title_h{"blurred-decor/title_height"};
    wf::option_wrapper_t<int> opt_border{"blurred-decor/border_size"};

    wf::owned_texture_t frame_tex;
    bool dirty = true;
    DecorButtonHover hover = DecorButtonHover::NONE;
    wf::pointf_t last_cursor{50.0, 20.0};
    uint32_t last_click_time = 0;
    uint32_t last_handled_press_time = 0;
    std::string active_cursor = "default";
    wf::geometry_t last_valid_bbox{0, 0, 0, 0};
    wf::geometry_t last_frame_bbox{0, 0, 0, 0};
    bool is_closing = false;
    wf::geometry_t pre_unmap_geom{0, 0, 0, 0};

    explicit BlurredDecorNode(wayfire_toplevel_view v) : node_t(false), view(v)
    {
        auto repaint_cb = [this]() {
            apply_margins();
            mark_dirty();
        };
        opt_font.set_callback(repaint_cb);
        opt_title_h.set_callback(repaint_cb);
        opt_border.set_callback(repaint_cb);
        apply_margins();
    }

    bool is_fullscreen() const
    {
        if (!view || !view->toplevel())
            return false;
        return view->toplevel()->current().fullscreen || view->toplevel()->pending().fullscreen;
    }

    void apply_margins()
    {
        if (!view || !view->toplevel() || is_closing)
            return;
        if (is_fullscreen())
        {
            auto cur = view->toplevel()->pending().margins;
            if (std::fabs(cur.left) > 0.1 || std::fabs(cur.right) > 0.1 ||
                std::fabs(cur.top) > 0.1 || std::fabs(cur.bottom) > 0.1)
            {
                view->toplevel()->pending().margins = {0.0, 0.0, 0.0, 0.0};
                wf::get_core().tx_manager->schedule_object(view->toplevel());
            }
            return;
        }
        bool is_max = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        double b = is_max ? 0.0 : (double)(int)opt_border;
        double th = (double)(int)opt_title_h;
        auto cur = view->toplevel()->pending().margins;
        if (std::fabs(cur.left - b) > 0.1 || std::fabs(cur.top - th) > 0.1)
        {
            view->toplevel()->pending().margins = {b, b, b, th};
            wf::get_core().tx_manager->schedule_object(view->toplevel());
        }
    }

    void clear_margins()
    {
        if (!view || !view->toplevel())
            return;
        view->toplevel()->pending().margins = {0.0, 0.0, 0.0, 0.0};
        wf::get_core().tx_manager->schedule_object(view->toplevel());
    }

    void mark_dirty()
    {
        if (is_closing)
            return;
        dirty = true;
        if (view && view->is_mapped())
        {
            ensure_front();
            wf::scene::update(shared_from_this(), wf::scene::update_flag::GEOMETRY);
            auto b = get_bounding_box();
            wf::scene::damage_node(this, {b.x - 20, b.y - 20, b.width + 40, b.height + 40});
        }
    }

    int current_shadow_pad() const
    {
        if (!view || !view->is_mapped() || is_fullscreen())
            return 0;
        bool is_max = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        if (is_max || !g_theme.shadow_enabled || g_theme.shadow_intensity <= 0.01)
            return 0;
        return 16;
    }

    void ensure_front()
    {
        if (!view || !view->is_mapped() || is_closing)
            return;
        auto sroot = view->get_surface_root_node();
        if (!sroot)
            return;
        auto children = sroot->get_children();
        if (children.empty() || children.front().get() != this)
            wf::scene::readd_front(sroot, shared_from_this());
    }

    wf::geometry_t get_bounding_box() override
    {
        if (!view || is_fullscreen())
            return {0, 0, 0, 0};
        if (is_closing || !view->is_mapped())
            return last_frame_bbox.width > 0 ? last_frame_bbox : last_valid_bbox;
        auto g = view->get_geometry();
        bool is_max = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        int b = is_max ? 0 : (int)opt_border;
        int th = (int)opt_title_h;
        int sp = current_shadow_pad();
        last_frame_bbox = {(double)(-b), (double)(-th), g.width, g.height};
        last_valid_bbox = {(double)(-b - sp), (double)(-th - sp), g.width + sp * 2, g.height + sp * 2};
        return last_valid_bbox;
    }

    DecorButtonHover hit_test_button(wf::pointf_t local)
    {
        if (!view || !view->is_mapped())
            return DecorButtonHover::NONE;

        auto bbox = get_bounding_box();
        double sp = (double)current_shadow_pad();
        double frame_w = bbox.width - sp * 2.0;
        if (frame_w <= 0 || bbox.height <= 0)
            return DecorButtonHover::NONE;

        wf::pointf_t flocal = {local.x - sp, local.y - sp};
        local = flocal;

        bool is_max = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        double rx = is_max ? 0.0 : g_theme.rx;
        double hdr_h = (double)(int)opt_title_h;
        double cy = hdr_h * 0.5;
        double right_margin = is_max ? 22.0 : std::max(24.0, rx * 0.72);
        double close_cx = frame_w - right_margin;
        double max_cx = close_cx - 26.0;
        double min_cx = max_cx - 26.0;
        const double hit_r = 14.0;

        auto dist2 = [local, cy](double cx) {
            double dx = local.x - cx;
            double dy = local.y - cy;
            return dx * dx + dy * dy;
        };

        if (dist2(close_cx) <= hit_r * hit_r)
            return DecorButtonHover::CLOSE;
        if (dist2(max_cx) <= hit_r * hit_r)
            return DecorButtonHover::MAXIMIZE;
        if (dist2(min_cx) <= hit_r * hit_r)
            return DecorButtonHover::MINIMIZE;
        return DecorButtonHover::NONE;
    }

    uint32_t detect_resize_edges(wf::pointf_t local)
    {
        if (!view || !view->is_mapped() || is_fullscreen() ||
            view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
            return 0;

        if (hit_test_button(local) != DecorButtonHover::NONE)
            return 0;

        auto bbox = get_bounding_box();
        double sp = (double)current_shadow_pad();
        double fw = bbox.width - sp * 2.0;
        double fh = bbox.height - sp * 2.0;
        double lx = local.x - sp;
        double ly = local.y - sp;
        if (lx < -12.0 || lx > fw + 12.0 || ly < -12.0 || ly > fh + 12.0)
            return 0;

        const double edge_m = 11.0;
        const double corner_m = 22.0;
        uint32_t edges = 0;

        bool near_left = (lx <= edge_m);
        bool near_right = (lx >= fw - edge_m);
        bool near_top = (ly <= 4.0);
        bool near_bottom = (ly >= fh - edge_m);

        bool in_corner_x = (lx <= corner_m) || (lx >= fw - corner_m);
        bool in_corner_y = (ly <= corner_m) || (ly >= fh - corner_m);

        if (near_left || (in_corner_y && lx <= corner_m))
            edges |= WLR_EDGE_LEFT;
        else if (near_right || (in_corner_y && lx >= fw - corner_m))
            edges |= WLR_EDGE_RIGHT;

        if (near_top || (in_corner_x && ly <= corner_m))
            edges |= WLR_EDGE_TOP;
        else if (near_bottom || (in_corner_x && ly >= fh - corner_m))
            edges |= WLR_EDGE_BOTTOM;

        return edges;
    }

    static std::string cursor_name_for_edges(uint32_t edges)
    {
        switch (edges)
        {
        case WLR_EDGE_TOP | WLR_EDGE_LEFT:
            return "top_left_corner";
        case WLR_EDGE_TOP | WLR_EDGE_RIGHT:
            return "top_right_corner";
        case WLR_EDGE_BOTTOM | WLR_EDGE_LEFT:
            return "bottom_left_corner";
        case WLR_EDGE_BOTTOM | WLR_EDGE_RIGHT:
            return "bottom_right_corner";
        case WLR_EDGE_TOP:
            return "top_side";
        case WLR_EDGE_BOTTOM:
            return "bottom_side";
        case WLR_EDGE_LEFT:
            return "left_side";
        case WLR_EDGE_RIGHT:
            return "right_side";
        default:
            return "default";
        }
    }

    wf::pointf_t global_to_decor_local(wf::pointf_t gpos) const
    {
        if (!view)
            return {0.0, 0.0};
        wf::geometry_t og{0, 0, 0, 0};
        if (auto out = view->get_output())
            og = out->get_layout_geometry();
        wf::geometry_t vg = view->get_geometry();
        double sp = (double)current_shadow_pad();
        return {gpos.x - (double)(og.x + vg.x) + sp,
                gpos.y - (double)(og.y + vg.y) + sp};
    }

    uint32_t edges_at_global_pos(wf::pointf_t gpos)
    {
        if (!view || !view->is_mapped() || is_fullscreen() ||
            view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
            return 0;

        auto sroot = view->get_surface_root_node();
        if (!sroot)
            return 0;

        wf::pointf_t slocal = sroot->to_local(gpos);
        auto bbox = get_bounding_box();
        wf::pointf_t local = {slocal.x - bbox.x, slocal.y - bbox.y};

        double sp = (double)current_shadow_pad();
        double fw = bbox.width - sp * 2.0;
        double fh = bbox.height - sp * 2.0;
        double lx = local.x - sp;
        double ly = local.y - sp;

        const double outer_m = 8.0;
        const double inner_m = 6.0;
        const double corner_m = 24.0;

        if (lx < -outer_m || lx > fw + outer_m || ly < -outer_m || ly > fh + outer_m)
            return 0;

        if (hit_test_button(local) != DecorButtonHover::NONE)
            return 0;

        /* Inside client interior: ignore */
        double th = (double)(int)opt_title_h;
        if (lx > inner_m && lx < fw - inner_m && ly > th && ly < fh - inner_m)
            return 0;

        uint32_t edges = 0;
        bool near_left = (lx <= inner_m);
        bool near_right = (lx >= fw - inner_m);
        bool near_top = (ly <= 4.0);
        bool near_bottom = (ly >= fh - inner_m);

        bool in_corner_x = (lx <= corner_m) || (lx >= fw - corner_m);
        bool in_corner_y = (ly <= corner_m) || (ly >= fh - corner_m);

        if (near_left || (in_corner_y && lx <= corner_m))
            edges |= WLR_EDGE_LEFT;
        else if (near_right || (in_corner_y && lx >= fw - corner_m))
            edges |= WLR_EDGE_RIGHT;

        if (near_top || (in_corner_x && ly <= corner_m))
            edges |= WLR_EDGE_TOP;
        else if (near_bottom || (in_corner_x && ly >= fh - corner_m))
            edges |= WLR_EDGE_BOTTOM;

        return edges;
    }

    void update_hover_cursor(wf::pointf_t local)
    {
        std::string desired = cursor_name_for_edges(detect_resize_edges(local));
        active_cursor = desired;
        wf::get_core().set_cursor(active_cursor);
    }

    wf::pointer_interaction_t &pointer_interaction() override
    {
        return *this;
    }

    std::optional<wf::scene::input_node_t> find_node_at(const wf::pointf_t &at) override
    {
        if (!view || !view->is_mapped() || is_fullscreen())
            return {};

        auto bbox = get_bounding_box();
        double sp = (double)current_shadow_pad();
        bool is_max = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        double outer_grab = is_max ? 0.0 : std::min(sp, 8.0);

        if (at.x < bbox.x + sp - outer_grab || at.x > bbox.x + bbox.width - sp + outer_grab ||
            at.y < bbox.y + sp - outer_grab || at.y > bbox.y + bbox.height - sp + outer_grab)
            return {};

        double inner_grab = is_max ? 0.0 : 6.0;
        double th = (double)(int)opt_title_h;
        if (at.x >= bbox.x + sp + inner_grab && at.x <= bbox.x + bbox.width - sp - inner_grab &&
            at.y >= bbox.y + sp + th && at.y <= bbox.y + bbox.height - sp - inner_grab)
            return {};

        wf::pointf_t local = {at.x - bbox.x, at.y - bbox.y};
        last_cursor = local;
        return wf::scene::input_node_t{
            .node = this,
            .local_coords = local};
    }

    void handle_pointer_enter(wf::pointf_t position) override
    {
        last_cursor = position;
        update_hover_cursor(position);
    }

    void handle_pointer_motion(wf::pointf_t pointer_position, uint32_t time_ms) override
    {
        (void)time_ms;
        last_cursor = pointer_position;
        update_hover_cursor(pointer_position);
        auto new_hover = hit_test_button(pointer_position);
        if (new_hover != hover)
        {
            hover = new_hover;
            mark_dirty();
        }
    }

    void handle_pointer_leave() override
    {
        if (active_cursor != "default")
        {
            active_cursor = "default";
            wf::get_core().set_cursor("default");
        }
        if (hover != DecorButtonHover::NONE)
        {
            hover = DecorButtonHover::NONE;
            mark_dirty();
        }
    }

    void handle_pointer_button(const wlr_pointer_button_event &event) override
    {
        if (event.state != WL_POINTER_BUTTON_STATE_PRESSED || event.button != BTN_LEFT || !view || !view->is_mapped())
            return;
        if (last_handled_press_time == event.time_msec)
            return;
        last_handled_press_time = event.time_msec;

        wf::pointf_t cur = last_cursor;

        auto btn = hit_test_button(cur);
        if (btn == DecorButtonHover::CLOSE)
        {
            view->close();
            return;
        }
        if (btn == DecorButtonHover::MAXIMIZE)
        {
            if (view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
                wf::get_core().default_wm->tile_request(view, 0);
            else
                wf::get_core().default_wm->tile_request(view, wf::TILED_EDGES_ALL);
            return;
        }
        if (btn == DecorButtonHover::MINIMIZE)
        {
            wf::get_core().default_wm->minimize_request(view, true);
            return;
        }

        uint32_t edges = detect_resize_edges(cur);
        if (edges != 0)
        {
            wf::get_core().default_wm->resize_request(view, edges);
            return;
        }

        if (cur.y - current_shadow_pad() <= (int)opt_title_h)
        {
            if (event.time_msec - last_click_time < 300)
            {
                if (view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
                    wf::get_core().default_wm->tile_request(view, 0);
                else
                    wf::get_core().default_wm->tile_request(view, wf::TILED_EDGES_ALL);
            }
            else
            {
                wf::get_core().default_wm->focus_raise_view(view);
                wf::get_core().default_wm->move_request(view);
            }
            last_click_time = event.time_msec;
        }
    }

    void rebuild_texture(int w, int h)
    {
        if (w <= 0 || h <= 0 || !view || !view->is_mapped())
            return;

        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        cairo_t *cr = cairo_create(surf);

        DecorFrameMetrics m;
        m.width = w;
        m.height = h;
        m.title_height = opt_title_h;
        m.border_size = opt_border;
        m.shadow_pad = current_shadow_pad();
        m.active = view->activated;
        m.maximized = (view->pending_tiled_edges() == wf::TILED_EDGES_ALL);
        m.hover = hover;
        m.title = view->get_title();
        m.font = opt_font;

        render_blurred_ssd_front(cr, m, g_theme);
        cairo_destroy(cr);
        cairo_surface_flush(surf);

        frame_tex = wf::owned_texture_t(surf);
        cairo_surface_destroy(surf);
        dirty = false;
    }

    void gen_render_instances(RenderInstList &instances,
                              wf::scene::damage_callback push_damage,
                              wf::output_t *shown_on) override;
};

using BlurredDecorNodePtr = std::shared_ptr<BlurredDecorNode>;
using ViewMapConn = wf::signal::connection_t<wf::view_mapped_signal>;
using DecorStateConn = wf::signal::connection_t<wf::view_decoration_state_updated_signal>;
using ViewPreUnmapConn = wf::signal::connection_t<wf::view_pre_unmap_signal>;
using ViewUnmapConn = wf::signal::connection_t<wf::view_unmapped_signal>;
using ViewGeomConn = wf::signal::connection_t<wf::view_geometry_changed_signal>;
using ViewFullscreenConn = wf::signal::connection_t<wf::view_fullscreen_signal>;
using ViewSetOutputConn = wf::signal::connection_t<wf::view_set_output_signal>;
using PointerMotionConn = wf::signal::connection_t<wf::post_input_event_signal<wlr_pointer_motion_event>>;
using PointerButtonConn = wf::signal::connection_t<wf::input_event_signal<wlr_pointer_button_event>>;

class BlurredDecorRenderInstance : public wf::scene::simple_render_instance_t<BlurredDecorNode>
{
  public:
    using simple_render_instance_t::simple_render_instance_t;

    void render(const wf::scene::render_instruction_t &data) override
    {
        if (!self->view || self->is_fullscreen())
            return;
        if (self->is_closing || !self->view->is_mapped())
        {
            auto tex = self->frame_tex.get_texture();
            if (tex && self->last_valid_bbox.width > 0 && self->last_valid_bbox.height > 0)
                data.pass->add_texture(tex, data.target, self->last_valid_bbox, data.damage);
            return;
        }

        auto bbox = self->get_bounding_box();
        if (bbox.width <= 0 || bbox.height <= 0)
            return;

        bool size_changed = (!self->frame_tex.get_texture() ||
            self->frame_tex.get_size().width != bbox.width ||
            self->frame_tex.get_size().height != bbox.height);
        uint32_t now_ms = wf::get_current_time();
        static uint32_t last_rebuild_ms = 0;
        if (self->dirty || (size_changed && (now_ms - last_rebuild_ms >= 35 || !self->frame_tex.get_texture())))
        {
            self->rebuild_texture(bbox.width, bbox.height);
            last_rebuild_ms = now_ms;
        }

        auto tex = self->frame_tex.get_texture();
        if (!tex)
            return;

        data.pass->add_texture(tex, data.target, bbox, data.damage);
    }
};

void BlurredDecorNode::gen_render_instances(RenderInstList &instances,
                                            wf::scene::damage_callback push_damage,
                                            wf::output_t *shown_on)
{
    instances.push_back(std::make_unique<BlurredDecorRenderInstance>(this, push_damage, shown_on));
}

class BlurredDecorPlugin : public wf::plugin_interface_t
{
    int inotify_fd = -1;
    int watch_wd = -1;
    struct wl_event_source *inotify_source = nullptr;
    std::vector<BlurredDecorNodePtr> active_nodes;
    std::string global_hover_cursor = "default";
    bool app_launching_cursor = false;
    struct wl_event_source *launch_cursor_timer = nullptr;

    void attach_if_needed(wayfire_toplevel_view toplevel)
    {
        if (!toplevel || !toplevel->is_mapped() || !toplevel->toplevel() || toplevel->parent != nullptr || !toplevel->should_be_decorated())
            return;

        auto existing = std::find_if(active_nodes.begin(), active_nodes.end(),
            [toplevel](const BlurredDecorNodePtr &n) { return n && n->view == toplevel; });
        if (existing != active_nodes.end())
        {
            (*existing)->apply_margins();
            (*existing)->mark_dirty();
            return;
        }

        BlurredDecorNodePtr node(new BlurredDecorNode(toplevel));
        wf::scene::add_front(toplevel->get_surface_root_node(), node);
        active_nodes.push_back(node);
    }

    void detach_view(wayfire_view view, bool reset_margins = false)
    {
        auto toplevel = wf::toplevel_cast(view);
        if (!toplevel)
            return;

        active_nodes.erase(
            std::remove_if(active_nodes.begin(), active_nodes.end(),
                       [toplevel, reset_margins](BlurredDecorNodePtr &n) {
                           if (!n || n->view == toplevel)
                           {
                               if (n)
                               {
                                   if (n->view && n->view->get_transformed_node())
                                   {
                                       n->view->get_transformed_node()->rem_transformer("blurred-bottom-clip");
                                       n->view->get_transformed_node()->rem_transformer("blurred-close-lock");
                                   }
                                   if (reset_margins)
                                       n->clear_margins();
                                   wf::scene::remove_child(n);
                                   n->view = nullptr;
                               }
                               return true;
                           }
                           return false;
                       }),
            active_nodes.end());
    }

    ViewMapConn on_view_mapped =
        [this](wf::view_mapped_signal *ev) {
            clear_launch_cursor_now();
            auto toplevel = wf::toplevel_cast(ev->view);
            if (toplevel)
                attach_if_needed(toplevel);
        };

    DecorStateConn on_decor_changed =
        [this](wf::view_decoration_state_updated_signal *ev) {
            auto toplevel = wf::toplevel_cast(ev->view);
            if (!toplevel)
                return;
            if (toplevel->should_be_decorated())
                attach_if_needed(toplevel);
            else
                detach_view(ev->view, true);
        };

    ViewPreUnmapConn on_view_pre_unmap =
        [this](wf::view_pre_unmap_signal *ev) {
            auto toplevel = wf::toplevel_cast(ev->view);
            for (auto &n : active_nodes)
            {
                if (n && n->view == toplevel)
                {
                    if (n->last_valid_bbox.width <= 0)
                        n->get_bounding_box();
                    n->pre_unmap_geom = toplevel->get_geometry();
                    n->is_closing = true;
                    n->hover = DecorButtonHover::NONE;
                }
            }
        };

    ViewUnmapConn on_view_unmap =
        [this](wf::view_unmapped_signal *ev) {
            detach_view(ev->view);
        };

    ViewGeomConn on_view_geom =
        [this](wf::view_geometry_changed_signal *ev) {
            auto toplevel = wf::toplevel_cast(ev->view);
            for (auto &n : active_nodes)
            {
                if (n && n->view == toplevel)
                {
                    if (n->is_closing)
                    {
                        auto cur_g = toplevel->get_geometry();
                        double dx = (double)(cur_g.x - n->pre_unmap_geom.x);
                        double dy = (double)(cur_g.y - n->pre_unmap_geom.y);
                        if ((std::fabs(dx) > 0.5 || std::fabs(dy) > 0.5) && toplevel->get_transformed_node())
                        {
                            toplevel->get_transformed_node()->rem_transformer("blurred-close-lock");
                            auto tr = std::make_shared<wf::scene::view_2d_transformer_t>(toplevel);
                            tr->translation_x = -dx;
                            tr->translation_y = -dy;
                            toplevel->get_transformed_node()->add_transformer(
                                tr, wf::TRANSFORMER_2D, "blurred-close-lock");
                        }
                        continue;
                    }
                    n->apply_margins();
                    n->mark_dirty();
                }
            }
        };

    ViewFullscreenConn on_view_fullscreen =
        [this](wf::view_fullscreen_signal *ev) {
            auto toplevel = wf::toplevel_cast(ev->view);
            if (!toplevel)
                return;
            if (ev->state)
            {
                detach_view(ev->view);
            }
            else if (toplevel->should_be_decorated())
            {
                attach_if_needed(toplevel);
            }
        };

    ViewSetOutputConn on_view_set_output =
        [this](wf::view_set_output_signal *ev) {
            auto toplevel = wf::toplevel_cast(ev->view);
            if (!toplevel)
                return;
            if (toplevel->is_mapped() && toplevel->should_be_decorated())
            {
                detach_view(ev->view, false);
                attach_if_needed(toplevel);
            }
        };

    BlurredDecorNodePtr find_topmost_decor_at(wf::pointf_t gpos)
    {
        auto hit = wf::get_core().scene()->find_node_at(gpos);
        if (!hit)
            return nullptr;

        if (const auto *decor_raw = dynamic_cast<const BlurredDecorNode *>(hit->node.get()))
        {
            auto it = std::find_if(active_nodes.begin(), active_nodes.end(),
                [decor_raw](const BlurredDecorNodePtr &n) {
                    return n && n.get() == decor_raw && n->view && n->view->is_mapped() && !n->is_closing;
                });
            if (it != active_nodes.end())
                return *it;
            return nullptr;
        }

        wf::scene::node_t *cur = hit->node.get();
        while (cur)
        {
            auto it = std::find_if(active_nodes.begin(), active_nodes.end(),
                [cur](const BlurredDecorNodePtr &n) {
                    return n && n->view && n->view->is_mapped() && !n->is_closing &&
                           n->view->get_surface_root_node().get() == cur;
                });
            if (it != active_nodes.end())
                return *it;
            cur = cur->parent();
        }
        return nullptr;
    }

    BlurredDecorNodePtr find_resize_target_at(wf::pointf_t gpos, uint32_t &out_edges)
    {
        out_edges = 0;

        /* Ask Wayfire's scene graph what is actually topmost/unoccluded at gpos */
        auto hit = wf::get_core().scene()->find_node_at(gpos);
        if (!hit)
            return nullptr;

        /* Case 1: Topmost hit node IS a BlurredDecorNode */
        if (const auto *decor_raw = dynamic_cast<const BlurredDecorNode *>(hit->node.get()))
        {
            auto it = std::find_if(active_nodes.begin(), active_nodes.end(),
                [decor_raw](const BlurredDecorNodePtr &n) {
                    return n && n.get() == decor_raw && n->view && n->view->is_mapped();
                });
            if (it != active_nodes.end())
            {
                uint32_t edges = (*it)->edges_at_global_pos(gpos);
                if (edges != 0)
                {
                    out_edges = edges;
                    return *it;
                }
            }
            return nullptr;
        }

        /* Case 2: Topmost hit node is a client surface (or child of a view).
         * Walk up parent nodes to find the owning view; only allow inner-edge
         * resize on THAT topmost view—never fall through to lower windows. */
        wf::scene::node_t *cur = hit->node.get();
        while (cur)
        {
            auto it = std::find_if(active_nodes.begin(), active_nodes.end(),
                [cur](const BlurredDecorNodePtr &n) {
                    return n && n->view && n->view->is_mapped() &&
                           n->view->get_surface_root_node().get() == cur;
                });
            if (it != active_nodes.end())
            {
                uint32_t edges = (*it)->edges_at_global_pos(gpos);
                if (edges != 0)
                {
                    out_edges = edges;
                    return *it;
                }
                return nullptr;
            }
            cur = cur->parent();
        }

        return nullptr;
    }

    struct wl_event_source *cursor_idle_source = nullptr;

    int launch_pulse_ticks = 0;

    static int clear_launch_cursor_timeout_cb(void *data)
    {
        auto *self = static_cast<BlurredDecorPlugin *>(data);
        if (!self->app_launching_cursor)
        {
            self->launch_cursor_timer = nullptr;
            return 0;
        }
        self->launch_pulse_ticks++;
        if (self->launch_pulse_ticks >= 90) /* ~4.5 seconds max */
        {
            self->launch_cursor_timer = nullptr;
            self->app_launching_cursor = false;
            if (self->global_hover_cursor == "default")
                wf::get_core().set_cursor("default");
            return 0;
        }
        if (self->global_hover_cursor == "default")
            wf::get_core().set_cursor("progress");
        if (self->launch_cursor_timer)
            wl_event_source_timer_update(self->launch_cursor_timer, 50);
        return 0;
    }

    void trigger_launch_cursor()
    {
        app_launching_cursor = true;
        launch_pulse_ticks = 0;
        wf::get_core().set_cursor("progress");
        if (launch_cursor_timer)
        {
            wl_event_source_remove(launch_cursor_timer);
            launch_cursor_timer = nullptr;
        }
        launch_cursor_timer = wl_event_loop_add_timer(
            wf::get_core().ev_loop, clear_launch_cursor_timeout_cb, this);
        if (launch_cursor_timer)
            wl_event_source_timer_update(launch_cursor_timer, 50);
    }

    void clear_launch_cursor_now()
    {
        if (!app_launching_cursor)
            return;
        app_launching_cursor = false;
        if (launch_cursor_timer)
        {
            wl_event_source_remove(launch_cursor_timer);
            launch_cursor_timer = nullptr;
        }
        if (global_hover_cursor == "default")
            wf::get_core().set_cursor("default");
    }

    static void apply_cursor_idle_cb(void *data)
    {
        auto *self = static_cast<BlurredDecorPlugin *>(data);
        self->cursor_idle_source = nullptr;
        if (self->global_hover_cursor != "default")
        {
            wf::get_core().set_cursor(self->global_hover_cursor);
        }
        else if (self->app_launching_cursor)
        {
            wf::get_core().set_cursor("progress");
        }
    }

    PointerMotionConn on_pointer_motion_global =
        [this](wf::post_input_event_signal<wlr_pointer_motion_event> *ev) {
            (void)ev;
            auto gpos = wf::get_core().get_cursor_position();
            for (auto &n : active_nodes)
            {
                if (!n || !n->view || !n->view->is_mapped() || n->is_fullscreen() || n->is_closing)
                    continue;
                auto bbox = n->get_bounding_box();
                wf::pointf_t local = n->global_to_decor_local(gpos);
                DecorButtonHover nh = DecorButtonHover::NONE;
                if (local.x >= 0 && local.x <= bbox.width && local.y >= 0 && local.y <= bbox.height)
                    nh = n->hit_test_button(local);
                if (nh != n->hover)
                {
                    n->hover = nh;
                    n->mark_dirty();
                }
            }
            uint32_t edges = 0;
            auto target = find_resize_target_at(gpos, edges);

            if (target && edges != 0)
            {
                global_hover_cursor = BlurredDecorNode::cursor_name_for_edges(edges);
                wf::get_core().set_cursor(global_hover_cursor);
                if (!cursor_idle_source)
                {
                    cursor_idle_source = wl_event_loop_add_idle(
                        wf::get_core().ev_loop, apply_cursor_idle_cb, this);
                }
            }
            else
            {
                if (global_hover_cursor != "default")
                {
                    global_hover_cursor = "default";
                    if (cursor_idle_source)
                    {
                        wl_event_source_remove(cursor_idle_source);
                        cursor_idle_source = nullptr;
                    }
                    wf::get_core().set_cursor(app_launching_cursor ? "progress" : "default");
                }
                else if (app_launching_cursor)
                {
                    wf::get_core().set_cursor("progress");
                    if (!cursor_idle_source)
                    {
                        cursor_idle_source = wl_event_loop_add_idle(
                            wf::get_core().ev_loop, apply_cursor_idle_cb, this);
                    }
                }
            }
        };

    PointerButtonConn on_pointer_button_global =
        [this](wf::input_event_signal<wlr_pointer_button_event> *ev) {
            if (!ev || !ev->event ||
                ev->event->state != WL_POINTER_BUTTON_STATE_PRESSED ||
                ev->event->button != BTN_LEFT)
                return;

            auto gpos = wf::get_core().get_cursor_position();
            for (auto &n : active_nodes)
            {
                if (n)
                    n->ensure_front();
            }

            auto hit = wf::get_core().scene()->find_node_at(gpos);
            BlurredDecorNodePtr n = nullptr;
            wf::pointf_t cur{0.0, 0.0};

            if (hit)
            {
                if (const auto *decor_raw = dynamic_cast<const BlurredDecorNode *>(hit->node.get()))
                {
                    auto it = std::find_if(active_nodes.begin(), active_nodes.end(),
                        [decor_raw](const BlurredDecorNodePtr &cand) {
                            return cand && cand.get() == decor_raw && cand->view && cand->view->is_mapped() && !cand->is_closing;
                        });
                    if (it != active_nodes.end())
                    {
                        n = *it;
                        cur = hit->local_coords;
                    }
                }
                else
                {
                    n = find_topmost_decor_at(gpos);
                    if (n && n->view)
                    {
                        auto sroot = n->view->get_surface_root_node();
                        auto bbox = n->get_bounding_box();
                        if (sroot)
                        {
                            wf::pointf_t slocal = sroot->to_local(gpos);
                            cur = {slocal.x - bbox.x, slocal.y - bbox.y};
                        }
                    }
                }
            }

            if (n && n->view && n->view->is_mapped() && !n->is_closing)
            {
                if (n->last_handled_press_time == ev->event->time_msec)
                    return;

                auto btn = n->hit_test_button(cur);
                if (btn == DecorButtonHover::CLOSE) {
                    n->last_handled_press_time = ev->event->time_msec;
                    n->view->close();
                    return;
                }
                if (btn == DecorButtonHover::MAXIMIZE) {
                    n->last_handled_press_time = ev->event->time_msec;
                    if (n->view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
                        wf::get_core().default_wm->tile_request(n->view, 0);
                    else
                        wf::get_core().default_wm->tile_request(n->view, wf::TILED_EDGES_ALL);
                    return;
                }
                if (btn == DecorButtonHover::MINIMIZE) {
                    n->last_handled_press_time = ev->event->time_msec;
                    wf::get_core().default_wm->minimize_request(n->view, true);
                    return;
                }

                uint32_t edges = n->detect_resize_edges(cur);
                if (edges != 0) {
                    n->last_handled_press_time = ev->event->time_msec;
                    wf::get_core().default_wm->resize_request(n->view, edges);
                    return;
                }

                double sp = (double)n->current_shadow_pad();
                auto bbox = n->get_bounding_box();
                double fw = bbox.width - sp * 2.0;
                double lx = cur.x - sp;
                double ly = cur.y - sp;
                if (lx >= 0.0 && lx <= fw && ly >= 0.0 && ly <= (double)(int)n->opt_title_h) {
                    n->last_handled_press_time = ev->event->time_msec;
                    wf::get_core().default_wm->focus_raise_view(n->view);
                    if (ev->event->time_msec - n->last_click_time < 300) {
                        if (n->view->pending_tiled_edges() == wf::TILED_EDGES_ALL)
                            wf::get_core().default_wm->tile_request(n->view, 0);
                        else
                            wf::get_core().default_wm->tile_request(n->view, wf::TILED_EDGES_ALL);
                    } else {
                        wf::get_core().default_wm->move_request(n->view);
                    }
                    n->last_click_time = ev->event->time_msec;
                    return;
                }
            }

            uint32_t edges = 0;
            auto target = find_resize_target_at(gpos, edges);
            if (target && target->view && edges != 0 && target->last_handled_press_time != ev->event->time_msec)
            {
                target->last_handled_press_time = ev->event->time_msec;
                wf::get_core().default_wm->resize_request(target->view, edges);
            }
        };

    static int on_inotify_event(int fd, uint32_t mask, void *data)
    {
        (void)mask;
        auto *self = static_cast<BlurredDecorPlugin *>(data);
        char buf[4096];
        while (read(fd, buf, sizeof(buf)) > 0)
        {
        }

        std::string launch_flag = get_blurred_theme_dir() + "/launching";
        if (g_file_test(launch_flag.c_str(), G_FILE_TEST_EXISTS))
        {
            unlink(launch_flag.c_str());
            self->trigger_launch_cursor();
        }
        g_theme = load_blurred_decor_theme();
        for (auto &n : self->active_nodes)
        {
            if (n)
                n->mark_dirty();
        }
        return 0;
    }

  public:
    void init() override
    {
        g_theme = load_blurred_decor_theme();

        std::string theme_dir = get_blurred_theme_dir();
        g_mkdir_with_parents(theme_dir.c_str(), 0755);

        inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (inotify_fd >= 0)
        {
            watch_wd = inotify_add_watch(inotify_fd, theme_dir.c_str(),
                                     IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
            inotify_source = wl_event_loop_add_fd(wf::get_core().ev_loop,
                                              inotify_fd,
                                              WL_EVENT_READABLE,
                                              on_inotify_event,
                                              this);
        }

        wf::get_core().connect(&on_view_mapped);
        wf::get_core().connect(&on_decor_changed);
        wf::get_core().connect(&on_view_pre_unmap);
        wf::get_core().connect(&on_view_unmap);
        wf::get_core().connect(&on_view_geom);
        wf::get_core().connect(&on_view_fullscreen);
        wf::get_core().connect(&on_view_set_output);
        wf::get_core().connect(&on_pointer_motion_global);
        wf::get_core().connect(&on_pointer_button_global);

        for (auto &v : wf::get_core().get_all_views())
        {
            if (auto tl = wf::toplevel_cast(v))
                attach_if_needed(tl);
        }
    }

    void fini() override
    {
        if (launch_cursor_timer)
        {
            wl_event_source_remove(launch_cursor_timer);
            launch_cursor_timer = nullptr;
        }
        if (cursor_idle_source)
        {
            wl_event_source_remove(cursor_idle_source);
            cursor_idle_source = nullptr;
        }
        if (inotify_source)
        {
            wl_event_source_remove(inotify_source);
            inotify_source = nullptr;
        }
        if (inotify_fd >= 0)
        {
            if (watch_wd >= 0)
                inotify_rm_watch(inotify_fd, watch_wd);
            close(inotify_fd);
            inotify_fd = -1;
        }
        for (auto &n : active_nodes)
        {
            if (n)
            {
                n->clear_margins();
                wf::scene::remove_child(n);
                n->view = nullptr;
            }
        }
        active_nodes.clear();
    }
};

DECLARE_WAYFIRE_PLUGIN(BlurredDecorPlugin);
