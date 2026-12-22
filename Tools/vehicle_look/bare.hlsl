// The trucks' bare surfaces (Docs/VehicleLook.md): the body of the custom node in each
// M_DIVehicle_<Kind> material that Tools/ue_build_vehicle_materials.py builds. All procedural (no
// texture data), laid in the part's own frame (LocalPosition, cm), so it stays put on a part that
// moves and needs no UVs. Also compiled as C++ by SimTest/VehicleLook with a small shim, so: no
// swizzles beyond one component (.x .y .z .w), float literals with a decimal point, and only the
// functions the shim has (SimTest/VehicleLook/hlsl_shim.h).
//
// Inputs:
//   P      the pixel in the part's frame (cm)          N    its normal there (unit)
//   Nw     its normal in the world (unit; dust settles on what faces up)
//   Color  the part's own colour for this surface (Dead Iron's), Metal and Rough likewise
//   Dust   how dusty (0..1)    Lit    a lamp's glow (0..1)    Alpha    glass's see-through (0..1)
//   Kind   0 raw steel, 1 black metal, 2 brass, 3 rubber, 4 canvas, 5 wood, 6 glass, 7 lamp lens
//   Mode   0: (base colour, roughness)   1: (normal in the part's frame, metallic)   2: (glow, opacity)
// Each material passes Kind and Mode as constants, so the compiler keeps only that kind's code.
struct FDIBare
{
    float H(float3 p)
    {
        float3 q = float3(frac(p.x * 0.3183099 + 0.1), frac(p.y * 0.3183099 + 0.1), frac(p.z * 0.3183099 + 0.1)) * 17.0;
        return frac(q.x * q.y * q.z * (q.x + q.y + q.z));
    }
    // Value noise and its gradient: (value 0..1, d/dx, d/dy, d/dz).
    float4 ND(float3 x)
    {
        float3 i = float3(floor(x.x), floor(x.y), floor(x.z));
        float3 f = x - i;
        float3 u = float3(f.x * f.x * (3.0 - 2.0 * f.x), f.y * f.y * (3.0 - 2.0 * f.y), f.z * f.z * (3.0 - 2.0 * f.z));
        float3 du = float3(6.0 * f.x * (1.0 - f.x), 6.0 * f.y * (1.0 - f.y), 6.0 * f.z * (1.0 - f.z));
        float a = H(i);
        float b = H(i + float3(1.0, 0.0, 0.0));
        float c = H(i + float3(0.0, 1.0, 0.0));
        float d = H(i + float3(1.0, 1.0, 0.0));
        float e = H(i + float3(0.0, 0.0, 1.0));
        float f1 = H(i + float3(1.0, 0.0, 1.0));
        float g = H(i + float3(0.0, 1.0, 1.0));
        float h = H(i + float3(1.0, 1.0, 1.0));
        float k1 = b - a, k2 = c - a, k3 = e - a, k4 = a - b - c + d, k5 = a - c - e + g, k6 = a - b - e + f1;
        float k7 = -a + b + c - d + e - f1 - g + h;
        float v = a + k1 * u.x + k2 * u.y + k3 * u.z + k4 * u.x * u.y + k5 * u.y * u.z + k6 * u.z * u.x + k7 * u.x * u.y * u.z;
        float gx = du.x * (k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z);
        float gy = du.y * (k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x);
        float gz = du.z * (k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);
        return float4(v, gx, gy, gz);
    }
    // Detail finer than a couple of pixels fades out, so nothing shimmers at a distance.
    float Fade(float Px, float Freq) { return saturate(1.5 - Px * Freq * 3.0); }
    // Octaves of noise from frequency F0 (per cm): (value about 0..1, gradient per cm).
    float4 Fbm(float3 p, float F0, int Oct, float Px)
    {
        float4 s = float4(0.0, 0.0, 0.0, 0.0);
        float amp = 0.5;
        float fq = F0;
        for (int o = 0; o < Oct; o++)
        {
            float4 n = ND(p * fq + float3(7.31, 3.17, 5.53) * o);
            float fd = Fade(Px, fq);
            float w = amp * fd;
            s = s + float4(amp * lerp(0.5, n.x, fd), w * fq * n.y, w * fq * n.z, w * fq * n.w);
            fq = fq * 2.03;
            amp = amp * 0.5;
        }
        s.x = s.x / (1.0 - amp * 2.0 + 1e-4);
        return s;
    }
    float3 Grad(float4 n) { return float3(n.y, n.z, n.w); }
    // The normal of a surface raised by a height field with gradient g (cm per cm) along it.
    float3 Bump(float3 n, float3 g)
    {
        float3 t = g - n * dot(g, n);
        return normalize(n - t);
    }
};

