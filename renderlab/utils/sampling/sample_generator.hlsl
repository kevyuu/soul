#ifndef SOULSL_SAMPLING_SAMPLE_GENERATOR_HLSL
#define SOULSL_SAMPLING_SAMPLE_GENERATOR_HLSL

#include "soul.slangh"

interface SampleGenerator
{
  vec2f32 sample_2d();
};

struct BlueNoiseSampleGenerator : SampleGenerator
{

  Texture2D sobol_texture;
  Texture2D scrambling_ranking_texture;
  vec2i32 texel_id;
  i32 frame_index;

  static BlueNoiseSampleGenerator New(
    soulsl::Texture2DHandle<vec4f32> sobol_handle,
    soulsl::Texture2DHandle<vec4f32> scrambling_ranking_handle,
    vec2i32 texel_id,
    i32 frame_index)
  {
    BlueNoiseSampleGenerator result;
    result.sobol_texture              = sobol_handle.get();
    result.scrambling_ranking_texture = scrambling_ranking_handle.get();
    result.texel_id                   = texel_id % 128;
    result.frame_index                = frame_index % 256;
    return result;
  }

  f32 sample_blue_noise(i32 sample_dimension)
  {
    // wrap arguments
    sample_dimension = sample_dimension % 4;

    // xor index based on optimized ranking
    f32 rank                = scrambling_ranking_texture.Load(vec3i32(texel_id.x, texel_id.y, 0)).b;
    i32 ranked_sample_index = frame_index ^ i32(clamp(rank * 256.0f, 0.0f, 255.0f));

    // fetch value in sequence
    f32 sobol_sequence = sobol_texture.Load(vec3i32(ranked_sample_index, 0, 0))[sample_dimension];
    i32 value          = i32(clamp(sobol_sequence * 256.0f, 0.0f, 255.0f));

    // If the dimension is optimized, xor sequence value based on optimized scrambling
    f32 scrambling =
      scrambling_ranking_texture.Load(vec3i32(texel_id.x, texel_id.y, 0))[sample_dimension % 2];
    value = value ^ i32(clamp(scrambling * 256.0f, 0.0f, 255.0f));

    // convert to float and return
    float v = (0.5f + value) / 256.0f;
    return v;
  }

  vec2f32 sample_2d()
  {
    return vec2f32(sample_blue_noise(0), sample_blue_noise(1));
  }
};

#endif
