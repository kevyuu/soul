#ifndef RT_TYPE_HLSL
#define RT_TYPE_HLSL

#include "soul.slangh"
#include "obj_vertex.shared.hlsl"
#include "wavefront_material.hlsl"

struct RTObjDesc
{
  soulsl::ReadPtr<VertexObj> vertices;
  soulsl::ReadPtr<vec3u32> triangles;
  soulsl::ReadPtr<WavefrontMaterial> materials;
  soulsl::ReadPtr<i32> material_indices;
};

struct RTObjScene
{
  soulsl::ReadPtr<RTObjDesc> objects;
  vec3f32 camera_position;
  mat4f32 view_inverse;
  mat4f32 projection_inverse;
  vec4f32 clear_color;
  vec3f32 light_position;
  f32 light_intensity;
  int light_type;
};

#endif
