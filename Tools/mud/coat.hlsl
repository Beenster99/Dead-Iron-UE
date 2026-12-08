// Where a pixel of a truck's part reads her mud coat (Docs/Mud.md). One custom-node body, made into a
// node by Tools/mud/mud_nodes.py; SimTest/Mud compiles it as C++ and checks it against
// Source/DeadIron/Sim/Mud/MudBody.h's MudCoatLayout (keep the two the same).
//
// In:  P      the pixel's place in the part's own frame (cm, LocalPosition)
//      Nl     its normal in the part's own frame
//      Cx, Cy her x (across) and z (along) as covectors of the part's frame, giving 0..1 across her
//             coat box: a = dot(C.xyz, P) - C.w (custom primitive data 25-28 and 29-32, UDIMudSubsystem)
//      Plane  her up and ground line (the wet marks' WetPlane, 10-13): height above it in cm
//      Tile   her tile of the atlas, 1..8 (33); 0: no coat; over 16 a wheel (below)
//      H      her coat box's height (cm, 34)
// Out: x, y the texel in the atlas (0..1), z 1 where she has a coat, w the face (0..5; 6 a wheel).
// (One-component swizzles only, so the test's shim can run it.)
//== COAT
float3 cx = float3(Cx.x, Cx.y, Cx.z);
float3 cy = float3(Cy.x, Cy.y, Cy.z);
float3 up = float3(Plane.x, Plane.y, Plane.z);
// A wheel (Tile 17 + 8 x (its tile - 1) + its slot): its own coat, turning with it, in its truck's wheel tile
// (her tile + 8), 64 rows a wheel: 0-23 its outer wall out from its hub (its rim's dish, then the wall),
// 24-39 its tread across (inner shoulder to outer), 40-63 its inner wall out from its hub; round it across
// the 512 columns. Cx its axle (unit, its part's frame), and its hub along it; Cy a line square to the axle
// that turns with it (unit), and its radius; H its tread's half width, + if its axle points out of her.
if (Tile > 16.5)
{
	float3 ax = normalize(cx);
	float3 rf = normalize(cy);
	float al = dot(ax, P) - Cx.w;
	float3 rad = P - ax * dot(ax, P);
	float r = length(rad);
	float R = max(Cy.w, 1.0);
	float hw = max(abs(H), 1.0);
	float o = H >= 0 ? al : -al;
	float ang = atan2(dot(rad, cross(ax, rf)), dot(rad, rf));
	float wu = frac(ang / 6.2831853);
	float s = 0;
	if (r > R * 0.9 && abs(o) < hw * 0.92) s = 24 + clamp(o / hw * 0.5 + 0.5, 0.02, 0.98) * 16;
	else if (o >= 0) s = clamp(r / R, 0.02, 0.98) * 24;
	else s = 40 + clamp(r / R, 0.02, 0.98) * 24;
	float wt = Tile - 17;
	float slot = wt - 8 * floor(wt / 8);
	float tw = floor(wt / 8) + 8;
	float wrow = floor(tw / 4);
	float wcol = tw - 4 * wrow;
	return float4((wcol + wu) / 4, (wrow + (slot * 64 + s) / 512) / 4, 1, 6);
}
if (Tile < 0.5 || dot(cx, cx) < 1e-14 || dot(cy, cy) < 1e-14 || dot(up, up) < 0.25) return float4(0, 0, 0, 0);
float ax = dot(cx, P) - Cx.w;
float az = dot(cy, P) - Cy.w;
float ay = (dot(up, P) - Plane.w) / max(H, 1.0);
float nx = dot(normalize(cx), Nl);
float ny = dot(normalize(up), Nl);
float nz = dot(normalize(cy), Nl);
float face = 0;
float layer = 0;
float a = 0;
float b = 0;
if (abs(nx) >= abs(ny) && abs(nx) >= abs(nz))
{
	face = nx < 0 ? 0 : 1;
	layer = (nx < 0 ? ax < 0.125 : ax > 0.875) ? 0 : 1;
	a = az;
	b = ay;
}
else if (abs(nz) >= abs(ny))
{
	face = nz < 0 ? 2 : 3;
	layer = clamp(floor(3 * az), 0, 2);
	a = ax;
	b = ay;
}
else
{
	face = ny > 0 ? 4 : 5;
	layer = ay > 0.55 ? 1 : 0;
	a = ax;
	b = az;
}
float x0 = 0;
float y0 = 0;
float w = 128;
float h = 96;
if (face < 1.5)
{
	x0 = face * 256;
	y0 = layer * 104;
	w = 256;
	h = 104;
}
else if (face < 3.5)
{
	x0 = layer * 170;
	y0 = 208 + (face - 2) * 104;
	w = 170;
	h = 104;
}
else
{
	x0 = ((face - 4) * 2 + layer) * 128;
	y0 = 416;
}
a = clamp(a, 0.5 / w, 1 - 0.5 / w);
b = clamp(b, 0.5 / h, 1 - 0.5 / h);
float u = (x0 + a * w) / 512;
float v = (y0 + b * h) / 512;
float t = Tile - 1;
float row = floor(t / 4);
float col = t - 4 * row;
return float4((col + u) / 4, (row + v) / 4, 1, face);
