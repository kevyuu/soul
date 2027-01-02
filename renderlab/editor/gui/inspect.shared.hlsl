#include "soul.slangh"

struct InspectSource
{
  soulsl::Texture2DHandle<vec4f32> texture;
  soulsl::Texture2DHandle<u32> uint_texture;
  soulsl::Texture2DArrayHandle<vec4f32> array_texture;
  u32 width;
  u32 height;
  u32 mip;
  u32 layer;
  u32 flags;
};

struct InspectPC
{
  InspectSource a;
  InspectSource b;
  soulsl::RWTexture2DHandle<vec4f32> preview;
  soulsl::RWTexture2DHandle<vec4f32> readout;
  u32 width;
  u32 height;
  f32 left;
  f32 top;
  f32 scale;
  f32 split;
  f32 probe_x;
  f32 probe_y;
  f32 gain;
  u32 channel;
};

#define READOUT_WIDTH 480
#define READOUT_HEIGHT 18
#define INSPECT_UINT 1
#define INSPECT_ARRAY 2
#define INSPECT_MONO 4
#define INSPECT_DEPTH 8
