#ifndef RENDERLAB_DEFERRED_SHADING_SHARED_HLSL
#define RENDERLAB_DEFERRED_SHADING_SHARED_HLSL

#include "scene.hlsl"

#define WORK_GROUP_SIZE_X 8
#define WORK_GROUP_SIZE_Y 8

struct DeferredShadingPC
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
  soulsl::Texture2DHandle<vec4f32> light_visibility_texture;
  soulsl::Texture2DHandle<vec4f32> ao_texture;
  soulsl::Texture2DHandle<vec4f32> albedo_metallic_texture;
  soulsl::Texture2DHandle<vec4f32> motion_curve_texture;
  soulsl::Texture2DHandle<vec4f32> normal_roughness_texture;
  soulsl::Texture2DHandle<vec4f32> emissive_texture;
  soulsl::Texture2DHandle<vec4f32> depth_texture;
  soulsl::Texture2DHandle<vec4f32> indirect_diffuse_texture;
  soulsl::Texture2DHandle<vec4f32> indirect_specular_texture;
  soulsl::Texture2DHandle<vec4f32> brdf_lut_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_texture;
  f32 indirect_diffuse_intensity;
  f32 indirect_specular_intensity;
};

#endif // RENDERLAB_DEFERRED_SHADING_SHARED_HLSL
