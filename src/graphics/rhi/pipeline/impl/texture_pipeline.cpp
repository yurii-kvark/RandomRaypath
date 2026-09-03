#include "texture_pipeline.h"
#include "utils/ray_log.h"

#include <cstring>
#include <cstdint>

#if RAY_GRAPHICS_ENABLE

using namespace ray::graphics;
using namespace ray;


void texture_pipeline::set_texture_data(texture_rgba in_texture) {
        tex_data = std::move(in_texture);
}


void texture_pipeline::update_render_obj(const typename texture_pipeline_data_model::draw_obj& inout_draw_data, typename texture_pipeline_data_model::pipe2d_draw_obj_ssbo& inout_ssbo_obj) {
        inout_ssbo_obj.uv_rect = inout_draw_data.uv_rect;

        object_2d_pipeline::update_render_obj(inout_draw_data, inout_ssbo_obj);
}


std::filesystem::path texture_pipeline::get_vertex_shader_path() const {
        return "texture.vert.spv";
}


std::filesystem::path texture_pipeline::get_fragment_shader_path() const {
        return "texture.frag.spv";
}


void texture_pipeline::create_graphical_buffers(VkDevice device) {
        object_2d_pipeline::create_graphical_buffers(device);
        create_texture(device);
}


void texture_pipeline::destroy_graphical_buffers(VkDevice device) {
        destroy_texture(device);
        object_2d_pipeline::destroy_graphical_buffers(device);
}


