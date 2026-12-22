// The surface library's ageing recipe (Docs/Surfaces.md): the body of the custom nodes in M_DISurface
// (Tools/surfaces/ue_build_surfaces.py). Line for line the same as Tools/surfaces/compose.py's age(), which
// draws the previews, so what the person judged there is what the game draws. Change both together.
//
// Inputs (each set sampled at UV0 * 100 / its tile in cm; UV0 is in metres on a rebuilt part):
//   SBc SBa SBn   steel_blasted: colour (rgb), ARMH (ao, rough, metal, height 0..1), normal (tangent)
//   SPc SPa SPn   steel_pitted        RLc RLa RLn   rust_light        RHc RHa RHn   rust_heavy
//   PRc PRa PRn   primer              PGc PGa PGn   paint_gloss       POc POa PON   paint_old
//   GRc GRa GRn   grime               MDc MDa MDn   mud_dust
//   Hs   each set's height range (mm), packed: see ue_build_surfaces.py HEIGHT_PACK
//   MW   masks_wear (chip, scratch, streak, blister)    MA   masks_age (chalk, craze, pits, lace)
//   Wear the part's own bake on UV1 (edge, cavity, low, dent)
//   Cond 0 New .. 1 Wreck   Paint, Primer   colours (linear)
//   Fin  the part's own finish once the workshop has painted it all over (roughness, metallic, flake 0..1,
//        on 0/1: off, the library's paint as it came); WFin the same for the paint the workshop has laid on
//        this spot, WPaint that paint's colour (Sim/Workshop/Finish.cpp LookOf: matte, gloss, metal flake..)
//   Work the workshop's own work on this spot (blasted, primed, painted; 0..1 each)
//   UV   UV0 (for the coat edges' relief)    Relief  how strongly the coat edges stand out (0..1)
//   Mode 0: (base colour, roughness)   1: (normal, tangent space; metallic)   2: (opacity mask, ao, height mm, 0)
struct FDISurface
{
    float SS(float a, float b, float x) { return smoothstep(a, b, x); }
    float H(float4 armh, float lo, float hi) { return lo + armh.w * (hi - lo); }
    // Metal flake: tiny flakes in the coat, about a third of a millimetre each, some catching the light.
    // (Game only: the previews draw the library's own paint, so compose.py has no twin of this.)
    // Metal flake paint: a pigment under a clear coat with bright metal flakes in it, about a millimetre
    // each (UV0 is in metres), one in seven catching the light. Build 26's purple flake was the whole coat
    // at metal 0.8: the sky's own colour off it, flat pink, no sparkle. Now the coat is mostly pigment
    // (metal 0.3, a deeper colour) and only the flakes are metal, glossier.
    float FlakeCell(float2 uv)
    {
        return frac(sin(dot(floor(uv * 900.0), float2(12.9898, 78.233))) * 43758.5453);
    }
    float Flake(float2 uv, float amt)
    {
        float s = FlakeCell(uv);
        return 1.0 + ((s - 0.5) * 0.3 - 0.25 + step(0.86, s) * 1.1) * amt;
    }
    float FlakeMetal(float2 uv, float metal, float amt)
    {
        return lerp(metal, lerp(0.3, 1.0, step(0.86, FlakeCell(uv))), amt);
    }
    float FlakeRough(float2 uv, float rough, float amt)
    {
        return lerp(rough, lerp(0.22, 0.1, step(0.86, FlakeCell(uv))), amt);
    }

