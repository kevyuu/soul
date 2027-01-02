#include "scene.hlsl"

struct GBufferGeneratePushConstant
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
};
