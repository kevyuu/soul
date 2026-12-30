#include "soul.slangh"
#include "render_nodes/common/color.hlsl"
#include "render_nodes/common/misc.hlsl"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/taa/taa.shared.hlsl"

#include "scene.hlsl"

[[vk::push_constant]] TaaPC push_constant;

static const f32 MAX_FP16 = 65504.0f;
vec3f32 sanitize_hdr(vec3f32 color, vec3f32 fallback)
{
  if (any(!isfinite(color)))
  {
    color = fallback;
  }
  return clamp(color, vec3f32(0.0f, 0.0f, 0.0f), vec3f32(MAX_FP16, MAX_FP16, MAX_FP16));
}

f32 max3(vec3f32 x)
{
  return max(x.x, max(x.y, x.z));
}

vec3f32 tonemap(vec3f32 x)
{
  x = max(x, vec3f32(0.0f, 0.0f, 0.0f));
  return x / (1.0f + max3(x));
}

vec3f32 inverse_tonemap(vec3f32 x)
{
  x = max(x, vec3f32(0.0f, 0.0f, 0.0f));
  // 1e-4f keeps max HDR <= ~10000, safely below RGBA16F max (65504.0)
  return x / max(1.0f - max3(x), 1e-4f);
}

vec4f32 sample_color(Texture2D texture, SamplerState sampler, vec2f32 uv)
{
  vec4f32 color = texture.SampleLevel(sampler, uv, 0);
  vec3f32 safe_color = sanitize_hdr(color.rgb, vec3f32(0.0, 0.0, 0.0));
  return vec4f32(RGB_to_YCoCg(tonemap(safe_color.rgb)), color.a);
}

vec3f32 resolve_color(vec3f32 ycocg)
{
  vec3f32 rgb = clamp(YCoCg_to_RGB(ycocg), vec3f32(0.0f, 0.0f, 0.0f), vec3f32(1.0f - 1e-4f, 1.0f - 1e-4f, 1.0f - 1e-4f));
  return inverse_tonemap(rgb);
}

vec3f32 find_closest_fragment_3x3(vec2f32 uv, SamplerState sampler, vec2f32 texel_uv_size)
{
  Texture2D depth_texture = get_texture_2d(push_constant.depth_gbuffer);

  vec2f32 dd = abs(texel_uv_size);
  vec2f32 du = vec2f32(dd.x, 0.0);
  vec2f32 dv = vec2f32(0.0, dd.y);

  vec3f32 dtl = vec3f32(-1, -1, depth_texture.SampleLevel(sampler, uv - dv - du, 0).x);
  vec3f32 dtc = vec3f32(0, -1, depth_texture.SampleLevel(sampler, uv - dv, 0).x);
  vec3f32 dtr = vec3f32(1, -1, depth_texture.SampleLevel(sampler, uv - dv + du, 0).x);

  vec3f32 dml = vec3f32(-1, 0, depth_texture.SampleLevel(sampler, uv - du, 0).x);
  vec3f32 dmc = vec3f32(0, 0, depth_texture.SampleLevel(sampler, uv, 0).x);
  vec3f32 dmr = vec3f32(1, 0, depth_texture.SampleLevel(sampler, uv + du, 0).x);

  vec3f32 dbl = vec3f32(-1, 1, depth_texture.SampleLevel(sampler, uv + dv - du, 0).x);
  vec3f32 dbc = vec3f32(0, 1, depth_texture.SampleLevel(sampler, uv + dv, 0).x);
  vec3f32 dbr = vec3f32(1, 1, depth_texture.SampleLevel(sampler, uv + dv + du, 0).x);

  vec3f32 dmin = dtl;
  if (dmin.z > dtc.z) dmin = dtc;
  if (dmin.z > dtr.z) dmin = dtr;
  if (dmin.z > dml.z) dmin = dml;
  if (dmin.z > dmc.z) dmin = dmc;
  if (dmin.z > dmr.z) dmin = dmr;
  if (dmin.z > dbl.z) dmin = dbl;
  if (dmin.z > dbc.z) dmin = dbc;
  if (dmin.z > dbr.z) dmin = dbr;

  return vec3f32(uv + dd.xy * dmin.xy, dmin.z);
}

