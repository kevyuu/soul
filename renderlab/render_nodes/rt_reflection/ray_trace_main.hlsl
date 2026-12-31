#include "soul.slangh"
#include "render_nodes/common/brdf.hlsl"
#include "render_nodes/common/lighting.hlsl"
#include "render_nodes/common/ray_query.hlsl"
#include "render_nodes/rt_reflection/rt_reflection.shared.hlsl"

#include "utils/math.hlsl"
#include "utils/bnd_sampler.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"

struct Payload
{
  vec3f32 irradiance;
  f32 hit_distance;
};

[[vk::push_constant]] RayTracePC push_constant;

vec2u32 generate_rng_val(vec2u32 id, u32 frame_idx)
{
  let s0 = (id.x << 16) | id.y;
  return vec2u32(pcg_hash(s0), pcg_hash(frame_idx));
}

vec2f32 next_sample(vec2i32 coord)
{
  let sobol_tex = *push_constant.sobol_texture.get();
  let scrambling_ranking_tex = *push_constant.scrambling_ranking_texture.get();

  return vec2f32(
    sample_blue_noise(coord, i32(push_constant.num_frames), 0, sobol_tex, scrambling_ranking_tex),
    sample_blue_noise(coord, i32(push_constant.num_frames), 1, sobol_tex, scrambling_ranking_tex));
}

[shader("raygeneration")] void rgen_main()
{
  let launch_id = DispatchRaysIndex();
  let launch_size = DispatchRaysDimensions();
  let current_coord = vec2i32(launch_id.xy);
  let pixel_center = vec2f32(current_coord) + vec2f32(0.5, 0.5f);
  let current_uv = pixel_center / launch_size.xy;

  let scene = *push_constant.gpu_scene;

  let normal_roughness =
    push_constant.normal_roughness_gbuffer.get().Load(vec3u32(current_coord, 0));
  let normal = normal_roughness.xyz * 2.0f - 1.0f;
  let roughness = normal_roughness.w;
  let depth = push_constant.depth_gbuffer.get().Load(vec3u32(current_coord, 0)).x;

  let camera_data = scene.camera_data;
  let inv_proj_view_mat = camera_data.inv_proj_view_mat;
  let world_position = world_position_from_depth(current_uv, depth, inv_proj_view_mat);
  let wo = normalize(camera_data.position.xyz - world_position);

  var ray_desc : RayDesc;
  ray_desc.Origin = world_position + push_constant.trace_normal_bias * normal;
  ray_desc.TMin   = 0.001;
  ray_desc.TMax   = 10000.0;

  let flags = RAY_FLAG_FORCE_OPAQUE;

  var payload : Payload;
  payload.irradiance   = vec3f32(0, 0, 0);
  payload.hit_distance = -1;

  if (roughness < MIRROR_REFLECTIONS_ROUGHNESS_THRESHOLD)
  {
    ray_desc.Direction = reflect(-wo, normal.xyz);
    TraceRay(scene.get_tlas(), flags, 0xff, 0, 0, 0, ray_desc, payload);
  } else
  {
    let rng_val = next_sample(current_coord) * push_constant.lobe_trim;
    let wh_pdf = importance_sample_ggx(rng_val, normal, roughness);

    ray_desc.Direction = reflect(-wo, wh_pdf.xyz);
    TraceRay(scene.get_tlas(), flags, 0xff, 0, 0, 0, ray_desc, payload);
  }

  push_constant.output_texture.get()[current_coord] =
    vec4f32(payload.irradiance, payload.hit_distance);
}

[shader("miss")] void rmiss_main(inout Payload payload)
{
  let env_map = push_constant.gpu_scene.get_env_map();
  payload.irradiance = env_map.sample_by_direction(WorldRayDirection());
}

vec3f32 evaluate_punctual_light(
  GPULightInstance light_instance,
  RaytracingAccelerationStructure tlas,
  vec3f32 wo,
  vec3f32 surface_position,
  f32 normal_bias,
  MaterialInstance material_instance)
{
  let ray_sample = sample_light(light_instance, surface_position);
  let visibility = query_visibility(
    tlas,
    surface_position + normal_bias * material_instance.normal,
    ray_sample.direction,
    ray_sample.distance);

  return evaluate_normalized_brdf(wo, ray_sample.direction, material_instance) *
         ray_sample.radiance * visibility;
}

[shader("closesthit")] void rchit_main(inout Payload payload, in BuiltInTriangleIntersectionAttributes attribs)
{
  let barycentrics = vec3f32(
    1.0f - attribs.barycentrics.x - attribs.barycentrics.y,
    attribs.barycentrics.x,
    attribs.barycentrics.y);
  let scene = *push_constant.gpu_scene;

  let mesh_geometry_id = MeshGeometryID::New(InstanceID(), GeometryIndex());

  let vertex_data = scene.get_vertex_data(mesh_geometry_id, PrimitiveIndex(), barycentrics);

  let tbn_matrix = mat3_from_columns(
    vertex_data.world_tangent, vertex_data.world_bitangent, normalize(vertex_data.world_normal));
  let material_instance =
    scene.get_material_instance(vertex_data.material_index, vertex_data.tex_coord, tbn_matrix);

  let wo = -WorldRayDirection();

  var irradiance = vec3f32(0.0f, 0.0f, 0.0f);
  for (var light_index = 0u; light_index < scene.light_count; light_index++)
  {
    irradiance += evaluate_punctual_light(
      scene.get_light_instance(light_index),
      scene.get_tlas(),
      wo,
      vertex_data.world_position,
      push_constant.trace_normal_bias,
      material_instance);
  }

  payload.irradiance   = irradiance;
  payload.hit_distance = RayTCurrent();
}
