#include "soul.slangh"

struct OutlineDepthPC
{
  soulsl::DescriptorID scene;
};

struct OutlinePC
{
  soulsl::DescriptorID scene_depth;
  soulsl::DescriptorID selection_depth;
  soulsl::DescriptorID overlay;
  f32 jitter_x;
  f32 jitter_y;
};
