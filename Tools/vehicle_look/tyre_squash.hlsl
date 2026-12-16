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
// How a real tyre gives (16 Dec 2026, the person: a let-down tyre "does not bow out or deform like a deflated
// tyre it just sinks into the ground"). Its tread band is a stiff belt: it doesn't get cut flat, it is pushed up
// towards the hub where it meets the ground, keeping its lugs and its thickness, so its face lies on the ground
// over the contact patch. What gives is the sidewall between the band and the bead: it is shortened by as much
// as the band rose, and since the rubber can't get shorter it folds outward, most at mid wall and most where the
// band was pushed furthest. Only near the rim (a flat tyre) does the band itself start to crush.
//
// Each vertex moves along its own spoke (the line out from the axle through it), and every vertex on one spoke
// keeps its order (the map along a spoke is piecewise linear with every slope above zero), so no two vertices
// cross and no faces fold onto each other (nothing to fight in the depth buffer). The band's face on a spoke at
// angle t from straight down lands at (Radius - Defl) / cos t from the axle, which is on the ground's plane, and
// a smooth maximum (never below the exact value, so never into the ground) rounds the patch's leading and
// trailing edges. The bead (the inner 55% of the radius) doesn't move, nor does anything above the hub.
float3 offset = float3(0.0, 0.0, 0.0);
float R = TyreDown.w;
if (R > 1.0 && Defl > 0.01)
{
    float3 dn = float3(TyreDown.x, TyreDown.y, TyreDown.z);
    float3 ax = float3(TyreAxle.x, TyreAxle.y, TyreAxle.z);
    float hw = max(TyreAxle.w, 1.0);
    float h = dot(Rel, dn);
    float a = dot(Rel, ax);
    float3 radial = Rel - ax * a;
    float rho = length(radial);
    float rb = 0.55 * R;              // the bead
    float L = R - rb;                 // the section's height
    float tb = 0.25 * L;              // the tread band's depth
    float rband = R - tb;             // where the band meets the sidewall
    float Ls = rband - rb;            // the sidewall's height
    float D = min(Defl, 0.9 * L);     // (never past its rim)
    if (h > 0.0 && rho > rb)
    {
        float c = h / rho;
        float plane = R - D;
        float top = max(R, rho);      // (a lug standing proud of the given radius is the top of its spoke)
        float k = max(0.1 * D, 0.05);
        float raw = top - plane / max(c, 0.001);
        float d = raw / k > 60.0 ? raw : k * log(exp(max(raw / k, -60.0)) + 1.0);
        d = min(d, top - plane);
        // The sidewall takes the rise until it is nearly folded flat; then the band crushes.
        float cap = 0.92 * Ls;
        float kk = 0.03 * L;
        float ds = max(d - kk * log(exp(min((d - cap) / kk, 60.0)) + 1.0), 0.0);
        if ((d - cap) / kk > 60.0) ds = cap;
        float db = d - ds;
        float moved = rho;
        if (rho <= rband) moved = rb + (rho - rb) * (Ls - ds) / Ls;
        else moved = (rband - ds) + (rho - rband) * ((top - rband) - db) / (top - rband);
        offset = radial * ((moved - rho) / rho);

        // The sidewalls fold out: most at mid wall, none at the bead or the band, as much as the band rose there.
        float u = saturate((rho - rb) / Ls);
        float bell = 4.0 * u * (1.0 - u);
        float w = saturate(d / D);
        float side = saturate((abs(a) / hw - 0.2) / 0.5);
        float s = a >= 0.0 ? 1.0 : -1.0;
        offset = offset + ax * (s * Bulge * side * bell * w);
    }
}
return offset;
