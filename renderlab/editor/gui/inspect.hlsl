#include "soul.slangh"
#include "editor/gui/inspect.shared.hlsl"

[[vk::push_constant]] InspectPC pc;
SOULSL_SRV_BINDING Texture2DArray<float4> inspect_arrays[];

float4 sample_source(InspectSource src, float2 uv, out uint integer)
{
  uint2 size = uint2(src.width, src.height);
  uint2 pixel = min(uint2(saturate(uv) * size), size - 1);
  integer = 0;
  if ((src.flags & INSPECT_UINT) != 0)
  {
    integer = get_texture_2d_u32(src.texture_id).Load(int3(pixel, src.mip));
    uint hash = integer * 2654435761u;
    return float4(float3(hash & 255, (hash >> 8) & 255, (hash >> 16) & 255) / 255.0, 1);
  }
  if ((src.flags & INSPECT_ARRAY) != 0)
    return inspect_arrays[src.texture_id.id].Load(int4(pixel, src.layer, src.mip));
  return get_texture_2d(src.texture_id).Load(int3(pixel, src.mip));
}

static const uint glyphs[] = {
  0x6999996, 0x2622227, 0x691248f, 0xe11611e, 0x1359f11,
  0xf88e11e, 0x688e996, 0xf112244, 0x6996996, 0x6997116,
  0x0000066, 0x000f000, 0x0000000, 0xf88e88f, 0x0027200, 0x6922202
};
static const uint powers[] = {1,10,100,1000,10000,100000,1000000,10000000,100000000,1000000000};

uint digit(float value, uint pos)
{
  if (!isfinite(value)) return 15;
  if (pos == 0) return value < 0 ? 11 : 12;
  float v = abs(value);
  if (v >= 9999.999 || (v != 0 && v < .0001))
  {
    int e = (int)floor(log10(v));
    uint mantissa = (uint)round(pow(10.0, log10(v) - e) * 10000);
    if (mantissa >= 100000) { mantissa = 10000; ++e; }
    if (pos == 7) return 13;
    if (pos == 8) return e < 0 ? 11 : 14;
    if (pos >= 9) return pos < 11 ? (abs(e) / powers[10 - min(pos,10u)]) % 10 : 12;
    if (pos == 2) return 10;
    return (mantissa / powers[pos == 1 ? 4 : 6 - pos]) % 10;
  }
  uint scaled = (uint)round(v * 100000);
  if (pos == 5) return 10;
  if (pos == 11) return 12;
  uint divisor = powers[pos < 5 ? 9 - pos : 10 - pos];
  return pos < 4 && scaled < divisor ? 12 : (scaled / divisor) % 10;
}

float3 read_value(uint2 p, InspectSource src)
{
  uint integer;
  float4 value = sample_source(src, float2(pc.probe_x, pc.probe_y), integer);
  uint component = p.x / 120;
  uint pos = (p.x / 10) % 12;
  uint glyph = 12;
  if ((src.flags & INSPECT_UINT) != 0)
  {
    if (component == 0 && pos < 10)
      glyph = (integer / powers[9 - pos]) % 10;
  }
  else if ((src.flags & INSPECT_MONO) == 0 || component == 0)
    glyph = digit(value[component], pos);

  uint x = (p.x % 10) / 2;
  uint y = p.y / 2;
  const float3 colors[] = {float3(1,.47,.5),float3(.4,.9,.6),float3(.43,.7,1),float3(.93,.94,.99)};
  if (x < 4 && y >= 1 && y <= 7 && ((glyphs[glyph] >> ((7-y)*4+3-x)) & 1) != 0)
    return colors[component];
  return float3(.098,.106,.129);
}

[numthreads(8,8,1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  uint2 p = id.xy;
  if (p.x < READOUT_WIDTH && p.y < (pc.split < 1 ? 2u : 1u) * READOUT_HEIGHT)
  {
    float3 result;
    if (p.y < READOUT_HEIGHT) result = read_value(p, pc.a);
    else result = read_value(p - uint2(0, READOUT_HEIGHT), pc.b);
    get_rw_texture_2d_vec4f32(pc.readout)[p] = float4(result,1);
  }
  if (p.x >= pc.width || p.y >= pc.height) return;
  float2 screen = (float2(p) + .5) / float2(pc.width,pc.height);
  float2 uv = float2(pc.left,pc.top) + screen * pc.scale;
  float4 raw;
  uint integer, flags;
  if (screen.x < pc.split)
  {
    raw = sample_source(pc.a,uv,integer);
    flags = pc.a.flags;
  }
  else
  {
    raw = sample_source(pc.b,uv,integer);
    flags = pc.b.flags;
  }
  float3 rgb = raw.rgb;
  if ((flags & INSPECT_MONO) != 0) rgb = raw.rrr;
  if ((flags & INSPECT_DEPTH) != 0) rgb = 1 - raw.rrr;
  if (pc.channel != 0) rgb = raw[pc.channel - 1].xxx;
  if (any(!isfinite(rgb))) rgb = float3(1,0,1);
  else rgb = saturate(rgb * pc.gain);
  get_rw_texture_2d_vec4f32(pc.preview)[p] = float4(rgb,1);
}
