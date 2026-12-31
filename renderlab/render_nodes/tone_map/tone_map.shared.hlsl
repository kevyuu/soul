#ifndef RENDERLAB_TONEMAP_SHARED_HLSL
#define RENDERLAB_TONEMAP_SHARED_HLSL

#include "soul.slangh"

#define WORK_GROUP_SIZE_X 8
#define WORK_GROUP_SIZE_Y 8

struct ToneMapPC {
  soulsl::Texture2DHandle<vec4f32> input_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_texture;
};

#endif
