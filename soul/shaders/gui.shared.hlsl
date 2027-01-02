#pragma once

#include "soul.slangh"

struct GuiTransform
{
  vec2f32 scale;
  vec2f32 translate;
};

struct GuiPC
{
  soulsl::ReadPtr<GuiTransform> transforms;
  soulsl::Texture2DHandle<vec4f32> texture_handle;
  soulsl::SamplerHandle sampler_handle;
};
