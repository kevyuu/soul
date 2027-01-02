#pragma once

#include "soul.slangh"

struct Texture2DPC
{
  soulsl::Texture2DHandle<vec4f32> texture_handle;
  soulsl::SamplerHandle sampler_handle;
};

struct Texture3DPC
{
  soulsl::Texture3DHandle<vec4f32> texture_handle;
  soulsl::SamplerHandle sampler_handle;
  f32 depth;
};

struct TextureCubePC
{
  SOULSL_COLUMN_MAJOR mat4f32 projection;
  SOULSL_COLUMN_MAJOR mat4f32 view;
  soulsl::TextureCubeHandle<vec4f32> texture_handle;
  soulsl::SamplerHandle sampler_handle;
  f32 alignment1;
  f32 alignment2;
};
