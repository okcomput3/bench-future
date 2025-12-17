/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2023 Scott Moreau
 * Enhanced futuristic version
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <math.h>
#include <deque>
#include <numeric>
#include <wayfire/plugin.hpp>
#include <wayfire/output.hpp>
#include <wayfire/workarea.hpp>
#include <wayfire/render-manager.hpp>
#include <wayfire/per-output-plugin.hpp>
#include <wayfire/plugins/common/cairo-util.hpp>
#include <wayfire/signal-definitions.hpp>
#include <wayfire/util.hpp>

extern "C"
{
#include <wlr/types/wlr_output.h>
}

#define WIDGET_PADDING 15
#define ANIMATION_SPEED 0.15

class wayfire_bench_screen : public wf::per_output_plugin_instance_t
{
    cairo_t *cr = nullptr;
    double text_y;
    double max_fps = 0;
    double widget_xc;
    uint32_t last_time = wf::get_current_time();
    double widget_radius;
    wf::wl_timer<false> timer;
    wf::owned_texture_t bench_tex;
    wf::geometry_t cairo_geometry;
    cairo_surface_t *cairo_surface;
    cairo_text_extents_t text_extents;
    std::deque<int> last_frame_times;
    
    // Animation and visual enhancement variables
    double current_fps_smooth = 0.0;
    double target_fps_angle = 0.0;
    double current_fps_angle = 0.0;
    double glow_pulse = 0.0;
    uint32_t frame_count = 0;
    
    wf::option_wrapper_t<std::string> position{"bench/position"};
    wf::option_wrapper_t<int> average_frames{"bench/average_frames"};

  public:
    void init() override
    {
        output->render->add_effect(&damage_hook, wf::OUTPUT_EFFECT_DAMAGE);
        output->render->add_effect(&overlay_hook, wf::OUTPUT_EFFECT_OVERLAY);

        output->connect(&workarea_changed);
        position.set_callback(position_changed);
        update_texture_position();

        reset_timeout();
    }

    void compute_timing()
    {
        uint32_t current_time = wf::get_current_time();
        uint32_t elapsed = current_time - last_time;
        last_time = current_time;
        
        while ((int)last_frame_times.size() >= average_frames)
        {
            last_frame_times.pop_front();
        }

        last_frame_times.push_back(elapsed);

        reset_timeout();

        render_bench();
    }

    void reset_timeout()
    {
        timer.disconnect();
        timer.set_timeout(1000, [=] ()
        {
            output->render->damage(cairo_geometry);
        });
    }

    wf::config::option_base_t::updated_callback_t position_changed = [=] ()
    {
        update_texture_position();
    };

    void cairo_recreate()
    {
        auto og = output->get_relative_geometry();
        auto font_size = og.height * 0.08; // Increased from 0.05 for better visibility

        if (!cr)
        {
            /* Setup dummy context to get initial font size */
            cairo_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
            cr = cairo_create(cairo_surface);
        }

        cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL,
            CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, font_size);

        cairo_text_extents(cr, "1000.0", &text_extents);

        widget_xc = text_extents.width / 2 + text_extents.x_bearing + WIDGET_PADDING;
        text_y    = text_extents.height + WIDGET_PADDING;
        widget_radius = og.height * 0.055; // Slightly larger gauge

        cairo_geometry.width  = text_extents.width + WIDGET_PADDING * 3;
        cairo_geometry.height = text_extents.height + widget_radius +
            (widget_radius * sin(M_PI / 8)) + WIDGET_PADDING * 3;

        /* Recreate surface based on font size */
        cairo_destroy(cr);
        cairo_surface_destroy(cairo_surface);

