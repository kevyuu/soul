#ifdef __SLANG__
#include "raster_type.hlsl"
#else
#include "shaders/raster_type.hlsl"
#endif

struct RasterPushConstant
{
  soulsl::ReadPtr<RasterObjScene> gpu_scene;
  soulsl::SamplerHandle sampler_handle;
};