void texture_pipeline::create_texture(VkDevice device) {
        if (tex_data.pixels_rgba.empty()) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture: no texture pixel data provided, call set_texture_data before construct_pipeline.");
                return;
        }

        const VkImageCreateInfo image_info {
                .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                .imageType = VK_IMAGE_TYPE_2D,
                .format = VK_FORMAT_R8G8B8A8_UNORM,
                .extent = { tex_data.width, tex_data.height, 1 },
                .mipLevels = 1,
                .arrayLayers = 1,
                .samples = VK_SAMPLE_COUNT_1_BIT,
                .tiling = VK_IMAGE_TILING_OPTIMAL,
                .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };

        const VkResult create_image_res = vkCreateImage(device, &image_info, nullptr, &tex_image);
        if (create_image_res != VK_SUCCESS) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkCreateImage = {}", (glm::u32)create_image_res);
                return;
        }

        VkMemoryRequirements mem_req {};
        vkGetImageMemoryRequirements(device, tex_image, &mem_req);

        const glm::u32 mem_type = find_memory_type(mem_req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        VkMemoryAllocateInfo alloc_info { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        alloc_info.allocationSize = mem_req.size;
        alloc_info.memoryTypeIndex = mem_type;

        const VkResult allocate_image_res = vkAllocateMemory(device, &alloc_info, nullptr, &tex_memory);
        if (allocate_image_res != VK_SUCCESS) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkAllocateMemory = {}", (glm::u32)allocate_image_res);
                return;
        }

        const VkResult bind_image_res = vkBindImageMemory(device, tex_image, tex_memory, 0);
        if (bind_image_res != VK_SUCCESS) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkBindImageMemory = {}", (glm::u32)bind_image_res);
                return;
        }

        { // Copy to device image via staging buffer.
                VkBuffer staging_buffer = VK_NULL_HANDLE;
                VkDeviceMemory staging_memory = VK_NULL_HANDLE;

                if (!create_buffer(
                        tex_data.pixels_rgba.size(),
                        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        staging_buffer, staging_memory, device)) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed create staging buffer");
                        return;
                }

                void* mapped = nullptr;
                const VkResult map_res = vkMapMemory(device, staging_memory, 0, VK_WHOLE_SIZE, 0, &mapped);
                if (map_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkMapMemory = {}", (glm::u32)map_res);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                std::uint8_t* tex = reinterpret_cast<std::uint8_t*>(mapped);
                std::memcpy(tex, tex_data.pixels_rgba.data(), tex_data.pixels_rgba.size());
                vkUnmapMemory(device, staging_memory);

                const glm::u32 gfx_family = g_app_driver::thread_safe().gfx_family;
                VkQueue gfx_queue = g_app_driver::thread_safe().gfx_queue;

                VkCommandPool transfer_cmd_pool = VK_NULL_HANDLE;
                VkCommandPoolCreateInfo pool_info { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
                pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
                pool_info.queueFamilyIndex = gfx_family;
                const VkResult create_pool_res = vkCreateCommandPool(device, &pool_info, nullptr, &transfer_cmd_pool);
                if (create_pool_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkCreateCommandPool = {}", (glm::u32)create_pool_res);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                VkCommandBuffer transfer_cmd = VK_NULL_HANDLE;
                VkCommandBufferAllocateInfo cmd_alloc_info { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
                cmd_alloc_info.commandPool = transfer_cmd_pool;
                cmd_alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
                cmd_alloc_info.commandBufferCount = 1;
                const VkResult alloc_cmd_res = vkAllocateCommandBuffers(device, &cmd_alloc_info, &transfer_cmd);
                if (alloc_cmd_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkAllocateCommandBuffers = {}", (glm::u32)alloc_cmd_res);
                        vkDestroyCommandPool(device, transfer_cmd_pool, nullptr);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                VkCommandBufferBeginInfo begin_info { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
                begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                const VkResult begin_cmd_res = vkBeginCommandBuffer(transfer_cmd, &begin_info);
                if (begin_cmd_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkBeginCommandBuffer = {}", (glm::u32)begin_cmd_res);
                        vkDestroyCommandPool(device, transfer_cmd_pool, nullptr);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                VkImageMemoryBarrier to_transfer_dst { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
                to_transfer_dst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                to_transfer_dst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                to_transfer_dst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_transfer_dst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_transfer_dst.image = tex_image;
                to_transfer_dst.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                to_transfer_dst.subresourceRange.baseMipLevel = 0;
                to_transfer_dst.subresourceRange.levelCount = 1;
                to_transfer_dst.subresourceRange.baseArrayLayer = 0;
                to_transfer_dst.subresourceRange.layerCount = 1;
                to_transfer_dst.srcAccessMask = 0;
                to_transfer_dst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                vkCmdPipelineBarrier(
                        transfer_cmd,
                        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0,
                        0, nullptr,
                        0, nullptr,
                        1, &to_transfer_dst
                );

                VkBufferImageCopy copy_region {};
                copy_region.bufferOffset = 0;
                copy_region.bufferRowLength = 0;
                copy_region.bufferImageHeight = 0;
                copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                copy_region.imageSubresource.mipLevel = 0;
                copy_region.imageSubresource.baseArrayLayer = 0;
                copy_region.imageSubresource.layerCount = 1;
                copy_region.imageOffset = { 0, 0, 0 };
                copy_region.imageExtent = { tex_data.width, tex_data.height, 1 };
                vkCmdCopyBufferToImage(transfer_cmd, staging_buffer, tex_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);

                VkImageMemoryBarrier to_read_only { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
                to_read_only.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                to_read_only.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                to_read_only.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_read_only.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                to_read_only.image = tex_image;
                to_read_only.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                to_read_only.subresourceRange.baseMipLevel = 0;
                to_read_only.subresourceRange.levelCount = 1;
                to_read_only.subresourceRange.baseArrayLayer = 0;
                to_read_only.subresourceRange.layerCount = 1;
                to_read_only.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                to_read_only.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                vkCmdPipelineBarrier(
                        transfer_cmd,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        0,
                        0, nullptr,
                        0, nullptr,
                        1, &to_read_only
                );

                const VkResult end_cmd_res = vkEndCommandBuffer(transfer_cmd);
                if (end_cmd_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkEndCommandBuffer = {}", (glm::u32)end_cmd_res);
                        vkDestroyCommandPool(device, transfer_cmd_pool, nullptr);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                VkSubmitInfo submit_info { VK_STRUCTURE_TYPE_SUBMIT_INFO };
                submit_info.commandBufferCount = 1;
                submit_info.pCommandBuffers = &transfer_cmd;
                const VkResult queue_submit_res = vkQueueSubmit(gfx_queue, 1, &submit_info, VK_NULL_HANDLE);
                if (queue_submit_res != VK_SUCCESS) {
                        ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkQueueSubmit = {}", (glm::u32)queue_submit_res);
                        vkDestroyCommandPool(device, transfer_cmd_pool, nullptr);
                        vkDestroyBuffer(device, staging_buffer, nullptr);
                        vkFreeMemory(device, staging_memory, nullptr);
                        return;
                }

                vkQueueWaitIdle(gfx_queue);

                vkDestroyCommandPool(device, transfer_cmd_pool, nullptr);
                vkDestroyBuffer(device, staging_buffer, nullptr);
                vkFreeMemory(device, staging_memory, nullptr);
        }

        VkImageViewCreateInfo view_info { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        view_info.image = tex_image;
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = VK_FORMAT_R8G8B8A8_UNORM;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.layerCount = 1;

        const VkResult image_view_res = vkCreateImageView(device, &view_info, nullptr, &tex_view);
        if (image_view_res != VK_SUCCESS) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkCreateImageView = {}", (glm::u32)image_view_res);
                return;
        }

        VkSamplerCreateInfo sampler_info { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        sampler_info.magFilter = VK_FILTER_NEAREST;
        sampler_info.minFilter = VK_FILTER_NEAREST;
        sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampler_info.minLod = 0.0f;
        sampler_info.maxLod = 0.0f;
        sampler_info.mipLodBias = 0.0f;
        sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.anisotropyEnable = VK_FALSE;
        sampler_info.maxAnisotropy = 1.0f;

        const VkResult sampler_res = vkCreateSampler(device, &sampler_info, nullptr, &tex_sampler);
        if (sampler_res != VK_SUCCESS) {
                ray_log(e_log_type::fatal, "texture_pipeline::create_texture failed vkCreateSampler = {}", (glm::u32)sampler_res);
                return;
        }
}


void texture_pipeline::destroy_texture(VkDevice device) {
        if (tex_sampler != VK_NULL_HANDLE) {
                vkDestroySampler(device, tex_sampler, nullptr);
                tex_sampler = VK_NULL_HANDLE;
        }
        if (tex_view != VK_NULL_HANDLE) {
                vkDestroyImageView(device, tex_view, nullptr);
                tex_view = VK_NULL_HANDLE;
        }
        if (tex_image != VK_NULL_HANDLE) {
                vkDestroyImage(device, tex_image, nullptr);
                tex_image = VK_NULL_HANDLE;
        }
        if (tex_memory != VK_NULL_HANDLE) {
                vkFreeMemory(device, tex_memory, nullptr);
                tex_memory = VK_NULL_HANDLE;
        }
}


std::vector<VkDescriptorSetLayoutBinding> texture_pipeline::gen_vk_layout_bindings() {
        std::vector<VkDescriptorSetLayoutBinding> bindings = object_2d_pipeline::gen_vk_layout_bindings();
        bindings.push_back( {
                .binding = (uint32_t)bindings.size(),
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = 1,
                .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
        });
        return bindings;
}


std::vector<VkDescriptorPoolSize> texture_pipeline::gen_vk_pool_sizes(glm::u32 frame_amount) {
        std::vector<VkDescriptorPoolSize> pool_sizes = object_2d_pipeline::gen_vk_pool_sizes(frame_amount);
        pool_sizes.push_back( {
                .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = frame_amount
        });
        return pool_sizes;
}


std::vector<VkWriteDescriptorSet> texture_pipeline::gen_vk_descriptor_sets(
        const VkDescriptorSet& in_descriptor_set, glm::u32 frame_index,
        std::list<VkDescriptorBufferInfo>& buf_info_lifetime, std::list<VkDescriptorImageInfo>& img_info_lifetime) {

        std::vector<VkWriteDescriptorSet> descriptors = object_2d_pipeline::gen_vk_descriptor_sets(in_descriptor_set, frame_index, buf_info_lifetime, img_info_lifetime);

        img_info_lifetime.push_back( VkDescriptorImageInfo {
                .sampler = tex_sampler,
                .imageView = tex_view,
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        });
        const auto it_image_info = std::prev(img_info_lifetime.end());

        descriptors.push_back( VkWriteDescriptorSet {
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = in_descriptor_set,
                .dstBinding = (uint32_t)descriptors.size(), // 2
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = &*it_image_info
        });

        return descriptors;
}

#endif
