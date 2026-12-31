#include "soul.slangh"
#include "render_nodes/common/brdf.hlsl"
#include "render_nodes/common/lighting.hlsl"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/deferred_shading/deferred_shading.shared.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"
#include "utils/constant.hlsl"
#include "utils/math.hlsl"

[[vk::push_constant]] DeferredShadingPC push_constant;

vec3f32 compute_indirect_diffuse_lighting(
  vec3f32 wo, vec3i32 load_index, MaterialInstance material_instance)
{
  let fresnel_base =
    lerp(vec3f32(0.04f, 0.04f, 0.04f), material_instance.albedo, material_instance.metallic);

  let diffuse_color = lerp(
    material_instance.albedo * (vec3f32(1.0f, 1.0f, 1.0f) - fresnel_base),
    vec3f32(0.0f, 0.0f, 0.0f),
    material_instance.metallic);

  let F = fresnel_schlick_roughness(
    max(dot(material_instance.normal, wo), 0.0), fresnel_base, material_instance.roughness);

  let kS = F;
  var kD = vec3f32(1.0, 1.0, 1.0) - kS;
  kD *= (1.0 - material_instance.metallic);

  let irradiance = push_constant.indirect_diffuse_texture.get().Load(load_index).rgb;
  let diffuse = irradiance * diffuse_color;
  return kD * diffuse;
}

vec3f32 compute_indirect_specular_lighting(
  vec3f32 wo, vec3i32 load_index, MaterialInstance material_instance, GPUScene scene)
{
  let brdf_lut_texture = *push_constant.brdf_lut_texture.get();
  let specular_radiance = push_constant.indirect_specular_texture.get().Load(load_index).rgb;
  let brdf_sampler = scene.get_nearest_clamp_sampler();

  let fresnel_base =
    lerp(vec3f32(0.04f, 0.04f, 0.04f), material_instance.albedo, material_instance.metallic);
  let F = fresnel_schlick_roughness(
    max(dot(material_instance.normal, wo), 0.0), fresnel_base, material_instance.roughness);

  let brdf_sample_coord =
    vec2f32(max(dot(material_instance.normal, wo), 0.0), material_instance.roughness);
  let brdf = brdf_lut_texture.SampleLevel(brdf_sampler, brdf_sample_coord, 0).xy;
  return specular_radiance * (F * brdf.x + brdf.y);
}

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let out_texture = *push_constant.output_texture.get();

  let texel_coord = vec2i32(sv.global_id.xy);
  let dimension = get_rw_texture_dimension(out_texture);
  let pixel_center = vec2f32(texel_coord) + vec2f32(0.5f, 0.5f);
  let uv_coord = pixel_center / vec2f32(dimension);

  let scene = *push_constant.gpu_scene;

  let light_visibility_texture = *push_constant.light_visibility_texture.get();

  let visiblity_dimension = get_texture_dimension(light_visibility_texture);
  let visibility_coord = vec3u32(vec2u32(uv_coord * visiblity_dimension), 0);

  let load_index = vec3i32(texel_coord, 0);

  let camera_data = scene.camera_data;
  let albedo_metallic = push_constant.albedo_metallic_texture.get().Load(load_index);
  let normal_roughness = push_constant.normal_roughness_texture.get().Load(load_index);

  let albedo = albedo_metallic.xyz;
  let metallic = albedo_metallic.w;
  let n = normal_roughness.xyz * 2.0 - 1.0;
  let roughness = normal_roughness.w;
  let emissive = push_constant.emissive_texture.get().Load(load_index).rgb;

  var material_instance : MaterialInstance;
  material_instance.albedo    = albedo;
  material_instance.metallic  = metallic;
  material_instance.roughness = roughness;
  material_instance.normal    = n;
  material_instance.emissive  = emissive;

  let ndc_depth = push_constant.depth_texture.get().Load(load_index).x;
  let inv_proj_view_mat = camera_data.inv_proj_view_mat;
  let world_position = world_position_from_depth(uv_coord, ndc_depth, inv_proj_view_mat);
  let wo = normalize(camera_data.position - world_position);

  var irradiance : vec3f32 = 0.0f;
  var visibility = 1.0f;
  var ao = 1.0f;
  var indirect_diffuse : vec3f32 = 0.0f;
  var indirect_specular : vec3f32 = 0.0f;

  if (ndc_depth != 1.0f)
  {
    if (any(material_instance.emissive != vec3f32(0, 0, 0)))
    {
      irradiance += material_instance.emissive;
    }
    else {
      visibility = light_visibility_texture.Load(visibility_coord).r;
      for (var light_index = 0u; light_index < scene.light_count; light_index++)
      {
        let light_instance = scene.get_light_instance(light_index);
        irradiance +=
          evaluate_irradiance_from_light(wo, world_position, light_instance, material_instance) *
          visibility;
      }
    }
    ao = push_constant.ao_texture.get().Load(load_index).r;

    indirect_diffuse = compute_indirect_diffuse_lighting(wo, load_index, material_instance) *
                       push_constant.indirect_diffuse_intensity;
    indirect_specular =
      compute_indirect_specular_lighting(wo, load_index, material_instance, scene) *
      push_constant.indirect_specular_intensity;

    // For now we use constant ambient term
    let ambient = (indirect_diffuse + indirect_specular) * ao;
    irradiance += ambient;
  } else
  {
    let env_map = scene.get_env_map();
    let ray = scene.camera_data.compute_ray_pinhole(texel_coord, dimension);
    irradiance = env_map.sample_by_direction(ray.Direction);
  }

  out_texture[texel_coord] = vec4f32(irradiance.xyz, 1.0f);
}
