// A scanned surface's detail over a bare kind (Docs/VehicleLook.md 'Scanned detail', Docs/Surfaces.md
// 'Scanned sets'): the body of a custom node in M_DIVehicle_Rubber and _Canvas (Tools/ue_build_vehicle_materials.py).
// The library's scanned set (/Game/Vehicles/Surfaces/T_<set>_C, _ARMH, _N) laid triplanar in the part's own
// frame (P, cm; N its unit normal there) at the scan's real size (Tile, metres), so a part needs no UVs and
// the detail stays put as it moves. Unreal-only (it samples textures), so it is not in bare.hlsl, which SimTest
// compiles as C++.
//   Mode 0: (colour ratio rgb, roughness ratio): the scan's light and dark over its own mean (its smallest mip),
//           so the part keeps its own colour and roughness on average and gains the scan's detail
//   Mode 1: (the bent normal with the scan's relief added, in the part's frame; 0)
// Amount 0 leaves the bare look as it was (bakelite, stickers, porcelain share the rubber's material).
float3 w = abs(N);
w = w * w * w * w;
w = w / max(w.x + w.y + w.z, 0.0001);
float s = 1.0 / max(Tile * 100.0, 1.0);
float2 ux = P.zy * s;
float2 uy = P.xz * s;
float2 uz = P.xy * s;
if (Mode < 0.5)
{
    float3 mc = Texture2DSampleLevel(C, CSampler, float2(0.5, 0.5), 14.0).rgb;
    float mr = Texture2DSampleLevel(A, ASampler, float2(0.5, 0.5), 14.0).g;
    float3 c = Texture2DSample(C, CSampler, ux).rgb * w.x + Texture2DSample(C, CSampler, uy).rgb * w.y
             + Texture2DSample(C, CSampler, uz).rgb * w.z;
    float r = Texture2DSample(A, ASampler, ux).g * w.x + Texture2DSample(A, ASampler, uy).g * w.y
            + Texture2DSample(A, ASampler, uz).g * w.z;
    float3 ratio = c / max(mc, float3(0.002, 0.002, 0.002));
    float rr = r / max(mr, 0.02);
    ratio = clamp(ratio, float3(0.2, 0.2, 0.2), float3(3.0, 3.0, 3.0));
    return float4(lerp(float3(1.0, 1.0, 1.0), ratio, Amount), lerp(1.0, clamp(rr, 0.3, 2.5), Amount));
}
// (DirectX normal maps, stored as BC5 x and y: z rebuilt; green flipped to the up-is-plus-v convention the
// whiteout blend is written for.)
float2 nx = Texture2DSample(Nm, NmSampler, ux).rg * 2.0 - 1.0;
float2 ny = Texture2DSample(Nm, NmSampler, uy).rg * 2.0 - 1.0;
float2 nz = Texture2DSample(Nm, NmSampler, uz).rg * 2.0 - 1.0;
nx.y = -nx.y;
ny.y = -ny.y;
nz.y = -nz.y;
float3 tx = float3(nx + N.zy, sqrt(saturate(1.0 - dot(nx, nx))) * N.x);
float3 ty = float3(ny + N.xz, sqrt(saturate(1.0 - dot(ny, ny))) * N.y);
float3 tz = float3(nz + N.xy, sqrt(saturate(1.0 - dot(nz, nz))) * N.z);
float3 sn = normalize(tx.zyx * w.x + ty.xzy * w.y + tz.xyz * w.z);
return float4(normalize(Bent + (sn - N) * Amount), 0.0);
