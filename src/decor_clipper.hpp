#pragma once

#include <wayfire/view-transform.hpp>
#include <wayfire/scene-render.hpp>
#include <wayfire/opengl.hpp>
#include <wayfire/core.hpp>
#include <algorithm>
#include <cmath>
#include "decor_theme.hpp"

class BlurredBottomClipTransformer : public wf::scene::view_2d_transformer_t
{
  public:
    const BlurredDecorTheme *theme_ptr = nullptr;
    int border_px = 3;
    int title_px = 40;

    BlurredBottomClipTransformer(wayfire_view v, const BlurredDecorTheme *t, int b, int th)
        : view_2d_transformer_t(v), theme_ptr(t), border_px(b), title_px(th)
    {}

    void gen_render_instances(std::vector<wf::scene::render_instance_uptr> &instances,
                              wf::scene::damage_callback push_damage,
                              wf::output_t *shown_on) override;
};

class BlurredBottomClipRenderInstance : public wf::scene::render_instance_t
{
    BlurredBottomClipTransformer *self;
    std::vector<wf::scene::render_instance_uptr> children;
    wf::scene::damage_callback push_damage;

  public:
    BlurredBottomClipRenderInstance(BlurredBottomClipTransformer *s,
                                    wf::scene::damage_callback pd,
                                    wf::output_t *shown_on)
        : self(s), push_damage(pd)
    {
        for (auto &ch : self->get_children())
        {
            ch->gen_render_instances(children, pd, shown_on);
        }
    }

    void schedule_instructions(std::vector<wf::scene::render_instruction_t> &instructions,
                               const wf::render_target_t &target,
                               wf::regionf_t &damage) override
    {
        for (auto &ch : children)
        {
            ch->schedule_instructions(instructions, target, damage);
        }
        instructions.push_back(wf::scene::render_instruction_t{
            .instance = this,
            .target = target,
            .damage = damage,
        });
    }

    void render(const wf::scene::render_instruction_t &data) override
    {
        auto v = self->view.lock();
        if (!v || !self->theme_ptr)
            return;
        auto bbox = self->get_bounding_box();
        if (bbox.width <= 0 || bbox.height <= 0)
            return;

        double rx = std::max(0.0, self->theme_ptr->rx - self->border_px);
        double ry = std::max(0.0, self->theme_ptr->ry - self->border_px);
        if (rx <= 1.0 || ry <= 1.0)
            return;

        /* Erase bottom-left and bottom-right corner spandrels outside the superellipse curve */
        static OpenGL::program_t prog;
        static bool init_done = false;
        data.pass->custom_gles_subpass([&]() {
            if (!init_done)
            {
                const char *vs =
                    "#version 100\n"
                    "attribute vec2 position;\n"
                    "varying vec2 v_uv;\n"
                    "uniform mat4 MVP;\n"
                    "attribute vec2 uv_in; void main() { gl_Position = MVP * vec4(position, 0.0, 1.0); v_uv = uv_in; }\n";
                const char *fs =
                    "#version 100\n"
                    "precision mediump float;\n"
                    "varying vec2 v_uv;\n"
                    "uniform vec2 u_size;\n"
                    "uniform vec2 u_rad;\n"
                    "uniform float u_exp;\n"
                    "void main() {\n"
                    "  vec2 p = v_uv * u_size;\n"
                    "  if (p.y < u_size.y - u_rad.y) discard;\n"
                    "  float dx = 0.0;\n"
                    "  if (p.x < u_rad.x) dx = (u_rad.x - p.x) / u_rad.x;\n"
                    "  else if (p.x > u_size.x - u_rad.x) dx = (p.x - (u_size.x - u_rad.x)) / u_rad.x;\n"
                    "  else discard;\n"
                    "  float dy = (p.y - (u_size.y - u_rad.y)) / u_rad.y;\n"
                    "  float d = pow(abs(dx), u_exp) + pow(abs(dy), u_exp);\n"
                    "  if (d <= 1.0) discard;\n"
                    "  gl_FragColor = vec4(0.0, 0.0, 0.0, 0.0);\n"
                    "}\n";
                prog.compile(vs, fs);
                init_done = true;
            }
            glEnable(GL_BLEND);
            glBlendFunc(GL_ZERO, GL_ZERO);
            prog.use(wf::TEXTURE_TYPE_RGBA);
            float verts[8] = {
                (float)bbox.x, (float)bbox.y,
                (float)(bbox.x + bbox.width), (float)bbox.y,
                (float)(bbox.x + bbox.width), (float)(bbox.y + bbox.height),
                (float)bbox.x, (float)(bbox.y + bbox.height)
            };
            float uvs[8] = {0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f};
            prog.attrib_pointer("position", 2, 0, verts);
            prog.attrib_pointer("uv_in", 2, 0, uvs);
            prog.uniformMatrix4f("MVP", wf::gles::render_target_orthographic_projection(data.target));
            prog.uniform2f("u_size", (float)bbox.width, (float)bbox.height);
            prog.uniform2f("u_rad", (float)rx, (float)ry);
            prog.uniform1f("u_exp", (float)self->theme_ptr->exponent_n);
            GL_CALL(glDrawArrays(GL_TRIANGLE_FAN, 0, 4));
            prog.deactivate();
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        });
    }

    void presentation_feedback(wf::output_t *output) override
    {
        for (auto &ch : children)
        {
            ch->presentation_feedback(output);
        }
    }
};

inline void BlurredBottomClipTransformer::gen_render_instances(
    std::vector<wf::scene::render_instance_uptr> &instances,
    wf::scene::damage_callback push_damage,
    wf::output_t *shown_on)
{
    instances.push_back(std::make_unique<BlurredBottomClipRenderInstance>(this, push_damage, shown_on));
}