FDIBare F;
float3 p = P;
float3 n = normalize(N);
float3 col = Color;
float rough = Rough;
float metal = Metal;
float3 g = float3(0.0, 0.0, 0.0);
float3 glow = float3(0.0, 0.0, 0.0);
float alpha = 1.0;
float dustTake = 1.0;
float px = max(length(fwidth(p)), 1e-4);

if (Kind < 0.5)
{
    // Raw steel (cast or sheet): mill scale's cloudy tint, fine scratches that break up the sheen,
    // casting pits, and a bloom of surface rust here and there.
    float4 mill = F.Fbm(p, 0.03, 3, px);
    col = col * (0.82 + 0.36 * mill.x);
    float4 scr = F.ND(float3(p.x * 0.12, p.y * 3.5, p.z * 3.5));
    rough = saturate(rough * (0.75 + 0.5 * scr.x * F.Fade(px, 3.5)));
    float4 pit = F.Fbm(p, 1.1, 2, px);
    g += F.Grad(pit) * 0.047;
    float scored = smoothstep(0.64,0.86,scr.x) * F.Fade(px,3.5);
    rough = lerp(rough,0.26,scored * 0.63);
    col *= 0.93 + 0.15 * pit.x + 0.16 * scored;
    float4 bloom = F.Fbm(p + float3(11.0, 5.0, 2.0), 0.06, 3, px);
    float r = saturate((bloom.x - 0.6) * 5.0) * 0.55;
    col = lerp(col, float3(0.20, 0.085, 0.035), r);
    rough = lerp(rough, 0.9, r);
    metal = lerp(metal, 0.0, r);
}
else if (Kind < 1.5)
{
    // Black metal (enamelled or blacked iron): an orange-peel skin, the sheen uneven, a little chalky
    // where it has weathered.
    float4 peel = F.Fbm(p, 1.4, 2, px);
    g += F.Grad(peel) * 0.019;
    col *= 0.83 + 0.34 * peel.x;
    float4 sheen = F.Fbm(p, 0.04, 2, px);
    rough = clamp(rough * (0.54 + 0.52 * sheen.x), 0.24, 0.71);
    float chalk = saturate((sheen.x - 0.62) * 4.0) * 0.4;
    col = lerp(col, col + float3(0.03, 0.03, 0.03), chalk);
    rough = lerp(rough, 0.85, chalk);
}
else if (Kind < 2.5)
{
    // Brass: tarnished brown-green in the hollows of the noise, bright where hands rub it.
    float4 tn = F.Fbm(p, 0.09, 3, px);
    float t = saturate(tn.x * 1.7 - 0.55);
    col = lerp(col, col * float3(0.42, 0.40, 0.30) + float3(0.02, 0.03, 0.015), t * 0.75);
    rough = lerp(0.22, 0.6, t);
    metal = lerp(1.0, 0.75, t * 0.5);
    g = g + F.Grad(F.Fbm(p, 1.6, 2, px)) * 0.004;
}
else if (Kind < 3.5)
{
    // Rubber: never quite black, greying in a brownish bloom as it perishes, matt, a fine bumpy skin.
    float3 floorC = float3(0.018, 0.018, 0.017);
    col = float3(max(col.x, floorC.x), max(col.y, floorC.y), max(col.z, floorC.z));
    float4 b = F.Fbm(p, 0.06, 2, px);
    col = col * (0.85 + 0.3 * b.x);
    float bloomR = saturate(b.x * 2.0 - 0.9) * 0.4;
    col = lerp(col, float3(0.065, 0.058, 0.05), bloomR);
    rough = clamp(rough * 0.91 + bloomR * 0.09 + (b.x - 0.5) * 0.12, 0.48, 0.92);
    metal = 0.0;
    float4 tooth = F.Fbm(p, 1.8, 2, px);
    g += F.Grad(tooth) * 0.022;
    col *= 0.78 + 0.32 * tooth.x;
    dustTake = 1.3;
}
else if (Kind < 4.5)
{
    // Canvas: a plain weave on whichever face of the part's box it faces most, its threads catching
    // the light, big soft creases, stains.
    float3 an = float3(abs(n.x), abs(n.y), abs(n.z));
    float3 eu = float3(0.0, 1.0, 0.0);
    float3 ev = float3(0.0, 0.0, 1.0);
    if (an.y >= an.x && an.y >= an.z) { eu = float3(1.0, 0.0, 0.0); ev = float3(0.0, 0.0, 1.0); }
    else if (an.z >= an.x && an.z >= an.y) { eu = float3(1.0, 0.0, 0.0); ev = float3(0.0, 1.0, 0.0); }
    float pitch = 0.32;
    float u = dot(p, eu) / pitch;
    float v = dot(p, ev) / pitch;
    float fu = frac(u), fv = frac(v);
    float over = frac((floor(u) + floor(v)) * 0.5) * 2.0;
    // Warp over (along u) or weft over (along v): each a rounded thread.
    float su = sin(3.14159 * fv), sv = sin(3.14159 * fu);
    float cu = cos(3.14159 * fv), cv = cos(3.14159 * fu);
    float hw = over > 0.5 ? su * (0.7 + 0.3 * sv) : sv * (0.7 + 0.3 * su);
    float dhu = over > 0.5 ? su * 0.3 * cv * 3.14159 : cv * 3.14159 * (0.7 + 0.3 * su);
    float dhv = over > 0.5 ? cu * 3.14159 * (0.7 + 0.3 * sv) : sv * 0.3 * cu * 3.14159;
    float weave = 0.027 * F.Fade(px, 1.0 / pitch);
    g = g + (eu * dhu + ev * dhv) * (weave / pitch);
    col = col * (0.9 + 0.12 * hw * F.Fade(px, 1.0 / pitch));
    float4 crease = F.Fbm(p, 0.05, 2, px);
    g = g + F.Grad(crease) * 0.9;
    float4 stain = F.Fbm(p + float3(3.0, 9.0, 1.0), 0.025, 3, px);
    col *= (0.74 + 0.42 * stain.x) * (1.0 + 0.09 * saturate(n.z));
    rough = clamp(rough + (0.5 - hw) * 0.04, 0.85, 0.98);
    metal = 0.0;
}
else if (Kind < 5.5)
{
    // Wood: planks along her length (the part's +Y), their grain warped by knots, weathered silver-grey,
    // dark seams between the boards.
    float4 warp = F.Fbm(float3(p.x, p.y * 0.05, p.z), 0.12, 2, px);
    float ph = (p.x * 0.37 + p.z * 0.61 + warp.x * 4.0) * 1.3;
    float s = sin(6.28318 * ph);
    float c = cos(6.28318 * ph);
    float3 dph = (float3(0.37, 0.0, 0.61) + float3(warp.y, warp.z * 0.05, warp.w) * 4.0) * 1.3;
    float grain = 0.012 * F.Fade(px, 1.3);
    g = g + dph * (6.28318 * c * grain);
    col = col * (0.82 + 0.22 * (0.5 + 0.5 * s));
    float4 grey = F.Fbm(p, 0.02, 2, px);
    float lum = dot(col, float3(0.33, 0.34, 0.33));
    col = lerp(col, float3(lum * 1.08, lum * 1.05, lum) * 1.1, 0.3 + 0.3 * grey.x);
    float across = abs(n.z) > abs(n.x) ? p.x : p.z;
    float fromSeam = abs(frac(across / 14.0 + 0.5) - 0.5) * 14.0;
    float seam = 1.0 - smoothstep(0.08, 0.3, fromSeam);
    col = col * (1.0 - 0.65 * seam);
    rough = clamp(rough + seam * 0.1 + (grey.x - 0.5) * 0.08, 0.7, 0.95);
    metal = 0.0;
}
else if (Kind < 6.5)
{
    // Glass: clear, a light film of road dirt in a few patches, the old glass's faint waviness. Clean
    // glass has next to no colour of its own (a tenth of its tint): what it shows is the sky in it and
    // what's behind. Drawn in its full pale tint it lit up in the sun like milk (0.3.0-b5: the windows
    // white panels). Kept smooth too, and only thinly opaque (beenster: "make the glass more transparent").
    float4 dirt = F.Fbm(p, 0.035, 3, px);
    float d = saturate(dirt.x * 1.8 - 0.95);
    col = lerp(col * 0.06, float3(0.16, 0.15, 0.13), d * 0.27);
    alpha = lerp(Alpha * 0.52, 0.24, d * 0.21);
    rough = lerp(min(rough, 0.04), 0.22, d);
    metal = 0.0;
    g = g + F.Grad(F.ND(p * 0.05)) * 0.05 * 0.004;
    dustTake = 0.5;
}
else
{
    // A lamp lens: pressed glass with vertical flutes and cross bars (the old block-pattern lens), deep
    // and glassy, glowing its own colour when lit.
    float fl = frac(p.x / 0.7) * 2.0 - 1.0;
    float cap = sqrt(max(1.0 - fl * fl, 0.05));
    float flute = 0.05 * F.Fade(px, 1.0 / 0.7);
    float bar = frac(p.z / 2.4) * 2.0 - 1.0;
    float bcap = sqrt(max(1.0 - bar * bar, 0.05));
    g = g + float3(-fl / cap * (2.0 / 0.7) * flute, 0.0, -bar / bcap * (2.0 / 2.4) * flute * 0.4);
    float prismatic = saturate(0.56 * cap + 0.44 * bcap);
    float3 deep = col * lerp(0.19,0.52,prismatic);
    col = deep;
    rough = lerp(0.15,0.045,prismatic);
    metal = 0.0;
    glow = Color * (Lit * (0.8 + 0.2 * cap));   // (Lit in nits since Q2: Vehicle/DITruckLamps.h)
    dustTake = 0.6;
}

