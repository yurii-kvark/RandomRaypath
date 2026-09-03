#include "rainbow_rect_pipeline.h"

#if RAY_GRAPHICS_ENABLE

std::filesystem::path ray::graphics::rainbow_rect_pipeline::get_fragment_shader_path() const{
        return "rainbow.frag.spv";
}

#endif