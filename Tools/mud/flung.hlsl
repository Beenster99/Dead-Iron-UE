// The flung mud's look (M_MudFlung, Tools/ue_build_mud.py; Docs/Mud.md). One custom-node body.
// In: P the pixel's place on the mesh (cm, the mesh is 100 cm across before the glob's own scale),
//     R the instance's own random (0..1). Out: rgb colour, a roughness.
// Wet peat and clay: dark and glossy, each glob its own shade, flecked with grit and bits of straw-coloured
// fibre; the wettest patches nearly mirror-smooth, the gritty bits dull.
float3 q = P * 0.06 + R * 17.0;
float3 i = floor(q);
float3 g = frac(q);
g = g * g * (3.0 - 2.0 * g);
float h000 = frac(sin(dot(i, float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h100 = frac(sin(dot(i + float3(1, 0, 0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h010 = frac(sin(dot(i + float3(0, 1, 0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h110 = frac(sin(dot(i + float3(1, 1, 0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h001 = frac(sin(dot(i + float3(0, 0, 1), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h101 = frac(sin(dot(i + float3(1, 0, 1), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h011 = frac(sin(dot(i + float3(0, 1, 1), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float h111 = frac(sin(dot(i + float3(1, 1, 1), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float n = lerp(lerp(lerp(h000, h100, g.x), lerp(h010, h110, g.x), g.y), lerp(lerp(h001, h101, g.x), lerp(h011, h111, g.x), g.y), g.z);
float grit = frac(sin(dot(floor(P * 0.35 + R * 5.0), float3(39.3, 11.1, 73.7))) * 9431.7);
// Wet earth-brown, as her coat's wet mud (mud_tint.hlsl). (14 Dec 2026, Si-Beast: at 0.06-0.15 with roughness
// 0.45-0.72 the clods read as pale, smooth stones: too light and the even sheen lit the whole round. Now darker, wet
// mud's own albedo, rough clay with a few wet glints only where the noise is high, so it reads as lumps of mud.)
float3 peat = float3(0.032, 0.024, 0.016);
float3 clay = float3(0.085, 0.064, 0.044);
float3 col = lerp(peat, clay, saturate(R * 0.7 + (n - 0.5) * 0.6));
col = lerp(col, col * 1.6 + float3(0.012, 0.009, 0.0), step(0.95, grit) * 0.5);
float glint = smoothstep(0.62, 0.8, n);
float rough = lerp(0.82, 0.4, glint);
rough = lerp(rough, 0.9, step(0.93, grit));
return float4(col, rough);
