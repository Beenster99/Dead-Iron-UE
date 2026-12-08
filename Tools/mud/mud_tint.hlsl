// The mud's colour from Tools/mud/mud_look.hlsl's (cover, wet, thick, tone) (Docs/Mud.md, "The look").
// (Written to compile as C++ too (the retired SimTest/Mud/mud_look_test.cpp) through SimTest/VehicleLook/hlsl_shim.h: keep to what both
// languages share, as Tools/mud/mud_look.hlsl says.)
// In: Mud. Out: (rgb, roughness).
// The mud's colour and roughness from the MUD node's (cover, wet, thick, tone): peat to clay by tone,
// a pale dull crust where thin and dry, dark and caked where thick, near black and slick while wet.
float wet = Mud.y;
float thick = Mud.z;
float tone = Mud.w;
float3 thinC = lerp(float3(0.34, 0.28, 0.2), float3(0.24, 0.205, 0.16), tone);
float3 thickC = lerp(float3(0.2, 0.155, 0.11), float3(0.13, 0.105, 0.08), tone);
// (Pale only where thin AND dry: a wet film is soaked as dark as the thick mud under it; its edges pale as
// they dry first, not while fresh.)
float3 c = lerp(thinC, thickC, saturate(thick * 1.3 + wet * 0.8));
// (Wet: darker and glistening, but lumpy mud's sheen is broken up: at 0.18 rough and 0.36 as bright it was
// a mirror of the grey sky, and a caked tyre read pale grey, not brown.)
c = c * lerp(1.0, 0.5, wet);
float rough = lerp(lerp(0.86, 0.96, thick), 0.4 + 0.15 * (1.0 - thick), wet);
return float4(c.x, c.y, c.z, rough);