        cairo_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
            cairo_geometry.width, cairo_geometry.height);
        cr = cairo_create(cairo_surface);

        cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL,
            CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, font_size);
    }

    void update_texture_position()
    {
        auto workarea = output->workarea->get_workarea();

        cairo_recreate();

        if ((std::string)position == "top_left")
        {
            cairo_geometry.x = workarea.x;
            cairo_geometry.y = workarea.y;
        } else if ((std::string)position == "top_center")
        {
            cairo_geometry.x = workarea.x +
                (workarea.width / 2 - cairo_geometry.width / 2);
            cairo_geometry.y = workarea.y;
        } else if ((std::string)position == "top_right")
        {
            cairo_geometry.x = workarea.x + (workarea.width - cairo_geometry.width);
            cairo_geometry.y = workarea.y;
        } else if ((std::string)position == "center_left")
        {
            cairo_geometry.x = workarea.x;
            cairo_geometry.y = workarea.y +
                (workarea.height / 2 - cairo_geometry.height / 2);
        } else if ((std::string)position == "center")
        {
            cairo_geometry.x = workarea.x +
                (workarea.width / 2 - cairo_geometry.width / 2);
            cairo_geometry.y = workarea.y +
                (workarea.height / 2 - cairo_geometry.height / 2);
        } else if ((std::string)position == "center_right")
        {
            cairo_geometry.x = workarea.x + (workarea.width - cairo_geometry.width);
            cairo_geometry.y = workarea.y +
                (workarea.height / 2 - cairo_geometry.height / 2);
        } else if ((std::string)position == "bottom_left")
        {
            cairo_geometry.x = workarea.x;
            cairo_geometry.y = workarea.y +
                (workarea.height - cairo_geometry.height);
        } else if ((std::string)position == "bottom_center")
        {
            cairo_geometry.x = workarea.x +
                (workarea.width / 2 - cairo_geometry.width / 2);
            cairo_geometry.y = workarea.y +
                (workarea.height - cairo_geometry.height);
        } else if ((std::string)position == "bottom_right")
        {
            cairo_geometry.x = workarea.x + (workarea.width - cairo_geometry.width);
            cairo_geometry.y = workarea.y +
                (workarea.height - cairo_geometry.height);
        } else
        {
            cairo_geometry.x = workarea.x;
            cairo_geometry.y = workarea.y;
        }

        output->render->damage_whole();
    }

    wf::signal::connection_t<wf::workarea_changed_signal> workarea_changed{[this] (wf::workarea_changed_signal
                                                                                   *ev)
        {
            update_texture_position();
        }
    };

    void cairo_clear(cairo_t *cr)
    {
        cairo_set_source_rgba(cr, 0, 0, 0, 0);
        cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
        cairo_paint(cr);
    }

    void draw_glow(cairo_t *cr, double x, double y, double radius, 
                   double r, double g, double b, double intensity)
    {
        cairo_pattern_t *glow = cairo_pattern_create_radial(x, y, radius * 0.7,
                                                             x, y, radius * 1.3);
        cairo_pattern_add_color_stop_rgba(glow, 0, r, g, b, intensity * 0.6);
        cairo_pattern_add_color_stop_rgba(glow, 0.5, r, g, b, intensity * 0.3);
        cairo_pattern_add_color_stop_rgba(glow, 1, r, g, b, 0);
        cairo_set_source(cr, glow);
        cairo_arc(cr, x, y, radius * 1.3, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(glow);
    }

    void render_bench()
    {
        double xc     = widget_xc;
        double yc     = widget_radius + WIDGET_PADDING;
        double radius = widget_radius;
        double min_angle    = M_PI / 8;
        double max_angle    = M_PI - M_PI / 8;
        double target_angle = 2 * M_PI - M_PI / 8;
        double fps_angle;
        char fps_buf[128];
        char max_fps_buf[32];

        double average = std::accumulate(
            last_frame_times.begin(), last_frame_times.end(), 0.0);
        average /= last_frame_times.size();

        double current_fps = 1000 / average;

        // Smooth FPS transitions
        current_fps_smooth += (current_fps - current_fps_smooth) * ANIMATION_SPEED;

        if (current_fps > max_fps)
        {
            max_fps = current_fps;
        }

        sprintf(fps_buf, "%.1f", current_fps_smooth);
        sprintf(max_fps_buf, "%.0f", max_fps);

        if (output->handle->current_mode)
        {
            target_fps_angle = max_angle + (current_fps_smooth /
                (output->handle->current_mode->refresh / 1000.0f)) *
                (target_angle - max_angle);
        } else
        {
            target_fps_angle = max_angle + (current_fps_smooth / max_fps) *
                (target_angle - max_angle);
        }

        // Smooth angle animation
        current_fps_angle += (target_fps_angle - current_fps_angle) * ANIMATION_SPEED;

        // Pulsing glow effect
        frame_count++;
        glow_pulse = (sin(frame_count * 0.1) + 1.0) * 0.5;

        cairo_clear(cr);

        // Performance-based color calculation
        double max_refresh = output->handle->current_mode ? 
            (output->handle->current_mode->refresh / 1000.0f) : max_fps;
        double perf_ratio = current_fps_smooth / max_refresh;
        
        // Color transitions: red (low) -> yellow (med) -> cyan (high) -> blue (max)
        double color_r, color_g, color_b;
        if (perf_ratio < 0.5)
        {
            // Red to Yellow
            color_r = 1.0;
            color_g = perf_ratio * 2.0;
            color_b = 0.0;
        } else if (perf_ratio < 0.8)
        {
            // Yellow to Cyan
            double t = (perf_ratio - 0.5) / 0.3;
            color_r = 1.0 - t;
            color_g = 1.0;
            color_b = t;
        } else
        {
            // Cyan to Blue
            double t = (perf_ratio - 0.8) / 0.2;
            color_r = 0.0;
            color_g = 1.0 - (t * 0.5);
            color_b = 1.0;
        }

        // Outer glow effect
        draw_glow(cr, xc, yc, radius, color_r, color_g, color_b, 
                  0.4 + glow_pulse * 0.2);

        // Dark background with glass effect
        cairo_pattern_t *bg_gradient = cairo_pattern_create_radial(
            xc, yc - radius * 0.3, radius * 0.1,
            xc, yc, radius);
        cairo_pattern_add_color_stop_rgba(bg_gradient, 0, 0.15, 0.15, 0.18, 0.95);
        cairo_pattern_add_color_stop_rgba(bg_gradient, 1, 0.08, 0.08, 0.1, 0.95);
        cairo_set_source(cr, bg_gradient);
        cairo_arc_negative(cr, xc, yc, radius, min_angle, max_angle);
        cairo_arc(cr, xc, yc, radius * 0.2, max_angle, min_angle);
        cairo_fill(cr);
        cairo_pattern_destroy(bg_gradient);

        // Outer ring with metallic effect
        cairo_set_line_width(cr, 3.0);
        cairo_pattern_t *ring_gradient = cairo_pattern_create_linear(
            xc, yc - radius, xc, yc + radius);
        cairo_pattern_add_color_stop_rgba(ring_gradient, 0, 0.4, 0.4, 0.5, 0.9);
        cairo_pattern_add_color_stop_rgba(ring_gradient, 0.5, 0.6, 0.6, 0.7, 1.0);
        cairo_pattern_add_color_stop_rgba(ring_gradient, 1, 0.3, 0.3, 0.4, 0.9);
        cairo_set_source(cr, ring_gradient);
        cairo_arc_negative(cr, xc, yc, radius, min_angle, max_angle);
        cairo_stroke(cr);
        cairo_pattern_destroy(ring_gradient);

        // Inner progress track with gradient
        cairo_set_line_width(cr, radius * 0.15);
        cairo_pattern_t *track_gradient = cairo_pattern_create_linear(
            xc, yc - radius * 0.8, xc, yc + radius * 0.8);
        cairo_pattern_add_color_stop_rgba(track_gradient, 0, 0.2, 0.2, 0.25, 0.5);
        cairo_pattern_add_color_stop_rgba(track_gradient, 1, 0.1, 0.1, 0.15, 0.5);
        cairo_set_source(cr, track_gradient);
        cairo_arc_negative(cr, xc, yc, radius * 0.85, min_angle, max_angle);
        cairo_stroke(cr);
        cairo_pattern_destroy(track_gradient);

        // FPS indicator arc with gradient and glow
        cairo_set_line_width(cr, radius * 0.15);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        
        cairo_pattern_t *fps_gradient = cairo_pattern_create_linear(
            xc + radius * cos(max_angle), yc + radius * sin(max_angle),
            xc + radius * cos(current_fps_angle), yc + radius * sin(current_fps_angle));
        cairo_pattern_add_color_stop_rgba(fps_gradient, 0, 
            color_r * 0.7, color_g * 0.7, color_b * 0.7, 0.9);
        cairo_pattern_add_color_stop_rgba(fps_gradient, 1, 
            color_r, color_g, color_b, 1.0);
        cairo_set_source(cr, fps_gradient);
        cairo_arc_negative(cr, xc, yc, radius * 0.85, current_fps_angle, max_angle);
        cairo_stroke(cr);
        cairo_pattern_destroy(fps_gradient);

        // Add glow to the arc
        cairo_set_line_width(cr, radius * 0.2);
        cairo_set_source_rgba(cr, color_r, color_g, color_b, 0.3 + glow_pulse * 0.15);
        cairo_arc_negative(cr, xc, yc, radius * 0.85, current_fps_angle, max_angle);
        cairo_stroke(cr);

        // Center circle with gradient
        cairo_pattern_t *center_gradient = cairo_pattern_create_radial(
            xc, yc - radius * 0.1, radius * 0.05,
            xc, yc, radius * 0.25);
        cairo_pattern_add_color_stop_rgba(center_gradient, 0, 0.2, 0.2, 0.25, 1.0);
        cairo_pattern_add_color_stop_rgba(center_gradient, 1, 0.1, 0.1, 0.12, 1.0);
        cairo_set_source(cr, center_gradient);
        cairo_arc(cr, xc, yc, radius * 0.25, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(center_gradient);

        // Get proper font size for FPS text
        auto og = output->get_relative_geometry();
        auto font_size = og.height * 0.08;
        cairo_set_font_size(cr, font_size);

        // FPS text with strong glow background
        cairo_text_extents(cr, fps_buf, &text_extents);
        double text_x = xc - (text_extents.width / 2 + text_extents.x_bearing);
        double text_y_pos = text_y + yc;
        
        // Outer glow layers
        cairo_set_source_rgba(cr, color_r, color_g, color_b, 0.7);
        for (int i = 0; i < 4; i++)
        {
            cairo_move_to(cr, text_x, text_y_pos);
            cairo_show_text(cr, fps_buf);
        }
        
        // Strong bright glow
        cairo_set_source_rgba(cr, color_r * 1.2, color_g * 1.2, color_b * 1.2, 0.9);
        for (int i = 0; i < 2; i++)
        {
            cairo_move_to(cr, text_x, text_y_pos);
            cairo_show_text(cr, fps_buf);
        }

        // Main FPS text - bright white with color tint
        cairo_set_source_rgba(cr, 
            0.9 + color_r * 0.1, 
            0.9 + color_g * 0.1, 
            0.9 + color_b * 0.1, 
            1.0);
        cairo_move_to(cr, text_x, text_y_pos);
        cairo_show_text(cr, fps_buf);

          cairo_stroke(cr);
        bench_tex = wf::owned_texture_t{cairo_surface};
    }

    wf::effect_hook_t damage_hook = [=] ()
    {
        if (!output->render->get_scheduled_damage().empty())
        {
            compute_timing();
        }

        output->render->damage(cairo_geometry, false);
    };

    wf::effect_hook_t overlay_hook = [=] ()
    {
        auto pass = output->render->get_current_pass();
        auto fb   = output->render->get_target_framebuffer();
        pass->add_texture(bench_tex.get_texture(), fb, cairo_geometry, cairo_geometry);
    };

    void fini() override
    {
        timer.disconnect();
        output->render->rem_effect(&damage_hook);
        output->render->rem_effect(&overlay_hook);
        cairo_surface_destroy(cairo_surface);
        cairo_destroy(cr);
        output->render->damage(cairo_geometry);
    }
};

DECLARE_WAYFIRE_PLUGIN(wf::per_output_plugin_t<wayfire_bench_screen>);
