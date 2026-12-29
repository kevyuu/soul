#pragma once

#include "core/vector.h"

#include <volk.h>

namespace soul::gpu::impl
{
  auto add_dlss_extensions(
    Vector<const char*>& extensions,
    VkInstance instance              = VK_NULL_HANDLE,
    VkPhysicalDevice physical_device = VK_NULL_HANDLE) -> bool;
}
