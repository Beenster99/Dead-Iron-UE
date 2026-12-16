// Mud that has gathered (M_MudLump, Tools/ue_build_mud.py; Docs/Mud.md): the lumps packed in her treads and caked
// inside her arches (Mud/DIMudClumps). One custom-node body.
// In: P the pixel's place on the mesh (cm, the mesh is 100 cm across before the lump's own scale),
//     R the instance's own random (0..1). Out: rgb colour, a roughness.
// Packed earth, not the flung wet peat (flung.hlsl): squeezed out, its skin drying, so browner and lighter than a
// fresh clod; each lump its own shade, wet darker patches, grit and straw. (15 Dec 2026, Si-Beast round 20: lumps
// in M_MudFlung's near-black peat could not be seen in the dark tread grooves or the shadow under the arch.)
float3 q = P * 0.09 + R * 23.0;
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
float grit = frac(sin(dot(floor(P * 0.5 + R * 7.0), float3(39.3, 11.1, 73.7))) * 9431.7);
// Wet packed clay to its drying skin (her coat's own wet and dry mud, stuck.hlsl / mud_tint.hlsl).
// (Round 23: at 0.18 dry they read as pale cream pebbles; now her coat's own browns, mostly wet.)
// (Round 28: lit by the estate's sun these read pale tan beside her tyres' rubber; the person wants a tyre's mud
// "Dark & wet". As dark as her tyres' wet coat now (mud_tint.hlsl), glinting.)
// (Round 34: in the sun, at 0.24 rough, the lumps caught the sky and read as pale stones: darker, a duller sheen.)
// (Round 36: these read as glossy olive pebbles: warmer brown, a broken matt-wet skin rather than a polish.)
float3 wetCol = float3(0.03, 0.02, 0.011);
float3 dryCol = float3(0.065, 0.045, 0.026);
// (Round 25: lit, the drier lumps still read as pale plaster: mostly wet, only a skin drying in patches.)
float dry = saturate(R * 0.12 + (n - 0.62) * 0.7);
float3 col = lerp(wetCol, dryCol, dry);
col = lerp(col, float3(0.05, 0.04, 0.026), step(0.97, grit) * 0.5); // (grit; round 35's pale straw specks read as spotted stone)
col = lerp(col, col * 0.6, step(grit, 0.05));                      // (stones)
float rough = lerp(lerp(0.5, 0.7, n), 0.92, dry); // (wet patches glint: wet mud, not stone)
return float4(col, rough);
