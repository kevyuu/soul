#ifdef __SLANG__
#include "rt_type.hlsl"
#else
#include "shaders/rt_type.hlsl"
#endif

struct RayTracingPushConstant
{
	soulsl::ReadPtr<RTObjScene> gpu_scene;
	soulsl::TlasHandle tlas;
	soulsl::RWTexture2DHandle<vec4f32> output_image;
	soulsl::SamplerHandle sampler_handle;
};
