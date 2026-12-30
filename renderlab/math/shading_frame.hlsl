#ifndef SOULSL_MATH_SHADING_FRAME_HLSL
#define SOULSL_MATH_SHADING_FRAME_HLSL

#include "soul.slangh"

struct ShadingFrame {
  vec3f32 tangent;
  vec3f32 bitangent;
  vec3f32 normal;
};
#endif
