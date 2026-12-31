#pragma once

#include "gpu/id.h"

#define SOULSL_CONST_FUNCTION const
#define SOULSL_INLINE         inline
#define SOULSL_HOST_CODE
#define SOULSL_COLUMN_MAJOR

namespace soulsl
{
  using DescriptorID  = soul::gpu::DescriptorID;
  using SamplerHandle = soul::gpu::SamplerHandle;
  using TlasHandle    = soul::gpu::TlasHandle;

  template <typename Tag, typename T, typename Storage, int Samples = 0, int Format = 0>
  struct Handle
  {
    Storage value;

    constexpr Handle() = default;

    constexpr Handle(Storage raw) : value(raw) {}

    [[nodiscard]]
    auto is_null() const -> bool
    {
      return value.is_null();
    }

    [[nodiscard]]
    auto is_valid() const -> bool
    {
      return !is_null();
    }
  };

  template <typename T>
  using ReadPtr = Handle<struct ReadTag, T, soul::gpu::GPUAddress>;

  template <typename T>
  using RWPtr = Handle<struct WriteTag, T, soul::gpu::GPUAddress>;

  template <typename T, int Samples = 0, int Format = 0>
  using Texture1DHandle =
    Handle<struct Texture1DTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture1DArrayHandle =
    Handle<struct Texture1DArrayTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture2DHandle =
    Handle<struct Texture2DTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture2DArrayHandle =
    Handle<struct Texture2DArrayTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture2DMSHandle =
    Handle<struct Texture2DMSTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture2DMSArrayHandle =
    Handle<struct Texture2DMSArrayTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using Texture3DHandle =
    Handle<struct Texture3DTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using TextureCubeHandle =
    Handle<struct TextureCubeTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using TextureCubeArrayHandle =
    Handle<struct TextureCubeArrayTag, T, soul::gpu::SampledImageHandle, Samples, Format>;
  template <int Format = 0>
  using DepthTexture1DHandle =
    Handle<struct DepthTexture1DTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture1DArrayHandle =
    Handle<struct DepthTexture1DArrayTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture2DHandle =
    Handle<struct DepthTexture2DTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture2DArrayHandle =
    Handle<struct DepthTexture2DArrayTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture2DMSHandle =
    Handle<struct DepthTexture2DMSTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture2DMSArrayHandle =
    Handle<struct DepthTexture2DMSArrayTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTexture3DHandle =
    Handle<struct DepthTexture3DTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTextureCubeHandle =
    Handle<struct DepthTextureCubeTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <int Format = 0>
  using DepthTextureCubeArrayHandle =
    Handle<struct DepthTextureCubeArrayTag, float, soul::gpu::SampledImageHandle, 0, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture1DHandle =
    Handle<struct RWTexture1DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture1DArrayHandle =
    Handle<struct RWTexture1DArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture2DHandle =
    Handle<struct RWTexture2DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture2DArrayHandle =
    Handle<struct RWTexture2DArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture2DMSHandle =
    Handle<struct RWTexture2DMSTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture2DMSArrayHandle =
    Handle<struct RWTexture2DMSArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RWTexture3DHandle =
    Handle<struct RWTexture3DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using WTexture1DHandle =
    Handle<struct WTexture1DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using WTexture1DArrayHandle =
    Handle<struct WTexture1DArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using WTexture2DHandle =
    Handle<struct WTexture2DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using WTexture2DArrayHandle =
    Handle<struct WTexture2DArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using WTexture3DHandle =
    Handle<struct WTexture3DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RasterizerOrderedTexture1DHandle =
    Handle<struct RasterizerOrderedTexture1DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RasterizerOrderedTexture1DArrayHandle = Handle<
    struct RasterizerOrderedTexture1DArrayTag,
    T,
    soul::gpu::StorageImageHandle,
    Samples,
    Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RasterizerOrderedTexture2DHandle =
    Handle<struct RasterizerOrderedTexture2DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RasterizerOrderedTexture2DArrayHandle = Handle<
    struct RasterizerOrderedTexture2DArrayTag,
    T,
    soul::gpu::StorageImageHandle,
    Samples,
    Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using RasterizerOrderedTexture3DHandle =
    Handle<struct RasterizerOrderedTexture3DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using FeedbackTexture2DHandle =
    Handle<struct FeedbackTexture2DTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
  template <typename T, int Samples = 0, int Format = 0>
  using FeedbackTexture2DArrayHandle =
    Handle<struct FeedbackTexture2DArrayTag, T, soul::gpu::StorageImageHandle, Samples, Format>;
} // namespace soulsl