    float4 Run(float3 SBc, float4 SBa, float3 SBn, float3 SPc, float4 SPa, float3 SPn,
               float3 RLc, float4 RLa, float3 RLn, float3 RHc, float4 RHa, float3 RHn,
               float3 PRc, float4 PRa, float3 PRn, float3 PGc, float4 PGa, float3 PGn,
               float3 POc, float4 POa, float3 PON, float3 GRc, float4 GRa, float3 GRn,
               float3 MDc, float4 MDa, float3 MDn, float4 Hs0, float4 Hs1, float4 Hs2, float4 Hs3, float2 Hs4,
               float3 Grain, float3 GrainN, float4 Fleck, float3 PeelN, float4 MW, float4 MA, float4 Wear, float Cond, float3 Paint, float3 Primer,
               float4 Fin, float4 WFin, float3 WPaint, float4 Work,
               float2 UV, float Relief, int Mode)
    {
        float c = Cond;
        float wear_r = MW.x, scr = MW.y, streak = MW.z, blis = MW.w;
        float chalk = MA.x, craze = MA.y, pits = MA.z, lace = MA.w;
        float edge = Wear.x, cavity = Wear.y, low = Wear.z, dent = Wear.w;

        // Heights in mm (each set's 0..1 over its own range).
        float sb_h = H(SBa, Hs0.x, Hs0.y), sp_h = H(SPa, Hs0.z, Hs0.w);
        float rl_h = H(RLa, Hs1.x, Hs1.y), rh_h = H(RHa, Hs1.z, Hs1.w);
        float pr_h = H(PRa, Hs2.x, Hs2.y), pg_h = H(PGa, Hs2.z, Hs2.w);
        float po_h = H(POa, Hs3.x, Hs3.y), gr_h = H(GRa, Hs3.z, Hs3.w);
        float md_h = H(MDa, Hs4.x, Hs4.y);

        // How far wear has cut down through the coats (compose.py).
        edge = edge * (0.35 + 1.1 * chalk);
        float cut = c * 0.42 + edge * (0.15 + 0.75 * c) * sqrt(c) + low * 0.45 * c + dent * 0.12 * c
                    + edge * SS(0.05, 0.3, dent) * (0.6 + 0.2 * c + craze * (0.35 + 0.3 * c)) - cavity * 0.25 * c;
        // Retain enamel in panel centres. Leave the dent and seam cuts intact.
        float sheltered = (1.0 - saturate(max(edge, dent * 4.0))) * (1.0 - saturate(low));
        // Let the scale spread unevenly from seams. Keep enough colour to identify the panel.
        float active = SS(0.08, 0.48, c);
        float grainValue = saturate(dot(Grain, float3(2.6, 2.0, 0.9)));
        float fissure = saturate(Fleck.y + 0.75 * Fleck.z);
        float d = cut - wear_r - sheltered * c * 0.058
                  + active * (0.038 + 0.105 * (fissure - 0.35) + 0.085 * (grainValue - 0.42)
                           + 0.085 * cavity + 0.07 * low + 0.045 * streak);
        float tide = active * (1.0 - SS(0.01,0.095,abs(d))) * (0.3 + 0.7 * Fleck.x);
        float scr_on = scr * SS(0.15, 0.7, c);
        d = max(d, (scr_on - 0.7) * (0.04 + 0.15 * c));
        float top_gone = SS(0.0, 0.012, d);
        float primer_gone = SS(0.022, 0.034, d);
        float rust_l = primer_gone * SS(0.15, 0.5, c + (pits - 0.5) * 0.6 + low * 0.3 + (d - 0.05) * 2.0);
        float rust_h = SS(0.12, 0.2, d + low * 0.12 * c + cavity * 0.05 * c) * SS(0.35, 0.7, c + low * 0.2);
        float under = SS(-0.04, 0.0, d) * (1.0 - top_gone) * SS(0.4, 0.8, c);
        float bl = SS(0.3, 0.7, blis * (0.3 + low * 0.8 + edge * 0.4 + c * 0.4)) * SS(0.35, 0.6, c) * (1.0 - top_gone);
        float burst = bl * SS(0.7, 0.85, c + blis * 0.2);
        float hole_lv = SS(0.75, 1.0, c) * (low * 0.9 + edge * 0.15 + dent * 0.3) * 0.75;
        float hole = SS(0.0, 0.01, hole_lv - lace);
        float rim = SS(0.0, 0.08, hole_lv + 0.12 - lace) * SS(0.7, 0.9, c);
        rust_h = max(rust_h, rim);
        top_gone = max(top_gone, rim);
        primer_gone = max(primer_gone, rim);
        const float PRIMER_MM = 0.05, PAINT_MM = 0.09;

        // ---- As it arrives.
        float pitted = max(rust_h, SS(0.5, 0.9, c) * pits * primer_gone);
        float3 col = lerp(SBc, SPc, pitted);
        float rough = lerp(SBa.y, SPa.y, pitted);
        float metal = lerp(SBa.z, SPa.z, pitted);
        float h = lerp(sb_h, sp_h, pitted);
        float3 n = lerp(SBn, SPn, pitted);
        col = lerp(col, RLc, rust_l); rough = lerp(rough, RLa.y, rust_l); metal = lerp(metal, RLa.z, rust_l);
        h = h + rust_l * (rl_h + 0.02); n = lerp(n, RLn, rust_l);
        col = lerp(col, RHc, rust_h); rough = lerp(rough, RHa.y, rust_h); metal = lerp(metal, RHa.z, rust_h);
        h = h + rust_h * (rh_h + 0.25 + 0.3 * c); n = lerp(n, RHn, rust_h);
        // Dense scale stays dark at the bottom of pits, dry outer flakes catch the light.
        float scaleDepth = saturate(0.5 * pits + 0.3 * cavity + 0.2 * low);
        col *= lerp(float3(1,1,1), lerp(float3(1.17,0.94,0.73),float3(0.48,0.38,0.33),scaleDepth), rust_h);
        h -= 0.19 * pits * rust_h;
        rough = lerp(rough, 0.76 + 0.18 * scaleDepth, rust_h);
        float oxide = saturate(rust_h + rust_l);
        float3 flakeColour = Grain * float3(1.18,0.94,0.8);
        col = lerp(col, flakeColour, oxide * (0.32 + 0.23 * rust_h));
        col *= 1.0 - oxide * 0.36 * fissure;
        rough = saturate(rough + oxide * (grainValue - 0.5) * 0.28);
        n.xy += GrainN.xy * oxide * 0.86;
        h += oxide * (0.38 * grainValue - 0.24 * fissure);
        float keep_pr = 1.0 - primer_gone;
        col = lerp(col, Primer * PRc, keep_pr); rough = lerp(rough, PRa.y, keep_pr); metal = lerp(metal, PRa.z, keep_pr);
        h = h + keep_pr * (pr_h + PRIMER_MM); n = lerp(n, PRn, keep_pr);
        float keep = 1.0 - top_gone;
        float oldness = SS(0.05, 0.55, c);
        float3 pc = lerp(Paint * PGc, Paint * POc, oldness);
        // (Gentler than it was: build 29's rough and wreck Scouts chalked to near white, 8 Dec 2026.)
        float fade = SS(0.25, 0.95, c) * (0.12 + 0.3 * chalk);
        float mean = (pc.x + pc.y + pc.z) / 3.0;
        float3 chalky = lerp(pc, (pc * 0.75 + mean * 0.25) * 1.15 + 0.012, fade * 0.8);
        pc = lerp(pc, chalky, fade);
        pc = pc * (1.0 - 0.35 * craze * oldness);
        // Scout trial. Preserve gloss variation and let exposed edges polish before loss.
        float polish = edge * (1.0 - cavity) * (1.0 - low);
        float enamel = clamp(0.345 + (PGa.y - 0.35) * 0.5, 0.26, 0.48);
        float oxidised = clamp(0.56 + (POa.y - 0.6) * 0.65, 0.42, 0.77);
        float pcr = lerp(enamel, oxidised, oldness) + fade * 0.18
                    + 0.085 * (chalk - 0.5) - 0.085 * polish;
        pc *= (1.0 - cavity * (0.08 + 0.13 * c)) * (1.0 + 0.04 * polish);
        pc = lerp(pc, pc * float3(1.12, 0.84, 0.66), under * oldness * 0.45);
        float ph = lerp(pg_h, po_h, oldness) - 0.01 * craze * oldness;
        pc = lerp(pc, RLc * 0.8, under * 0.55);
        col = lerp(col, pc, keep); rough = lerp(rough, clamp(pcr, 0.05, 0.95), keep); metal = lerp(metal, 0.0, keep);
        // A part the workshop has painted all over wears its finish (matte, gloss, metal flake), not the
        // library's enamel.
        float kf = keep * Fin.w;
        float oldPaint = keep * (1.0 - Fin.w);
        float streaking = SS(0.44,0.85,streak) * (0.18 + 0.82 * low);
        float scuff = active * saturate(craze * 0.6 + Fleck.y * 0.5 + streaking * 0.5);
        col *= 1.0 - oldPaint * (0.04 + 0.20 * scuff + 0.11 * cavity);
        col = lerp(col, RLc * 0.62, oldPaint * saturate(0.72 * tide + 0.26 * scuff));
        rough += oldPaint * (0.1 * (Fleck.x - 0.5) + 0.11 * scuff);
        col = lerp(col, col * Flake(UV, Fin.z), kf); rough = lerp(rough, FlakeRough(UV, Fin.x, Fin.z), kf); metal = lerp(metal, FlakeMetal(UV, Fin.y, Fin.z), kf);
        h = h + keep * (ph + PAINT_MM + under * 0.04 + bl * (0.35 + 0.2 * blis));
        n = lerp(n, lerp(PGn, PON, oldness), keep);
        n.xy += PeelN.xy * oldPaint * (0.16 + 0.52 * active);
        h += oldPaint * (0.15 * tide - 0.085 * scuff);
        col = lerp(col, RHc, burst * 0.85); rough = lerp(rough, RHa.y, burst);
        float runs = SS(0.55, 0.85, streak) * SS(0.35, 0.8, c) * (0.35 + 0.65 * low);
        col = lerp(col, RLc * 0.7, runs * 0.45 * keep); rough = lerp(rough, 0.8, runs * 0.4 * keep);
        // Grime and mud (the workshop's fresh work is clean: they go with blasting).
        float g = saturate(SS(0.25, 0.9, cavity * 0.9 + low * 0.5 + streak * 0.25 - 0.15) * (0.2 + 0.8 * c) + c * 0.12);
        float mud = SS(0.55, 0.8, low * 0.75 + (1.0 - wear_r) * 0.45 + streak * 0.35 - 0.3) * SS(0.2, 0.6, c) * 0.85 * (1.0 - 0.6 * rust_h);

        // ---- The workshop's work over it (compose.py's "blasted", "primed", "painted").
        float had_rust = saturate(max(rust_h, rust_l * 0.5) + burst);
        float3 wc = lerp(SBc, SPc, had_rust);
        float wr = lerp(SBa.y, SPa.y, had_rust);
        float wm = lerp(SBa.z, SPa.z, had_rust);
        float wh = lerp(sb_h, sp_h, had_rust);
        float3 wn = lerp(SBn, SPn, had_rust);
        float P = Work.y, Q = Work.z;
        // (The workshop's fresh primer: dead matt grey, never the library's sanded sheen; 0.13.0, the person: "should
        // have a grey matte finish". compose.py FRESH_PRIMER_ROUGH.)
        wc = lerp(wc, Primer * PRc, P); wr = lerp(wr, max(PRa.y, 0.9), P); wm = lerp(wm, 0.0, P);
        wh = lerp(wh, wh * 0.7 + pr_h + PRIMER_MM, P); wn = lerp(wn, PRn, P * 0.8);
        // (The paint laid here in its own colour and finish; paint over bare steel is no longer metal.)
        float3 wp = lerp(Paint, WPaint, WFin.w) * PGc;
        wp = lerp(wp, wp * Flake(UV, WFin.z), WFin.w);
        wc = lerp(wc, wp, Q); wr = lerp(wr, lerp(PGa.y, FlakeRough(UV, WFin.x, WFin.z), WFin.w), Q); wm = lerp(wm, FlakeMetal(UV, WFin.y, WFin.z) * WFin.w, Q);
        wh = lerp(wh, wh * 0.85 + pg_h + PAINT_MM, Q); wn = lerp(wn, PGn, Q * 0.8);
        float B = saturate(max(Work.x, max(P, Q)));
        g = g * (1.0 - B);
        mud = mud * (1.0 - B);
        col = lerp(col, wc, B); rough = lerp(rough, wr, B); metal = lerp(metal, wm, B); h = lerp(h, wh, B);
        n = lerp(n, wn, B);
        hole = lerp(hole, step(0.5, hole), B);

        col = lerp(col, GRc, g * 0.85); rough = lerp(rough, GRa.y, g * 0.7); metal = lerp(metal, 0.0, g * 0.8);
        h = h + g * gr_h * 0.5; n = lerp(n, GRn, g * 0.5);
        col = lerp(col, MDc, mud * 0.8); rough = lerp(rough, MDa.y, mud); metal = lerp(metal, 0.0, mud);
        h = h + mud * md_h * 0.6; n = lerp(n, MDn, mud);

        if (Mode == 0)
            return float4(col, clamp(rough, 0.02, 1.0));
        if (Mode == 1)
        {
            // The coat edges' relief: the slope of the summed height across the screen, brought into the
            // part's UV (tangent) frame. UV0 is in metres, the heights in mm.
            float2 dx = ddx(UV), dy = ddy(UV);
            float hx = ddx(h) * 0.001, hy = ddy(h) * 0.001;
            float det = dx.x * dy.y - dx.y * dy.x;
            float2 grad = abs(det) > 1e-12 ? float2(hx * dy.y - hy * dx.y, hy * dx.x - hx * dy.x) / det : float2(0.0, 0.0);
            n.xy = n.xy - clamp(grad, -2.0, 2.0) * Relief;
            return float4(normalize(n), saturate(metal));
        }
        // (Fresh work fills the scale's crevices: no rust occlusion under it, or a repaint reads as camouflage.)
        float ao = lerp(1.0, SBa.x, 0.5) * lerp(1.0, RHa.x, rust_h * 0.8 * (1.0 - B)) * (1.0 - 0.5 * cavity);
        return float4(1.0 - hole, ao, h, 0.0);
    }
};
FDISurface S;
return S.Run(SBc, SBa, SBn, SPc, SPa, SPn, RLc, RLa, RLn, RHc, RHa, RHn, PRc, PRa, PRn, PGc, PGa, PGn,
             POc, POa, PON, GRc, GRa, GRn, MDc, MDa, MDn, Hs0, Hs1, Hs2, Hs3, Hs4, Grain, GrainN, Fleck, PeelN, MW, MA, Wear, Cond,
             Paint, Primer, Fin, WFin, WPaint, Work, UV, Relief, Mode);
