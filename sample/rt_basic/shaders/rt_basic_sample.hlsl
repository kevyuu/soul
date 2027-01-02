#include "soul.slangh"
#include "rt_basic_type.hlsl"

[[vk::push_constant]]
RayTracingPushConstant push_constant;

struct ColorPayload
{
  float3 hit_value;
};

struct ShadowPayload
{
  bool is_shadowed;
};

[shader("raygeneration")]
void rgen_main()
{
  let LaunchID = DispatchRaysIndex();
  let LaunchSize = DispatchRaysDimensions();
  let scene = *push_constant.gpu_scene;

  let pixel_center = float2(LaunchID.xy) + float2(0.5, 0.5);
  let in_uv = pixel_center / float2(LaunchSize.xy);
  let d = in_uv * 2.0 - 1.0;
  let target = mul(scene.projection_inverse, float4(d.x, d.y, 1, 1));

  let origin = mul(scene.view_inverse, float4(0, 0, 0, 1)).xyz;
  let direction = mul(scene.view_inverse, float4(normalize(target.xyz), 0)).xyz;

  var rayDesc : RayDesc;
  rayDesc.Origin = origin;
  rayDesc.Direction = direction;
  rayDesc.TMin = 0.001;
  rayDesc.TMax = 10000.0;

  var payload : ColorPayload;
  TraceRay(push_constant.tlas.get(), RAY_FLAG_FORCE_OPAQUE, 0xff, 0, 0, 0, rayDesc, payload);

  let gamma = 1. / 2.2;
  let color = pow(float4(payload.hit_value, 0.0), float4(gamma, gamma, gamma, gamma));
  push_constant.output_image.get()[int2(LaunchID.xy)] = float4(color);
}
 
[shader("miss")]
void rmiss_main(inout ColorPayload p)
{
  p.hit_value = push_constant.gpu_scene.clear_color.xyz;
}

[shader("miss")]
void rmiss_shadow_main(inout ShadowPayload p)
{
  p.is_shadowed = false;
}

struct Attribute
{
  float2 attribs;
};

[shader("closesthit")]
void rchit_main(inout ColorPayload p, in BuiltInTriangleIntersectionAttributes attribs)
{
  let barycentrics = float3(
    1.0f - attribs.barycentrics.x - attribs.barycentrics.y,
    attribs.barycentrics.x,
    attribs.barycentrics.y);

  let scene = *push_constant.gpu_scene;
  let gpu_obj_desc = scene.objects[InstanceID()];

  let triangle_indices = gpu_obj_desc.triangles[PrimitiveIndex()];

  let v0 = gpu_obj_desc.vertices[triangle_indices.x];
  let v1 = gpu_obj_desc.vertices[triangle_indices.y];
  let v2 = gpu_obj_desc.vertices[triangle_indices.z];

  let object_pos =
    v0.position * barycentrics.x + v1.position * barycentrics.y +
    v2.position * barycentrics.z;
  let world_pos = mul(ObjectToWorld3x4(), float4(object_pos, 1));
  let object_normal =
    v0.normal * barycentrics.x + v1.normal * barycentrics.y +
    v2.normal * barycentrics.z;
  let world_normal = mul(ObjectToWorld3x4(), float4(object_normal, 1));

  let mat_index = gpu_obj_desc.material_indices[PrimitiveIndex()];
  let material = gpu_obj_desc.materials[mat_index];

  var L : float3;
  var light_intensity = scene.light_intensity;
  var light_distance = 100000.0;

  if (scene.light_type == 0)
  {
    let light_dir = scene.light_position - world_pos;
    light_distance = length(light_dir);
    light_intensity = scene.light_intensity / (light_distance * light_distance);
    L = normalize(light_dir);
  }
  else
  {
    L = normalize(scene.light_position);
  }
  var diffuse = compute_diffuse(material, L, world_normal);
  if (material.diffuse_texture.is_valid())
  {
    let tex_coord =
      v0.tex_coord * barycentrics.x + v1.tex_coord * barycentrics.y +
      v2.tex_coord * barycentrics.z;
    let diffuse_texture = *material.diffuse_texture.get();
    let diffuse_sampler = push_constant.sampler_handle.get();
    diffuse = diffuse_texture.SampleLevel(diffuse_sampler, tex_coord, 0).xyz;
  }

  var specular = float3(0, 0, 0);
  var attenuation = 1.0f;

  if (dot(world_normal, L) > 0)
  {
    var ray_desc : RayDesc;
    ray_desc.Origin = WorldRayOrigin() + WorldRayDirection() * RayTCurrent();
    ray_desc.Direction = L;
    ray_desc.TMin = 0.001;
    ray_desc.TMax = light_distance;

    let flags = RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE |
      RAY_FLAG_SKIP_CLOSEST_HIT_SHADER;
    var payload : ShadowPayload;
    payload.is_shadowed = true;
    TraceRay(push_constant.tlas.get(), flags, 0xFF, 0, 0, 1, ray_desc, payload);

    if (payload.is_shadowed)
    {
      attenuation = 0.3;
    }
    else
    {
      specular = compute_specular(material, WorldRayDirection(), L, world_normal);
    }
  }

  p.hit_value = light_intensity * attenuation * (diffuse + specular);
}
