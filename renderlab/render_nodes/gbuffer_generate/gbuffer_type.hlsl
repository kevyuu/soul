#include "scene.hlsl"

struct LightingPushConstant
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
};
