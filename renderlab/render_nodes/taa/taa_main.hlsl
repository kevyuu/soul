#include "soul.slangh"
#include "render_nodes/common/color.hlsl"
#include "render_nodes/common/misc.hlsl"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/taa/taa.shared.hlsl"

#include "scene.hlsl"

[[vk::push_constant]] TaaPC push_constant;

static let MAX_FP16 = 65504.0f;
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
  let color = texture.SampleLevel(sampler, uv, 0);
  let safe_color = sanitize_hdr(color.rgb, vec3f32(0.0, 0.0, 0.0));
  return vec4f32(RGB_to_YCoCg(tonemap(safe_color.rgb)), color.a);
}

vec3f32 resolve_color(vec3f32 ycocg)
{
  let rgb = clamp(
    YCoCg_to_RGB(ycocg),
    vec3f32(0.0f, 0.0f, 0.0f),
    vec3f32(1.0f - 1e-4f, 1.0f - 1e-4f, 1.0f - 1e-4f));
  return inverse_tonemap(rgb);
}

vec3f32 find_closest_fragment_3x3(vec2f32 uv, SamplerState sampler, vec2f32 texel_uv_size)
{
  let depth_texture = *push_constant.depth_gbuffer.get();

  let dd = abs(texel_uv_size);
  let du = vec2f32(dd.x, 0.0);
  let dv = vec2f32(0.0, dd.y);

  let dtl = vec3f32(-1, -1, depth_texture.SampleLevel(sampler, uv - dv - du, 0).x);
  let dtc = vec3f32(0, -1, depth_texture.SampleLevel(sampler, uv - dv, 0).x);
  let dtr = vec3f32(1, -1, depth_texture.SampleLevel(sampler, uv - dv + du, 0).x);

  let dml = vec3f32(-1, 0, depth_texture.SampleLevel(sampler, uv - du, 0).x);
  let dmc = vec3f32(0, 0, depth_texture.SampleLevel(sampler, uv, 0).x);
  let dmr = vec3f32(1, 0, depth_texture.SampleLevel(sampler, uv + du, 0).x);

  let dbl = vec3f32(-1, 1, depth_texture.SampleLevel(sampler, uv + dv - du, 0).x);
  let dbc = vec3f32(0, 1, depth_texture.SampleLevel(sampler, uv + dv, 0).x);
  let dbr = vec3f32(1, 1, depth_texture.SampleLevel(sampler, uv + dv + du, 0).x);

  var dmin = dtl;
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
  let current_color_texture = *push_constant.current_color_texture.get();
  let history_color_texture = *push_constant.history_color_texture.get();

  let current_uv = uv + jitter;
  let history_uv = uv + motion;

  if (push_constant.history_valid == 0 || any(history_uv <= 0.0) || any(history_uv >= 1.0))
  {
    return sanitize_hdr(current_color_texture.SampleLevel(sampler, current_uv, 0).rgb, vec3f32(0.0, 0.0, 0.0));
  }

  var color = sample_color(current_color_texture, sampler, current_uv);
  var history_color = sample_color(history_color_texture, sampler, history_uv);

  let du = vec2f32(texel_uv_size.x, 0.0);
  let dv = vec2f32(0.0, texel_uv_size.y);
  let ctl = sample_color(current_color_texture, sampler, current_uv - dv - du);
  let ctc = sample_color(current_color_texture, sampler, current_uv - dv);
  let ctr = sample_color(current_color_texture, sampler, current_uv - dv + du);
  let cml = sample_color(current_color_texture, sampler, current_uv - du);
  let cmc = sample_color(current_color_texture, sampler, current_uv);
  let cmr = sample_color(current_color_texture, sampler, current_uv + du);
  let cbl = sample_color(current_color_texture, sampler, current_uv + dv - du);
  let cbc = sample_color(current_color_texture, sampler, current_uv + dv);
  let cbr = sample_color(current_color_texture, sampler, current_uv + dv + du);
  let cmin = min(ctl, min(ctc, min(ctr, min(cml, min(cmc, min(cmr, min(cbl, min(cbc, cbr))))))));
  let cmax = max(ctl, max(ctc, max(ctr, max(cml, max(cmc, max(cmr, max(cbl, max(cbc, cbr))))))));

  history_color.xyz = clip_aabb(cmin.xyz, cmax.xyz, history_color.xyz);

  if (push_constant.sharpness > 0)
  {
    let neighbors = (ctc.xyz + cbc.xyz + cml.xyz + cmr.xyz) * 0.25f;
    let sharpened = color.xyz + (color.xyz - neighbors) * push_constant.sharpness;
    color.xyz = clamp(sharpened, cmin.xyz, cmax.xyz);
  }

  let current_luma = color.r;
  let history_luma = history_color.r;

  let unbiased_diff = abs(current_luma - history_luma) / max(current_luma, max(history_luma, 0.2));
  let unbiased_weight = saturate(1.0 - unbiased_diff);
  let unbiased_weight_sqr = unbiased_weight * unbiased_weight;
  let k_feedback =
    lerp(push_constant.feedback_min, push_constant.feedback_max, unbiased_weight_sqr);

  let ldr_output = lerp(color.xyz, history_color.xyz, k_feedback);
  return resolve_color(ldr_output);
}

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let scene = *push_constant.gpu_scene;

  let depth_texture = *push_constant.depth_gbuffer.get();
  let motion_curve_gbuffer = *push_constant.motion_curve_gbuffer.get();

  let texel_id = vec2i32(sv.global_id.xy);

  let image_dim = vec2f32(get_texture_dimension(motion_curve_gbuffer));
  let texel_uv_size = vec2f32(1.0f, 1.0f) / image_dim;
  let pixel_center = vec2f32(texel_id) + vec2f32(0.5f, 0.5f);
  let uv = pixel_center / vec2f32(image_dim);
  let unjittered_uv = uv + scene.camera_data.jitter;
  if (any(texel_id >= vec2i32(image_dim)))
    return;

  let linear_clamp_sampler = scene.get_linear_clamp_sampler();
  let nearest_clamp_sampler = scene.get_nearest_clamp_sampler();

  var motion : vec2f32;
  var depth : f32;
  if (push_constant.dilation_enable != 0)
  {
    let closest_fragment =
      find_closest_fragment_3x3(unjittered_uv, nearest_clamp_sampler, texel_uv_size);
    motion = motion_curve_gbuffer.SampleLevel(nearest_clamp_sampler, closest_fragment.xy, 0).xy;
    depth  = closest_fragment.z;
  } else
  {
    motion = motion_curve_gbuffer.SampleLevel(nearest_clamp_sampler, unjittered_uv, 0).xy;
    depth  = depth_texture.SampleLevel(nearest_clamp_sampler, unjittered_uv, 0).x;
  }
  let unjittered_motion = scene.unjittered_motion(unjittered_uv, depth, motion);

  var output = temporal_integrate(
    uv, scene.camera_data.jitter, unjittered_motion, depth, linear_clamp_sampler, texel_uv_size);

  if (any(isnan(output)) || any(isinf(output)))
    output = vec3f32(0.0f, 0.0f, 0.0f);

  push_constant.output_texture.get()[texel_id] = vec4f32(output, 1.0f);
}

// ------------------------------------------------------------------
