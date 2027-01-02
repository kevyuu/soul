#ifndef SOULSL_COLOR_HLSL
#define SOULSL_COLOR_HLSL

#include "soul.slangh"

inline vec3f32 RGB_to_YCoCg(vec3f32 c)
{
  return vec3f32(
    c.x / 4.0 + c.y / 2.0 + c.z / 4.0, c.x / 2.0 - c.z / 2.0, -c.x / 4.0 + c.y / 2.0 - c.z / 4.0);
}

inline vec3f32 YCoCg_to_RGB(vec3f32 c)
{
  let tmp = c.x - c.z;
  let r = tmp + c.y;
  let g = c.x + c.z;
  let b = tmp - c.y;
  return vec3f32(r, g, b);
}

#endif
