#include "logical_texture_test.h"

#include "graphics/rhi/pipeline/pipeline_manager.h"
#include "utils/ray_visual_config.h"

using namespace ray;
using namespace ray::logical;
using namespace ray::graphics;


namespace {

// Generates a simple 64x64 RGBA checkerboard with 8-pixel cells cycling through 8 colors.
texture_pipeline::texture_rgba generate_checkerboard(glm::u32 width, glm::u32 height) {
        constexpr glm::u32 cell_size = 8;

        constexpr glm::u8 palette[8][4] = {
                { 255,   0,   0, 255 }, // red
                {   0, 255,   0, 255 }, // green
                {   0,   0, 255, 255 }, // blue
                { 255, 255,   0, 255 }, // yellow
                { 255,   0, 255, 255 }, // magenta
                {   0, 255, 255, 255 }, // cyan
                { 255, 165,   0, 255 }, // orange
                { 128,   0, 128, 255 }, // purple
        };

        texture_pipeline::texture_rgba out;
        out.width = width;
        out.height = height;
        out.pixels_rgba.resize(static_cast<size_t>(width) * height * 4u);

        for (glm::u32 y = 0; y < height; ++y) {
                for (glm::u32 x = 0; x < width; ++x) {
                        const glm::u32 color_idx = ((x / cell_size) + (y / cell_size)) % 8u;
                        const size_t px = (static_cast<size_t>(y) * width + x) * 4u;
                        out.pixels_rgba[px + 0] = palette[color_idx][0];
                        out.pixels_rgba[px + 1] = palette[color_idx][1];
                        out.pixels_rgba[px + 2] = palette[color_idx][2];
                        out.pixels_rgba[px + 3] = palette[color_idx][3];
                }
        }

        return out;
}

} // namespace


ray_error logical_texture_test::init(window& /*win*/, pipeline_manager& pipe) {
        constexpr glm::u32 img_w = 64;
        constexpr glm::u32 img_h = 64;

        // Create without auto_construct so we can upload texture data first.
        tex_pipeline_handle = pipe.create_pipeline<texture_pipeline>(ray_pipeline_order::world_obj, false);

        // No RTTI: safe because we know the concrete type we just constructed.
        auto tex_ptr = std::static_pointer_cast<texture_pipeline>(tex_pipeline_handle.obj_ptr.lock());
        if (!tex_ptr) {
                return "logical_texture_test: failed to get texture_pipeline";
        }

        tex_ptr->set_texture_data(generate_checkerboard(img_w, img_h));
        tex_ptr->construct_pipeline();

        tex_draw_obj = tex_pipeline_handle.create_draw_obj();
        if (!tex_draw_obj.is_valid()) {
                return "logical_texture_test: failed to create draw object";
        }

        if (auto* data = tex_draw_obj.access_draw_obj_data()) {
                data->space_basis = e_space_type::world;
                data->transform = {0.f, 0.f, (float)img_w, (float)img_h};
                data->z_order = ray_pipeline_order::world_obj;
        }

        return {};
}


void logical_texture_test::destroy(window& /*win*/, pipeline_manager& pipe) {
        if (tex_draw_obj.is_valid()) {
                tex_pipeline_handle.destroy_draw_obj(tex_draw_obj.obj_index);
        }
        if (tex_pipeline_handle.is_valid()) {
                pipe.destroy_pipeline(tex_pipeline_handle);
        }
}


pipeline_handle<object_2d_pipeline<>> logical_texture_test::get_pipeline() {
        return tex_pipeline_handle;
}
