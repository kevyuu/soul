#pragma once

#include <vector>
#include <volk.h>

namespace soul::gpu::impl
{
  auto add_dlss_extensions(
    std::vector<const char*>& extensions,
    VkInstance instance              = VK_NULL_HANDLE,
    VkPhysicalDevice physical_device = VK_NULL_HANDLE) -> bool;
}