// Distinct optical responses for the small fittings sharing the steel and rubber parents.
if (FinishRole > 0.5)
{
    col = Color;
    rough = Rough;
    metal = Metal;
    g *= 0.08;
    dustTake = 0.55;
    if (FinishRole < 1.5) { rough = clamp(Rough * 0.67, 0.09, 0.27); metal = 1.0; }
    else if (FinishRole < 2.5) { rough = 0.39; metal = 0.89; g *= 3.0; }
    else if (FinishRole < 3.5) { rough = max(0.16, Rough * 0.82); metal = 0.0; }
    else if (FinishRole < 4.5) { rough = 0.15; metal = 0.0; }
    else { g *= 0.0; metal = 0.0; }
}
// Dust settles on what faces up.
float up = saturate(Nw.z);
float4 dn = F.Fbm(p + float3(17.0, 1.0, 4.0), 0.05, 2, px);
float dust = saturate(Dust * dustTake * up * up * saturate(dn.x * 1.6 - 0.2));
col = lerp(col, float3(0.17, 0.15, 0.12), dust);
rough = lerp(rough, 0.95, dust);
metal = metal * (1.0 - dust);
g = g * (1.0 - dust * 0.7);

if (Mode < 0.5) return float4(col.x, col.y, col.z, saturate(rough));
if (Mode < 1.5)
{
    float3 nb = F.Bump(n, g);
    return float4(nb.x, nb.y, nb.z, saturate(metal));
}
return float4(glow.x, glow.y, glow.z, saturate(alpha));
