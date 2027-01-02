#ifndef SOULSL_BRDF_HLSL
#define SOULSL_BRDF_HLSL

#include "soul.slangh"
#include "utils/math.hlsl"
#include "utils/constant.hlsl"
#include "type.shared.hlsl"

f32 ndf_trowbridgre_reitz_ggx(vec3f32 n, vec3f32 h, f32 roughness)
{
  let a = roughness * roughness;
  let a2 = a * a;
  let n_dot_h = max(dot(n, h), 0.0);
  let n_dot_h2 = n_dot_h * n_dot_h;

  let num = a2;
  var denom = (n_dot_h2 * (a2 - 1.0) + 1.0);
  denom     = M_PI * denom * denom;

  return num / denom;
}

f32 geometry_schlick_ggx(f32 n_dot_v, f32 roughness)
{
  let r = (roughness + 1.0);
  let k = (r * r) / 8.0;

  let num = n_dot_v;
  let denom = n_dot_v * (1.0 - k) + k;

  return num / denom;
}

f32 geometry_smith(vec3f32 n, vec3f32 wo, vec3f32 wi, f32 roughness)
{
  let n_dot_wo = max(dot(n, wo), 0.0);
  let n_dot_wi = max(dot(n, wi), 0.0);
  let ggx_wo = geometry_schlick_ggx(n_dot_wo, roughness);
  let ggx_wi = geometry_schlick_ggx(n_dot_wi, roughness);
  return ggx_wo * ggx_wi;
}

vec3f32 fresnel_schlick(f32 cos_theta, vec3f32 fresnel_base)
{
  return fresnel_base + (1.0 - fresnel_base) * pow(saturate(1.0f - cos_theta), 5.0);
}

vec3f32 fresnel_schlick_roughness(f32 cos_theta, vec3f32 fresnel_base, f32 roughness)
{
  let a = 1.0 - roughness;
  return fresnel_base + (max(vec3f32(a, a, a), fresnel_base) - fresnel_base) * pow(saturate(1.0 - cos_theta), 5.0);
}

vec4f32 importance_sample_ggx(vec2f32 rng_val, vec3f32 normal, f32 roughness)
{
    let a = roughness * roughness;
    let m2 = a * a;

    let phi = 2.0f * M_PI * rng_val.x;
    let cos_theta = sqrt((1.0f - rng_val.y) / (1.0f + (m2 - 1.0f) * rng_val.y));
    let sin_theta = sqrt(1.0f - cos_theta * cos_theta);

    // from spherical coordinates to cartesian coordinates - halfway vector
    var H : vec3f32;
    H.x = cos(phi) * sin_theta;
    H.y = sin(phi) * sin_theta;
    H.z = cos_theta;

    let d = (cos_theta * m2 - cos_theta) * cos_theta + 1;
    let D = m2 / (M_PI * d * d);

    let pdf = D * cos_theta;

    // from tangent-space H vector to world-space sample vector
    let up = abs(normal.z) < 0.999f ? vec3f32(0.0f, 0.0f, 1.0f) : vec3f32(1.0f, 0.0f, 0.0f);
    let tangent = normalize(cross(up, normal));
    let bitangent = cross(normal, tangent);

    let sample_vec = tangent * H.x + bitangent * H.y + normal * H.z;
    return vec4f32(normalize(sample_vec), pdf);
}

vec3f32 evaluate_brdf(
  vec3f32 wo, vec3f32 wi, vec3f32 n, vec3f32 albedo, f32 metallic, f32 roughness, vec3f32 fresnel_base)
{
  let h = normalize(wi + wo);

  let ndf_val = ndf_trowbridgre_reitz_ggx(n, h, roughness);
  let g_val = geometry_smith(n, wo, wi, roughness);
  let f_val = fresnel_schlick(max(dot(h, wo), 0.0), fresnel_base);
  let num = ndf_val * g_val * f_val;
  let denom = 4.0f * max(dot(n, wo), 0.0) * max(dot(n, wi), 0.0);
  let specular = denom > 0.0001 ? num / denom : 0.0;

  let ks = f_val;
  var kd = vec3f32(1.0, 1.0, 1.0) - ks;
  kd *= 1.0 - metallic;
  let diffuse = kd * (albedo / M_PI);

  return diffuse + specular;
}

vec3f32 evaluate_normalized_brdf(vec3f32 wo, vec3f32 wi, MaterialInstance mi)
{
  let n_dot_wi = max(dot(mi.normal, wi), 0.0);
  let albedo = mi.albedo.xyz;
  let metallic = mi.metallic;
  let roughness = mi.roughness;
  let fresnel_base = lerp(vec3f32(0.04f, 0.04f, 0.04f), albedo, metallic);

  return evaluate_brdf(wo, wi, mi.normal, albedo, metallic, roughness, fresnel_base) * n_dot_wi;
}

#endif // SOULSL_BRDF_HLSL
