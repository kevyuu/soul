#pragma once

#include "soul.slangh"

struct DlssPC
{
  soulsl::DescriptorID input_texture;
  soulsl::DescriptorID output_texture;
  soulsl::DescriptorID depth_texture;
  soulsl::DescriptorID gpu_scene_buffer;
};
