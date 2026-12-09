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
// (Wet earth-brown, as her coat's wet mud (mud_tint.hlsl): near-black peat was lost against wet grass and shade.)
float3 peat = float3(0.060, 0.046, 0.032);
float3 clay = float3(0.150, 0.115, 0.080);
float3 col = lerp(peat, clay, saturate(R * 0.8 + (n - 0.5) * 0.5));
col = lerp(col, col * 1.8 + float3(0.02, 0.015, 0.0), step(0.93, grit) * 0.6);
float rough = lerp(0.45, 0.72, n); // (wet but not glassy: at 0.12-0.38 the sun lit them pale, like pebbles)
rough = lerp(rough, 0.65, step(0.93, grit));
return float4(col, rough);
