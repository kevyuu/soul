#ifndef RENDERLAB_TAA_SHARED_HLSL
#define RENDERLAB_TAA_SHARED_HLSL

#include "scene.hlsl"

#define WORK_GROUP_SIZE_X 8
#define WORK_GROUP_SIZE_Y 8

struct TaaPC {
  soulsl::ReadPtr<GPUScene> gpu_scene;

  soulsl::Texture2DHandle<vec4f32> current_color_texture;
  soulsl::Texture2DHandle<vec4f32> history_color_texture;
  soulsl::Texture2DHandle<vec4f32> motion_curve_gbuffer;
  soulsl::Texture2DHandle<vec4f32> depth_gbuffer;
  soulsl::RWTexture2DHandle<vec4f32> output_texture;

  f32 sharpness;
  f32 feedback_min;
  f32 feedback_max;

  // TODO(kevin): Use u16 or u8 later when 16 bit storage is enabled
  u32 dilation_enable : 1;
  u32 history_valid   : 1;
  u32 pad             : 30;
};

#endif
