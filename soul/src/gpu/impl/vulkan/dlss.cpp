#include "gpu/dlss.h"

#include "core/log.h"
#include "gpu/impl/vulkan/dlss.h"
#include "gpu/impl/vulkan/enum_mapping.h"
#include "gpu/impl/vulkan/render_compiler.h"
#include "gpu/system.h"

#ifdef SOUL_ENABLE_DLSS
#  include <algorithm>
#  include <cstring>
#  include <nvsdk_ngx_helpers.h>
#  include <nvsdk_ngx_helpers_vk.h>
#endif

namespace soul::gpu
{
#ifdef SOUL_ENABLE_DLSS
  namespace
  {
    constexpr NVSDK_NGX_ProjectIdDescription NGX_PROJECT = {
      .ProjectId     = "c31ac1b4-efbf-4289-8e77-2d05a32afb61",
      .EngineType    = NVSDK_NGX_ENGINE_TYPE_CUSTOM,
      .EngineVersion = SOUL_ENGINE_VERSION,
    };

    auto quality(DlssMode mode) -> NVSDK_NGX_PerfQuality_Value
    {
      switch (mode)
      {
      case DlssMode::DLAA: return NVSDK_NGX_PerfQuality_Value_DLAA;
      case DlssMode::BALANCED: return NVSDK_NGX_PerfQuality_Value_Balanced;
      case DlssMode::PERFORMANCE: return NVSDK_NGX_PerfQuality_Value_MaxPerf;
      default: return NVSDK_NGX_PerfQuality_Value_MaxQuality;
      }
    }

    auto wrap(const impl::Texture& texture, bool writable = false) -> NVSDK_NGX_Resource_VK
    {
      const VkImageAspectFlags aspect = texture.desc.format == TextureFormat::DEPTH32F
                                          ? VK_IMAGE_ASPECT_DEPTH_BIT
                                          : VK_IMAGE_ASPECT_COLOR_BIT;
      return NVSDK_NGX_Create_ImageView_Resource_VK(
        texture.view.vk_handle,
        texture.vk_handle,
        {aspect, 0, 1, 0, 1},
        vk_cast(texture.desc.format),
        texture.desc.extent.x,
        texture.desc.extent.y,
        writable);
    }
  }
#endif

  auto impl::add_dlss_extensions(
    Vector<const char*>& extensions, VkInstance instance, VkPhysicalDevice physical_device)
    -> bool
  {
#ifdef SOUL_ENABLE_DLSS
    NVSDK_NGX_FeatureDiscoveryInfo info = {};
    info.SDKVersion                     = NVSDK_NGX_Version_API;
    info.FeatureID                      = NVSDK_NGX_Feature_SuperSampling;
    info.Identifier.IdentifierType      = NVSDK_NGX_Application_Identifier_Type_Project_Id;
    info.Identifier.v.ProjectDesc       = NGX_PROJECT;
    info.ApplicationDataPath            = L".";
    u32 count                           = 0;
    VkExtensionProperties* required     = nullptr;
    const auto result =
      physical_device
        ? NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(
            instance, physical_device, &info, &count, &required)
        : NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&info, &count, &required);
    if (NVSDK_NGX_FAILED(result))
    {
      SOUL_LOG_WARN("NGX extension query failed: {:#x}", u32(result));
      return false;
    }
    const auto enumerate = [physical_device](u32* size, VkExtensionProperties* properties)
    {
      return physical_device
               ? vkEnumerateDeviceExtensionProperties(physical_device, nullptr, size, properties)
               : vkEnumerateInstanceExtensionProperties(nullptr, size, properties);
    };
    u32 size = 0;
    if (enumerate(&size, nullptr) != VK_SUCCESS)
    {
      return false;
    }
    auto supported = Vector<VkExtensionProperties>::WithSize(size);
    if (enumerate(&size, supported.data()) != VK_SUCCESS)
    {
      return false;
    }

    auto enabled = extensions.clone();
    for (u32 i = 0; i < count; ++i)
    {
      const char* const name = required[i].extensionName;
      if (
        std::ranges::none_of(
          supported,
          [name](const auto& e)
          {
            return std::strcmp(e.extensionName, name) == 0;
          }))
      {
        SOUL_LOG_WARN("DLSS unavailable, missing {}", name);
        return false;
      }
      if (
        std::ranges::none_of(
          enabled,
          [name](const char* e)
          {
            return std::strcmp(e, name) == 0;
          }))
      {
        enabled.push_back(name);
      }
    }
    extensions.swap(enabled);
    return true;
#else
    return false;
#endif
  }

  Dlss::Dlss(NotNull<System*> system) : system_(system)
  {
#ifdef SOUL_ENABLE_DLSS
    if (!system_->dlss_extensions_enabled_)
    {
      return;
    }
    const auto& db    = system_->_db;
    const auto result = NVSDK_NGX_VULKAN_Init_with_ProjectID(
      NGX_PROJECT.ProjectId,
      NGX_PROJECT.EngineType,
      NGX_PROJECT.EngineVersion,
      L".",
      db.instance,
      db.physical_device,
      db.device,
      vkGetInstanceProcAddr,
      vkGetDeviceProcAddr);
    if (NVSDK_NGX_FAILED(result))
    {
      SOUL_LOG_WARN("NGX initialization failed: {:#x}", u32(result));
      return;
    }
    initialized_  = true;
    int supported = 0;
    available_ =
      NVSDK_NGX_SUCCEED(NVSDK_NGX_VULKAN_GetCapabilityParameters(&params_)) &&
      NVSDK_NGX_SUCCEED(params_->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &supported)) &&
      supported != 0;
    if (!available_)
    {
      SOUL_LOG_WARN("DLSS unavailable on this device");
    }
