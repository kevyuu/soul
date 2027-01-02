#include "scene.hlsl"

#define RAY_QUERY_WORK_GROUP_SIZE_X 8
#define RAY_QUERY_WORK_GROUP_SIZE_Y 4

struct RayQueryPC
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
  soulsl::Texture2DHandle<vec4f32> normal_roughness_texture;
  soulsl::Texture2DHandle<vec4f32> depth_texture;
  soulsl::RWTexture2DHandle<u32> output_texture;
  soulsl::Texture2DHandle<vec4f32> sobol_texture;
  soulsl::Texture2DHandle<vec4f32> scrambling_ranking_texture;
  f32 bias;
  f32 ray_min;
  f32 ray_max;
  u64 num_frames;
};

#define TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_X 8
#define TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_Y 8

struct TemporalAccumulationPC {
  soulsl::ReadPtr<GPUScene> gpu_scene;

  // Current GBuffers
  soulsl::Texture2DHandle<vec4f32> current_normal_roughness_gbuffer;
  soulsl::Texture2DHandle<vec4f32> current_motion_curve_gbuffer;
  soulsl::Texture2DHandle<u32> current_meshid_gbuffer;
  soulsl::Texture2DHandle<vec4f32> current_depth_gbuffer;

  // Prev GBuffers
  soulsl::Texture2DHandle<vec4f32> prev_normal_roughness_gbuffer;
  soulsl::Texture2DHandle<vec4f32> prev_motion_curve_gbuffer;
  soulsl::Texture2DHandle<u32> prev_meshid_gbuffer;
  soulsl::Texture2DHandle<vec4f32> prev_depth_gbuffer;

  soulsl::Texture2DHandle<u32> ray_query_result_texture;

  soulsl::RWTexture2DHandle<f32> output_val_texture;
  soulsl::RWTexture2DHandle<f32> output_history_length_texture;

  soulsl::Texture2DHandle<vec4f32> prev_val_texture;
  soulsl::Texture2DHandle<vec4f32> prev_history_length_texture;

  soulsl::RWPtr<DispatchArg> filter_dispatch_arg_buffer;
  soulsl::RWPtr<vec2u32> filter_coords_buffer;

  f32 alpha;
};

#define BILATERAL_BLUR_WORK_GROUP_SIZE_X 8
#define BILATERAL_BLUR_WORK_GROUP_SIZE_Y 8

struct BilateralBlurPC
{
  soulsl::ReadPtr<vec2u32> filter_coords_buffer;
  soulsl::Texture2DHandle<vec4f32> gbuffer_normal_roughness;
  soulsl::Texture2DHandle<vec4f32> gbuffer_depth;
  soulsl::Texture2DHandle<vec4f32> ao_input_texture;

  soulsl::RWTexture2DHandle<vec2f32> output_texture;

  i32 radius; 
  vec2i32 direction;
};