vec3f32 temporal_integrate(
  vec2f32 uv, vec2f32 jitter, vec2f32 motion, f32 depth, SamplerState sampler, vec2f32 texel_uv_size)
{
  Texture2D current_color_texture = get_texture_2d(push_constant.current_color_texture);
  Texture2D history_color_texture = get_texture_2d(push_constant.history_color_texture);

  const vec2f32 current_uv = uv + jitter;
  const vec2f32 history_uv = uv + motion;

  if (push_constant.history_valid == 0 || any(history_uv <= 0.0) || any(history_uv >= 1.0))
  {
    return sanitize_hdr(current_color_texture.SampleLevel(sampler, current_uv, 0).rgb, vec3f32(0.0, 0.0, 0.0));
  }

  vec4f32 color         = sample_color(current_color_texture, sampler, current_uv);
  vec4f32 history_color = sample_color(history_color_texture, sampler, history_uv);

  vec2f32 du  = vec2f32(texel_uv_size.x, 0.0);
  vec2f32 dv  = vec2f32(0.0, texel_uv_size.y);
  vec4f32 ctl = sample_color(current_color_texture, sampler, current_uv - dv - du);
  vec4f32 ctc = sample_color(current_color_texture, sampler, current_uv - dv);
  vec4f32 ctr = sample_color(current_color_texture, sampler, current_uv - dv + du);
  vec4f32 cml = sample_color(current_color_texture, sampler, current_uv - du);
  vec4f32 cmc = sample_color(current_color_texture, sampler, current_uv);
  vec4f32 cmr = sample_color(current_color_texture, sampler, current_uv + du);
  vec4f32 cbl = sample_color(current_color_texture, sampler, current_uv + dv - du);
  vec4f32 cbc = sample_color(current_color_texture, sampler, current_uv + dv);
  vec4f32 cbr = sample_color(current_color_texture, sampler, current_uv + dv + du);
  vec4f32 cmin =
    min(ctl, min(ctc, min(ctr, min(cml, min(cmc, min(cmr, min(cbl, min(cbc, cbr))))))));
  vec4f32 cmax =
    max(ctl, max(ctc, max(ctr, max(cml, max(cmc, max(cmr, max(cbl, max(cbc, cbr))))))));

  vec4f32 cavg = (ctl + ctc + ctr + cml + cmc + cmr + cbl + cbc + cbr) / 9.0;

  history_color.xyz = clip_aabb(cmin.xyz, cmax.xyz, history_color.xyz);

  if (push_constant.sharpness > 0)
  {
    vec3f32 neighbors = (ctc.xyz + cbc.xyz + cml.xyz + cmr.xyz) * 0.25f;
    vec3f32 sharpened = color.xyz + (color.xyz - neighbors) * push_constant.sharpness;
    color.xyz = clamp(sharpened, cmin.xyz, cmax.xyz);
  }

  const f32 current_luma = color.r;
  const f32 history_luma = history_color.r;

  const f32 unbiased_diff =
    abs(current_luma - history_luma) / max(current_luma, max(history_luma, 0.2));
  const f32 unbiased_weight     = saturate(1.0 - unbiased_diff);
  const f32 unbiased_weight_sqr = unbiased_weight * unbiased_weight;
  const f32 k_feedback =
    lerp(push_constant.feedback_min, push_constant.feedback_max, unbiased_weight_sqr);

  const vec3f32 ldr_output = lerp(color.xyz, history_color.xyz, k_feedback);
  const vec3f32 hdr_output = resolve_color(ldr_output);
  return hdr_output;
}

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  const GPUScene scene = get_buffer<GPUScene>(push_constant.gpu_scene_buffer, 0);

  Texture2D depth_texture        = get_texture_2d(push_constant.depth_gbuffer);
  Texture2D motion_curve_gbuffer = get_texture_2d(push_constant.motion_curve_gbuffer);

  RWTexture2D<vec4f32> output_texture = get_rw_texture_2d_vec4f32(push_constant.output_texture);

  const vec2i32 texel_id = sv.global_id.xy;
  const vec3i32 load_id  = vec3i32(texel_id, 0);

  const vec2f32 image_dim     = vec2f32(get_texture_dimension(motion_curve_gbuffer));
  const vec2f32 texel_uv_size = vec2f32(1.0f, 1.0f) / image_dim;
  const vec2f32 pixel_center  = vec2f32(texel_id) + vec2f32(0.5f, 0.5f);
  const vec2f32 uv            = pixel_center / vec2f32(image_dim);
  const vec2f32 unjittered_uv = uv + scene.camera_data.jitter;
  if (any(texel_id >= vec2i32(image_dim)))
    return;

  SamplerState linear_clamp_sampler = scene.get_linear_clamp_sampler();
  SamplerState nearest_clamp_sampler = scene.get_nearest_clamp_sampler();

  vec2f32 motion;
  f32 depth;
  if (push_constant.dilation_enable != 0)
  {
    vec3f32 closest_fragment =
      find_closest_fragment_3x3(unjittered_uv, scene.get_nearest_clamp_sampler(), texel_uv_size);
    motion                   = motion_curve_gbuffer.SampleLevel(nearest_clamp_sampler, closest_fragment.xy, 0).xy;
    depth                    = closest_fragment.z;
  } else
  {
    motion = motion_curve_gbuffer.SampleLevel(nearest_clamp_sampler, unjittered_uv, 0).xy;
    depth  = depth_texture.SampleLevel(nearest_clamp_sampler, unjittered_uv, 0).x;
  }
  vec2f32 unjittered_motion = scene.unjittered_motion(unjittered_uv, depth, motion);

  vec3f32 output = temporal_integrate(uv, scene.camera_data.jitter, unjittered_motion, depth, linear_clamp_sampler, texel_uv_size);

  if (any(isnan(output)) || any(isinf(output)))
    output = vec3f32(0.0f, 0.0f, 0.0f);

  output_texture[texel_id] = vec4f32(output, 1.0f);
}

// ------------------------------------------------------------------
