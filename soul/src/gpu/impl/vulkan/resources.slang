#define SOULSL_CONST_FUNCTION
#define SOULSL_INLINE
// Match the original push constant layout. Raw buffer matrices use Soul's row order.
#define SOULSL_COLUMN_MAJOR column_major

#define SOULSL_SSBO_BINDING [[vk::binding(0, 0)]]
#define SOULSL_SRV_BINDING [[vk::binding(0, 2)]]

typedef int i32;
typedef int64_t i64;
typedef uint16_t u16;
typedef uint u32;
typedef uint64_t u64;
typedef bool b8;

typedef half f16;
typedef float f32;
typedef double f64;

typedef vector <uint16_t, 2> vec2u16;
typedef vector <uint16_t, 3> vec3u16;
typedef vector <uint16_t, 4> vec4u16;

typedef vector <int, 2> vec2i32;
typedef vector <int, 3> vec3i32;
typedef vector <int, 4> vec4i32;

typedef vector <uint, 2> vec2u32;
typedef vector <uint, 3> vec3u32;
typedef vector <uint, 4> vec4u32;

typedef vector <int64_t, 2> vec2i64;
typedef vector <int64_t, 3> vec3i64;
typedef vector <int64_t, 4> vec4i64;

typedef vector <uint64_t, 2> vec2u64;
typedef vector <uint64_t, 3> vec3u64;
typedef vector <uint64_t, 4> vec4u64;

typedef vector <float, 2> vec2f32;
typedef vector <float, 3> vec3f32;
typedef vector <float, 4> vec4f32;

typedef vector <double, 2> vec2f64;
typedef vector <double, 3> vec3f64;
typedef vector <double, 4> vec4f64;

typedef matrix <float, 2, 2> mat2f32;
typedef matrix <float, 3, 3> mat3f32;
typedef matrix <float, 4, 4> mat4f32;

namespace soulsl
{
  static const uint UINT_MAX = 4294967295;
  struct DescriptorID
  {
      uint id;

      b8 is_null() {
          return id == UINT_MAX;
      }

      b8 is_valid() {
          return id != UINT_MAX;
      }
  };
  static const DescriptorID DESCRIPTOR_ID_NULL = { UINT_MAX };

}

[[vk::binding(0, 0)]] ByteAddressBuffer global_buffer_arr[];
[[vk::binding(0, 0)]] RWByteAddressBuffer global_rw_buffer_arr[];
[[vk::binding(0, 1)]] SamplerState global_sampler_arr[];

// srv bindings
SOULSL_SRV_BINDING Texture2D global_texture_2d_arr[];

SOULSL_SRV_BINDING Texture2D<u32> global_texture_2d_u32_arr[];

SOULSL_SRV_BINDING Texture3D global_texture_3d_arr[];

SOULSL_SRV_BINDING TextureCube global_texture_cube_arr[];

// uav bindings
[[vk::binding(0, 3)]] RWTexture2D<f32> global_rw_texture_2d_f32_arr[];
[[vk::binding(0, 3)]] RWTexture2D<vec2f32> global_rw_texture_2d_vec2f32_arr[];
[[vk::binding(0, 3)]] RWTexture2D<vec3f32> global_rw_texture_2d_vec3f32_arr[];
[[vk::binding(0, 3)]] RWTexture2D<vec4f32> global_rw_texture_2d_vec4f32_arr[];
[[vk::binding(0, 3)]] RWTexture2D<u32> global_rw_texture_2d_u32_arr[];

T get_buffer<T>(soulsl::DescriptorID descriptor_id, uint offset) {
  return global_buffer_arr[descriptor_id.id].Load<T>(offset);
}

RWByteAddressBuffer get_rw_buffer(soulsl::DescriptorID descriptor_id) {
  return global_rw_buffer_arr[descriptor_id.id];
}

T get_buffer_array<T>(soulsl::DescriptorID descriptor_id, uint index) {
  return global_buffer_arr[descriptor_id.id].Load<T>(index * sizeof(T));
}

T get_buffer_array_with_offset<T>(soulsl::DescriptorID descriptor_id, u32 offset)
{
  return global_buffer_arr[descriptor_id.id].Load<T>(offset);
}

SamplerState get_sampler(soulsl::DescriptorID descriptor_id) {
  return global_sampler_arr[descriptor_id.id];
}

Texture2D get_texture_2d(soulsl::DescriptorID descriptor_id) {
  return global_texture_2d_arr[descriptor_id.id];
}

Texture2D<u32> get_texture_2d_u32(soulsl::DescriptorID descriptor_id) {
  return global_texture_2d_u32_arr[descriptor_id.id];
}

Texture3D get_texture_3d(soulsl::DescriptorID descriptor_id) {
  return global_texture_3d_arr[descriptor_id.id];
}

TextureCube get_texture_cube(soulsl::DescriptorID descriptor_id) {
  return global_texture_cube_arr[descriptor_id.id];
}

RWTexture2D<f32> get_rw_texture_2d_f32(soulsl::DescriptorID descriptor_id) {
  return global_rw_texture_2d_f32_arr[descriptor_id.id];
}

RWTexture2D<vec2f32> get_rw_texture_2d_vec2f32(soulsl::DescriptorID descriptor_id) {
  return global_rw_texture_2d_vec2f32_arr[descriptor_id.id];
}

RWTexture2D<vec3f32> get_rw_texture_2d_vec3f32(soulsl::DescriptorID descriptor_id) {
  return global_rw_texture_2d_vec3f32_arr[descriptor_id.id];
}

RWTexture2D<vec4f32> get_rw_texture_2d_vec4f32(soulsl::DescriptorID descriptor_id) {
  return global_rw_texture_2d_vec4f32_arr[descriptor_id.id];
}

RWTexture2D<u32> get_rw_texture_2d_u32(soulsl::DescriptorID descriptor_id) {
  return global_rw_texture_2d_u32_arr[descriptor_id.id];
}

vec2u32 get_texture_dimension<T : ITexelElement>(Texture2D<T> texture) {
  u32 width;
  u32 height;
  texture.GetDimensions(width, height);
  return vec2u32(width, height);
}

vec2u32 get_rw_texture_dimension<T : ITexelElement>(RWTexture2D<T> texture) {
  u32 width;
  u32 height;
  texture.GetDimensions(width, height);
  return vec2u32(width, height);
}

[[vk::binding(0, 4)]] RaytracingAccelerationStructure global_as_arr[];

RaytracingAccelerationStructure get_as(soulsl::DescriptorID descriptor_id) {
  return global_as_arr[descriptor_id.id];
}
