#include "scene.hlsl"

#define RAY_QUERY_WORK_GROUP_SIZE_X 8
#define RAY_QUERY_WORK_GROUP_SIZE_Y 4

struct ShadowPushConstant
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
  soulsl::Texture2DHandle<vec4f32> normal_roughness_texture;
  soulsl::Texture2DHandle<vec4f32> depth_texture;
  soulsl::RWTexture2DHandle<u32> output_texture;
  soulsl::Texture2DHandle<vec4f32> sobol_texture;
  soulsl::Texture2DHandle<vec4f32> scrambling_ranking_texture;
  u64 num_frames;
};

#define TEMPORAL_DENOISE_WORK_GROUP_SIZE_X 8
#define TEMPORAL_DENOISE_WORK_GROUP_SIZE_Y 8

struct TemporalDenoisePC
{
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

  soulsl::RWTexture2DHandle<vec2f32> output_val_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_moment_length_texture;

  soulsl::Texture2DHandle<vec4f32> prev_val_texture;
  soulsl::Texture2DHandle<vec4f32> prev_moment_length_texture;

  soulsl::RWPtr<DispatchArg> filter_dispatch_arg_buffer;
  soulsl::RWPtr<DispatchArg> copy_dispatch_arg_buffer;
  soulsl::RWPtr<vec2u32> filter_coords_buffer;
  soulsl::RWPtr<vec2u32> copy_coords_buffer;

  f32 alpha;
  f32 moments_alpha;
};


#define COPY_TILE_WORK_GROUP_SIZE_X 8
#define COPY_TILE_WORK_GROUP_SIZE_Y 8

struct CopyTilePC
{
  soulsl::RWTexture2DHandle<vec2f32> output_texture;
  soulsl::ReadPtr<vec2u32> copy_coords_buffer;
};

#define FILTER_TILE_WORK_GROUP_SIZE_X 8
#define FILTER_TILE_WORK_GROUP_SIZE_Y 8

struct FilterTilePC
{
  soulsl::RWTexture2DHandle<vec2f32> output_texture;

  soulsl::ReadPtr<vec2u32> filter_coords_buffer;
  soulsl::Texture2DHandle<vec4f32> visibility_texture;
  soulsl::Texture2DHandle<vec4f32> gbuffer_normal_roughness;
  soulsl::Texture2DHandle<vec4f32> gbuffer_linear_z;

  i32 radius;
  i32 step_size;
  f32 phi_visibility;
  f32 phi_normal;
  f32 sigma_depth;
  f32 power;
};
