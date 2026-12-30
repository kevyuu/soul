#ifndef RENDERLAB_TAA_SHARED_HLSL
#define RENDERLAB_TAA_SHARED_HLSL

#include "soul.slangh"

#define WORK_GROUP_SIZE_X 8
#define WORK_GROUP_SIZE_Y 8

struct TaaPC {
  soulsl::DescriptorID gpu_scene_buffer;

  soulsl::DescriptorID current_color_texture;
  soulsl::DescriptorID history_color_texture;
  soulsl::DescriptorID motion_curve_gbuffer;
  soulsl::DescriptorID depth_gbuffer;
  soulsl::DescriptorID output_texture;

  f32 sharpness;
  f32 feedback_min;
  f32 feedback_max;

  // TODO(kevin): Use u16 or u8 later when 16 bit storage is enabled
  u32 dilation_enable : 1;
  u32 history_valid   : 1;
  u32 pad             : 30;
};

#endif
