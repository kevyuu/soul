#include "scene.hlsl"

struct OutlineDepthPC
{
  soulsl::ReadPtr<GPUScene> scene;
};

struct OutlinePC
{
  soulsl::Texture2DHandle<vec4f32> scene_depth;
  soulsl::Texture2DHandle<vec4f32> selection_depth;
  soulsl::RWTexture2DHandle<vec4f32> overlay;
  f32 jitter_x;
  f32 jitter_y;
};
