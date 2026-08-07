#pragma once
#include "graphics/rhi/pipeline/object_2d_pipeline.h"
#include "graphics/rhi/pipeline/impl/texture_pipeline.h"
#include "utils/ray_error.h"

namespace ray::graphics {
class window;
class pipeline_manager;
};

namespace ray::logical {

using namespace graphics;

class logical_texture_test {
public:
        ray_error init(graphics::window& win, graphics::pipeline_manager& pipe);
        void destroy(graphics::window& win, graphics::pipeline_manager& pipe);

        graphics::pipeline_handle<graphics::object_2d_pipeline<>> get_pipeline();

private:
        graphics::pipeline_handle<graphics::texture_pipeline> tex_pipeline_handle;
        graphics::draw_obj_handle<graphics::texture_pipeline> tex_draw_obj;
};

};
