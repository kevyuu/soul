#pragma once

#include "scene.hlsl"

struct DlssPC
{
  soulsl::Texture2DHandle<vec4f32> input_texture;
  soulsl::RWTexture2DHandle<vec2f32> output_texture;
  soulsl::Texture2DHandle<vec4f32> depth_texture;
  soulsl::ReadPtr<GPUScene> gpu_scene;
};

struct DlssFallbackPC
{
  soulsl::Texture2DHandle<vec4f32> input_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_texture;
};
