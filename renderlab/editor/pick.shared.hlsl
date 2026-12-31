#include "scene.hlsl"

struct PickPC
{
  soulsl::ReadPtr<GPUScene> scene;
  f32 width;
  f32 height;
  f32 offset_x;
  f32 offset_y;
};
