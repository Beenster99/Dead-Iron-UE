// The tyre squash (Docs/VehicleLook.md): the body of a custom node on the rubber material's World
// Position Offset. Also compiled as C++ by SimTest/VehicleLook (with a float3/float4 shim), so keep
// to what both languages share: float, float3, float4, dot, length, log, exp, max, min, abs,
// saturate, if, ?:, and float literals written with a decimal point.
//
// Inputs (all world space, centimetres; ADITruck sets them per wheel as custom primitive data, and
// any other primitive drawn in rubber leaves them 0, so nothing moves):
//   Rel        the vertex less the wheel's hub (the part's pivot)
//   TyreDown   xyz: her down, unit; w: the tyre's radius
//   TyreAxle   xyz: the wheel's axle, unit; w: half the tyre's width
//   Defl       how far the tread is flattened below the drawn hub's circle (Flat + Sag)
//   Bulge      how far each lower sidewall pushes out
// Returns the offset for this vertex.
//
// The tread's bottom is drawn on the plane Radius - Defl below the hub by a smooth minimum of each
// vertex's depth and that plane's: strictly increasing in the depth, so no two vertices cross and no
// faces fold onto each other (nothing to fight in the depth buffer), and flat to a fraction of a
// millimetre across the contact patch.
float3 offset = float3(0.0, 0.0, 0.0);
float R = TyreDown.w;
if (R > 1.0 && (Defl > 0.01 || Bulge > 0.01))
{
    float3 dn = float3(TyreDown.x, TyreDown.y, TyreDown.z);
    float3 ax = float3(TyreAxle.x, TyreAxle.y, TyreAxle.z);
    float hw = max(TyreAxle.w, 1.0);
    float h = dot(Rel, dn);
    float a = dot(Rel, ax);
    float3 radial = Rel - ax * a;
    float rho = length(radial);

    // The contact patch.
    float plane = R - Defl;
    float k = max(0.1 * Defl, 0.05);
    float soft = plane - k * log(exp(min((plane - h) / k, 60.0)) + 1.0);
    if ((plane - h) / k > 60.0) soft = h;
    offset = dn * (soft - h);

    // The lower sidewalls, most at mid wall near the ground, none at the bead or the tread's crown.
    float bottom = saturate((h / R - 0.15) / 0.55);
    bottom = bottom * bottom;
    float side = saturate((abs(a) / hw - 0.5) / 0.4);
    float t = saturate((rho / R - 0.45) / 0.5);
    float bell = 4.0 * t * (1.0 - t);
    float s = a >= 0.0 ? 1.0 : -1.0;
    offset = offset + ax * (s * Bulge * side * bell * bottom);
}
return offset;
