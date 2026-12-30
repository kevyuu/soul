#include "soul.slangh"

struct MultithreadRasterPushConstant
{
	SOULSL_COLUMN_MAJOR mat4f32 transform;
	vec3f32 color;
};