#endif
  }

  void Dlss::release_feature()
  {
#ifdef SOUL_ENABLE_DLSS
    if (handle_)
    {
      vkDeviceWaitIdle(system_->_db.device);
      NVSDK_NGX_VULKAN_ReleaseFeature(handle_);
      handle_ = nullptr;
    }
#endif
  }

  Dlss::~Dlss()
  {
#ifdef SOUL_ENABLE_DLSS
    release_feature();
    if (params_)
    {
      NVSDK_NGX_VULKAN_DestroyParameters(params_);
    }
    if (initialized_)
    {
      NVSDK_NGX_VULKAN_Shutdown1(system_->_db.device);
    }
#endif
  }

  auto Dlss::prepare(vec2u32 display, DlssMode mode) -> vec2u32
  {
    if (!available_)
    {
      mode = DlssMode::OFF;
    }
    if (mode_ == mode && all(display_ == display))
    {
      return render_;
    }

    release_feature();
    mode_    = mode;
    display_ = render_ = display;
#ifdef SOUL_ENABLE_DLSS
    if (mode_ != DlssMode::OFF && mode_ != DlssMode::DLAA)
    {
      vec2u32 optimal = {}, max_size = {}, min_size = {};
      float sharpness   = 0;
      const auto result = NGX_DLSS_GET_OPTIMAL_SETTINGS(
        params_,
        display.x,
        display.y,
        quality(mode_),
        &optimal.x,
        &optimal.y,
        &max_size.x,
        &max_size.y,
        &min_size.x,
        &min_size.y,
        &sharpness);
      const auto align = [](u32 n)
      {
        return (n + 4u) & ~7u;
      };
      render_ = {align(optimal.x), align(optimal.y)};
      if (
        NVSDK_NGX_FAILED(result) || !render_.x || !render_.y || render_.x > display.x ||
        render_.y > display.y)
      {
        SOUL_LOG_WARN("Invalid DLSS render size, returning to TAA");
        mode_   = DlssMode::OFF;
        render_ = display;
      }
    }
#endif
    return render_;
  }

  auto impl::RenderCompiler::evaluate_dlss(Dlss& dlss, const DlssInputs& inputs) -> b8
  {
#ifdef SOUL_ENABLE_DLSS
    if (!dlss.available_ || !dlss.active() || dlss.system_.get() != gpu_system_.get())
    {
      return false;
    }
    const auto render  = dlss.render_;
    const auto display = dlss.display_;
    auto result        = NVSDK_NGX_Result_Success;
    const bool create  = !dlss.handle_;
    if (create)
    {
      NVSDK_NGX_DLSS_Create_Params desc = {};
      desc.Feature.InWidth              = render.x;
      desc.Feature.InHeight             = render.y;
      desc.Feature.InTargetWidth        = display.x;
      desc.Feature.InTargetHeight       = display.y;
      desc.Feature.InPerfQualityValue   = quality(dlss.mode_);
      desc.InFeatureCreateFlags         = NVSDK_NGX_DLSS_Feature_Flags_IsHDR |
                                          NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
                                          NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
      result                            = NGX_VULKAN_CREATE_DLSS_EXT1(
        gpu_system_->_db.device, command_buffer_, 1, 1, &dlss.handle_, dlss.params_, &desc);
    }
    if (NVSDK_NGX_SUCCEED(result))
    {
      auto color                         = wrap(gpu_system_->texture_cref(inputs.color));
      auto depth                         = wrap(gpu_system_->texture_cref(inputs.depth));
      auto motion                        = wrap(gpu_system_->texture_cref(inputs.motion));
      auto output                        = wrap(gpu_system_->texture_cref(inputs.output), true);
      NVSDK_NGX_VK_DLSS_Eval_Params eval = {};
      eval.Feature.pInColor              = &color;
      eval.Feature.pInOutput             = &output;
      eval.pInDepth                      = &depth;
      eval.pInMotionVectors              = &motion;
      eval.InRenderSubrectDimensions     = {render.x, render.y};
      eval.InJitterOffsetX               = inputs.jitter_pixels.x;
      eval.InJitterOffsetY               = inputs.jitter_pixels.y;
      eval.InMVScaleX                    = float(render.x);
      eval.InMVScaleY                    = float(render.y);
      eval.InReset                       = create || inputs.frame != dlss.last_frame_ + 1;
      eval.InPreExposure = eval.InExposureScale = 1.0f;
      result = NGX_VULKAN_EVALUATE_DLSS_EXT(command_buffer_, dlss.handle_, dlss.params_, &eval);
    }
    current_pipeline_ = VK_NULL_HANDLE;
    bind_descriptor_sets(VK_PIPELINE_BIND_POINT_COMPUTE);
    if (NVSDK_NGX_FAILED(result))
    {
      SOUL_LOG_WARN("DLSS failed: {:#x}, reverting to TAA", u32(result));
      dlss.available_ = false;
      return false;
    }
    if (create)
    {
      SOUL_LOG_INFO("DLSS active: {}x{} -> {}x{}", render.x, render.y, display.x, display.y);
    }
    dlss.last_frame_ = inputs.frame;
    return true;
#else
    return false;
#endif
  }
}
