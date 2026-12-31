#ifndef RASTER_TYPE_HLSL
#define RASTER_TYPE_HLSL

#include "soul.slangh"
#include "wavefront_material.hlsl"

struct RasterObjInstanceData {
  mat4f32 transform; // Matrix of the instance
  mat4f32 normal_matrix; // Matrix of normal orientation
  soulsl::ReadPtr<WavefrontMaterial> materials;
  soulsl::ReadPtr<i32> material_indices;
  vec3f32 debug_color;

#ifndef SOULSL_HOST_CODE
  WavefrontMaterial get_material_by_primitive_id(u32 primitive_id) {
    i32 mat_id = material_indices[primitive_id];
    return materials[mat_id];
  } 
#endif // not SOUL_HOST_CODE
};

struct RasterObjScene
{
  soulsl::ReadPtr<RasterObjInstanceData> instances;
  mat4f32 view;
  mat4f32 projection;
  vec3f32 camera_position;
	vec3f32 light_position;
	f32 light_intensity;
	int light_type;

#ifndef SOULSL_HOST_CODE
  RasterObjInstanceData get_instance_data(u32 id) {
    return instances[id];
  }
#endif // not SOUL_HOST_CODE
};


#endif // RASTER_TYPE_HLSL
