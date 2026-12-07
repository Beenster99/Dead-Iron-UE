// M_DIRainField (Docs/Weather.md "Rain and snow"): the falling rain and snow, moved entirely on the
// graphics card. ADIWeatherFx gives it a fixed mesh of quads (one per drop: corners in UV0, the drop's
// own random numbers in UV1 and the vertex colour) and, each frame, the camera, the wind's and the
// fall's travel so far, and the look (Sim/Weather/Precip.h PrecipLook). Two custom-node bodies, split by
// Tools/ue_build_weather.py at the //== lines.
//
// Each drop has a fixed place in a box round the camera that wraps as the camera moves (so the drops
// stay put in the world and the camera moves through them), carried by the wind and its fall; it is
// drawn facing the camera, stretched along the way it moves against the camera (a streak), or round
// (a flake). The cover picture (FCoverGrid) is a texture of the height rain stops at in each 50 cm
// cell round the camera: a drop below it is not drawn, so rain stops at the roof's edge and stays out
// of the shed, the cabs and from under the trucks.
//== WPO
// In: WP (the vertex's world position, cm), UV (corner 0..1), Seed (UV1: x, y 0..1), Col (vertex colour:
// r the drop's height 0..1, g brightness, b fall speed, a its place in the count), Eye (camera, cm),
// Box (x half width, y below, z above, w nearest drawn: cm), Drift (wind's travel x, y and the fall's z,
// cm, wrapped by the C++), Vel (x, y wind cm/s, z fall cm/s), EyeVel (cm/s), Shape (x width cm, y width
// per cm away, z stretch s, w longest cm), Look (x count share, y snow 0..1, z swirl cm, w seconds),
// Cover (x cell cm, y cells across, z on), CoverTex.
float3 size = float3(2.0 * Box.x, 2.0 * Box.x, Box.y + Box.z);
float3 lo = Eye - float3(Box.x, Box.x, Box.y);
float3 gone = Eye - float3(0.0, 0.0, 100000.0);
// Past the count wanted now (lighter rain, the quality setting): not drawn.
if (Col.a > Look.x) return gone - WP;
// Fall speed in sixteenths (13/16 .. 19/16), so the C++ can wrap the fall's travel at 16 boxes and no drop jumps.
float k = (13.0 + floor(Col.b * 6.999)) / 16.0;
float3 p = float3(Seed.x, Seed.y, Col.r) * size + float3(Drift.x, Drift.y, -k * Drift.z);
// A flake wanders as it falls.
float ph = Seed.x * 37.0 + Seed.y * 91.0;
p.xy += Look.z * float2(sin(Look.w * (0.9 + Col.g) + ph), cos(Look.w * (0.7 + Col.b) + ph * 1.3));
p = lo + frac((p - lo) / size) * size;
// Under cover (inside the cover picture's window): not drawn.
if (Cover.z > 0.5)
{
    float2 d = abs(p.xy - Eye.xy);
    float reach = 0.5 * Cover.x * Cover.y - Cover.x;
    if (max(d.x, d.y) < reach)
    {
        int n = (int)(Cover.y + 0.5);
        int2 c = (int2)floor(p.xy / Cover.x);
        c = ((c % n) + n) % n;
        float stopZ = CoverTex.Load(int3(c, 0)).r;
        if (p.z < stopZ + 2.0) return gone - WP;
    }
}
float3 rel = p - Eye;
float dist = length(rel);
if (dist < Box.w) return gone - WP;
float3 toEye = -rel / dist;
// How it moves against the camera, across the view: the streak's length and way.
float3 v = float3(Vel.x, Vel.y, -Vel.z * k) - EyeVel;
float3 along = v - toEye * dot(v, toEye);
float mv = length(along);
along = mv > 1.0 ? along / mv : float3(0.0, 0.0, 1.0);
float width = Shape.x + dist * Shape.y;
float len = clamp(mv * Shape.z, width, min(Shape.w, dist * 0.25 + width));
float3 side = normalize(cross(along, toEye));
return p + (UV.x - 0.5) * width * side + (UV.y - 0.5) * len * along - WP;
//== OPACITY
// In: UV (corner), Col (vertex colour), WP (the pixel's world position), Eye, Fade (x, y fade in from
// .. to, z, w fade out from .. to, cm from the camera), Look (y snow 0..1), Alpha, Gust (x how hard it
// gusts 0..1, y, z the way the wind blows, w the curtains' phase).
float2 q = UV * 2.0 - 1.0;
// A streak: a thin line, tapered at both ends. A flake: a soft round dot.
float streak = exp(-6.0 * q.x * q.x) * (1.0 - smoothstep(0.35, 1.0, abs(q.y)));
float flake = pow(saturate(1.0 - length(q)), 1.5);
float shape = lerp(streak, flake, saturate(Look.y));
float d = length(WP - Eye);
float fade = smoothstep(Fade.x, Fade.y, d) * (1.0 - smoothstep(Fade.z, Fade.w, d));
// Curtains: bands of heavier rain across the wind, 25 m apart, driven across the yard by the gusts.
float across = dot(WP.xy, Gust.yz) * 0.01;
float curtain = 1.0 - saturate(Gust.x) * 0.55 * (0.5 + 0.5 * sin(across * 0.2513 - Gust.w));
return saturate(shape * Alpha * (0.6 + 0.8 * Col.g) * fade * curtain);
