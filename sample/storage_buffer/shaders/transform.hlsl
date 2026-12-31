#include "soul.slangh"

struct Transform {
	f32 dummy;
	vec3f32 color;
	mat4f32 scale;
	mat4f32 translation;
	mat4f32 rotation;
};

struct TransformPC
{
  soulsl::ReadPtr<Transform> transforms;
  u32 index;
};
