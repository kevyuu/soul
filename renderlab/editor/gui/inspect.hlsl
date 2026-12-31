#include "soul.slangh"
#include "editor/gui/inspect.shared.hlsl"

[[vk::push_constant]] InspectPC pc;

float4 sample_source(InspectSource src, float2 uv, out uint integer)
{
  let size = uint2(src.width, src.height);
  let pixel = min(uint2(saturate(uv) * size), size - 1);
  integer = 0;
  if ((src.flags & INSPECT_UINT) != 0)
  {
    integer = src.uint_texture.get().Load(int3(pixel, src.mip));
    let hash = integer * 2654435761u;
    return float4(float3(hash & 255, (hash >> 8) & 255, (hash >> 16) & 255) / 255.0, 1);
  }
  if ((src.flags & INSPECT_ARRAY) != 0)
    return src.array_texture.get().Load(int4(pixel, src.layer, src.mip));
  return src.texture.get().Load(int3(pixel, src.mip));
}

static let glyphs : uint[] = {
  0x6999996, 0x2622227, 0x691248f, 0xe11611e, 0x1359f11,
  0xf88e11e, 0x688e996, 0xf112244, 0x6996996, 0x6997116,
  0x0000066, 0x000f000, 0x0000000, 0xf88e88f, 0x0027200, 0x6922202
};
static let powers : uint[] = {1,10,100,1000,10000,100000,1000000,10000000,100000000,1000000000};

uint digit(float value, uint pos)
{
  if (!isfinite(value)) return 15;
  if (pos == 0) return value < 0 ? 11 : 12;
  let v = abs(value);
  if (v >= 9999.999 || (v != 0 && v < .0001))
  {
    var e = (int)floor(log10(v));
    var mantissa = (uint)round(pow(10.0, log10(v) - e) * 10000);
    if (mantissa >= 100000) { mantissa = 10000; ++e; }
    if (pos == 7) return 13;
    if (pos == 8) return e < 0 ? 11 : 14;
    if (pos >= 9) return pos < 11 ? (abs(e) / powers[10 - min(pos,10u)]) % 10 : 12;
    if (pos == 2) return 10;
    return (mantissa / powers[pos == 1 ? 4 : 6 - pos]) % 10;
  }
  let scaled = (uint)round(v * 100000);
  if (pos == 5) return 10;
  if (pos == 11) return 12;
  let divisor = powers[pos < 5 ? 9 - pos : 10 - pos];
  return pos < 4 && scaled < divisor ? 12 : (scaled / divisor) % 10;
}

float3 read_value(uint2 p, InspectSource src)
{
  var integer : uint;
  let value = sample_source(src, float2(pc.probe_x, pc.probe_y), integer);
  let component = p.x / 120;
  let pos = (p.x / 10) % 12;
  var glyph = 12u;
  if ((src.flags & INSPECT_UINT) != 0)
  {
    if (component == 0 && pos < 10)
      glyph = (integer / powers[9 - pos]) % 10;
  }
  else if ((src.flags & INSPECT_MONO) == 0 || component == 0)
    glyph = digit(value[component], pos);

  let x = (p.x % 10) / 2;
  let y = p.y / 2;
  let colors : float3[] = {float3(1,.47,.5),float3(.4,.9,.6),float3(.43,.7,1),float3(.93,.94,.99)};
  if (x < 4 && y >= 1 && y <= 7 && ((glyphs[glyph] >> ((7-y)*4+3-x)) & 1) != 0)
    return colors[component];
  return float3(.098,.106,.129);
}

[numthreads(8,8,1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  let p = id.xy;
  if (p.x < READOUT_WIDTH && p.y < (pc.split < 1 ? 2u : 1u) * READOUT_HEIGHT)
  {
    var result : float3;
    if (p.y < READOUT_HEIGHT) result = read_value(p, pc.a);
    else result = read_value(p - uint2(0, READOUT_HEIGHT), pc.b);
    pc.readout.get()[p] = float4(result,1);
  }
  if (p.x >= pc.width || p.y >= pc.height) return;
  let screen = (float2(p) + .5) / float2(pc.width,pc.height);
  let uv = float2(pc.left,pc.top) + screen * pc.scale;
  var raw : float4;
  var integer : uint;
  var flags : uint;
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
  var rgb = raw.rgb;
  if ((flags & INSPECT_MONO) != 0) rgb = raw.rrr;
  if ((flags & INSPECT_DEPTH) != 0) rgb = 1 - raw.rrr;
  if (pc.channel != 0) rgb = raw[pc.channel - 1].xxx;
  if (any(!isfinite(rgb))) rgb = float3(1,0,1);
  else rgb = saturate(rgb * pc.gain);
  pc.preview.get()[p] = float4(rgb,1);
}
