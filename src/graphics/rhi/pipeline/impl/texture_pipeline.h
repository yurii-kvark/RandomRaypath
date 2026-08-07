#pragma once
#include "../object_2d_pipeline.h"

#include <vector>


namespace ray::graphics {

#if RAY_GRAPHICS_ENABLE

struct texture_pipeline_data_model {
        static constexpr char pipeline_name[] = "texture";

        struct pipeline : object_2d_pipeline_data_model::pipeline {
        };

        struct draw_obj : object_2d_pipeline_data_model::draw_obj {
                glm::vec4 uv_rect = {0.f, 0.f, 1.f, 1.f}; // u0, v0, u1, v1
        };

        using pipe2d_frame_ubo = object_2d_pipeline_data_model::pipe2d_frame_ubo;

        // std430, 64 bytes, 16-byte aligned
        struct alignas(16) pipe2d_draw_obj_ssbo {
                glm::vec4 transform_ndc = {}; // x_ndc, y_ndc, w_ndc, h_ndc
                glm::vec4 uv_rect = {0.f, 0.f, 1.f, 1.f}; // u0, v0, u1, v1
                glm::vec4 color = {};
                glm::u32 space_basis = 0;
                glm::u32 _pad0 = 0;
                glm::u32 _pad1 = 0;
                glm::u32 _pad2 = 0;
        };
};


class texture_pipeline final : public object_2d_pipeline<texture_pipeline_data_model> {
public:
        using object_2d_pipeline::object_2d_pipeline;

        struct texture_rgba {
                glm::u32 width = 0;
                glm::u32 height = 0;
                std::vector<glm::u8> pixels_rgba;
        };

        void set_texture_data(texture_rgba in_texture);

        virtual void update_render_obj(const typename texture_pipeline_data_model::draw_obj& inout_draw_data, typename texture_pipeline_data_model::pipe2d_draw_obj_ssbo& inout_ssbo_obj) override;

protected:
        virtual std::filesystem::path get_vertex_shader_path() const override;
        virtual std::filesystem::path get_fragment_shader_path() const override;

        virtual void create_graphical_buffers(VkDevice device) override;
        virtual void destroy_graphical_buffers(VkDevice device) override;

        virtual std::vector<VkDescriptorSetLayoutBinding> gen_vk_layout_bindings() override;
        virtual std::vector<VkDescriptorPoolSize> gen_vk_pool_sizes(glm::u32 frame_amount) override;
        virtual std::vector<VkWriteDescriptorSet> gen_vk_descriptor_sets(
                const VkDescriptorSet& in_descriptor_set, glm::u32 frame_index,
                std::list<VkDescriptorBufferInfo>& buf_info_lifetime, std::list<VkDescriptorImageInfo>& img_info_lifetime) override;

private:
        void create_texture(VkDevice device);
        void destroy_texture(VkDevice device);

        texture_rgba tex_data;
        VkImage tex_image = VK_NULL_HANDLE;
        VkDeviceMemory tex_memory = VK_NULL_HANDLE;
        VkImageView tex_view = VK_NULL_HANDLE;
        VkSampler tex_sampler = VK_NULL_HANDLE;
};

#endif
};
