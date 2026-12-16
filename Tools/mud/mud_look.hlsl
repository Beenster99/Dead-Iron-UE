// How mud looks on a truck (Docs/Mud.md, "The look"). One custom-node body (with mud_tint.hlsl
// and Tools/wet/tyre_wet.hlsl, its two small companions), made into nodes by Tools/mud/mud_nodes.py; written to compile as C++ too (SimTest/VehicleLook/hlsl_shim.h;
// its visual check, mud_look_test, retired with the band-drawn mud), so keep to what both
// languages share: float, float3, float4 with one-component swizzles, dot, cross, length, normalize, atan2,
// lerp, saturate, smoothstep, floor, frac, sin, sqrt, abs, min, max, fwidth, if, for, ?:, and float
// literals written with a decimal point.
//
// Everything here is worked from what every machine already has the same: the part's own place (so a
// spot stays put on a panel as she moves, and lands in the same place on every screen in co-op), her
// replicated dirt bands and wetness (Docs/Wet.md), her wheels' places on her, and the coat's texel.
// Nothing random per frame and nothing per machine: no shimmer and no co-op difference.
//
// The mud at a pixel of one of her part meshes (or a wheel).
// In:  P      the pixel's place in the part's frame (cm)          Nl    its geometric normal (part frame)
//      Bent   the surface's own bent normal (part frame; mode 1 bends it)
//      Plane  her up and ground line (WetPlane, 10-13)            Cx, Cy her coat covectors (25-28, 29-32)
//      Lo, Hi her dirt bands, 25 cm each from her ground line (17-20, 21-24)
//      Coat   the coat's texel (R thick, G wet, B lumpy, A her mud washed off here by the pressure washer)  CoatOn 1 where she has a coat
//      Wet    the water's wet on her here (the wet marks' state x)
//      Whl    1 on a wheel (35)
//      Arch   her wheels along her coat box: front, middle (or -1), rear (0..1), and their radius cm (0-3, free on every part but a wheel)
//      Box    her coat box: length cm, width cm, hub height cm above her ground line (4-6); and (7) where on her
//             the part is, 1000 x (0 outside, 1 her cab, 2 her engine bay), plus her wheels' outside: cm across
//             from her coat box's middle (0 unknown: her box's own side)
//      Mode   0: (cover 0..1, wet 0..1, thick 0..1, tone 0..1); 1: (bent normal xyz, cover)
struct FMudLook
{
	float3 up;
	float upW;
	float3 cy;
	float cyW;
	float alongCm;    // her coat box's length, cm (0: unknown)
	float3 n;         // geometric normal, unit
	float side;       // 1 on her sides (normal across her)
	float wheel;
	float groove; // on a tyre's tread: 0 a lug's top .. 1 a groove's bottom; -1 elsewhere
	float b0, b1, b2, b3, b4, b5, b6, b7;
	float ct, lump;
	float washed;     // her mud washed off here (0..1): the pressure washer's jet, where it hit (the coat's A)
	float archF, archM, archR, rad, hubY;
	float px;         // cm a pixel covers here
	float expo;       // how much of the thrown mud can reach this pixel (0 in her cab .. 1 her outside: "Where it can reach")
	float hgt;        // the pixel's height above her ground line, cm
	float flat;       // 1 on a face looking up or down (its v is across the face, not up it)

	float H(float3 p) { return frac(sin(dot(p, float3(12.9898, 78.233, 37.719))) * 43758.5453); }
	float N(float3 x)
	{
		float3 i = float3(floor(x.x), floor(x.y), floor(x.z));
		float3 g = float3(x.x - i.x, x.y - i.y, x.z - i.z);
		g = g * g * (float3(3.0, 3.0, 3.0) - g * 2.0);
		float a = lerp(lerp(H(i), H(i + float3(1.0, 0.0, 0.0)), g.x), lerp(H(i + float3(0.0, 1.0, 0.0)), H(i + float3(1.0, 1.0, 0.0)), g.x), g.y);
		float c = lerp(lerp(H(i + float3(0.0, 0.0, 1.0)), H(i + float3(1.0, 0.0, 1.0)), g.x), lerp(H(i + float3(0.0, 1.0, 1.0)), H(i + float3(1.0, 1.0, 1.0)), g.x), g.y);
		return lerp(a, c, g.z);
	}
	// The nearest of her wheels to (u, v) on her side: (along from it, up from it, how far, which), cm.
	float4 Hub(float u, float v)
	{
		float best = 1e9;
		float du = 0.0;
		float dv = 1.0;
		float which = 0.0;
		for (int k = 0; k < 3; k++)
		{
			float a = k == 0 ? archF : (k == 1 ? archM : archR);
			if (a < -0.5) continue;
			float x = u - a * alongCm;
			float y = v - hubY;
			float d = sqrt(x * x + y * y);
			if (d < best)
			{
				best = d;
				du = x;
				dv = y;
				which = k;
			}
		}
		return float4(du, dv, best, which);
	}
	// Where it can reach: how much of the mud her wheels throw can get to a pixel (1 her outside .. 0 inside her
	// cab). Worked from her own shape: which way the face looks and how far in from her outside it is. The thrown
	// mud strikes her outside: a face looking in toward her middle is inside her (her cab's walls and seats, her
	// bed's sides), as is one deep in from her outside; a face looking up is only reached on her very edge, low
	// down (a sill, a step), so her cab floor isn't. Round her wheels, low down, mud packs in whichever way a face
	// looks (the front of a mudguard, the back of a wing, the inner wing) and the arch's roof looking down.
	// (0.10 drew flicks on every face of every part: her seats, dash and cab walls were splattered.)
	float Exposure(float3 p, float3 cxv, float cxW, float wideCm, float halfOut)
	{
		float ax = dot(cxv, p) - cxW;
		float az = dot(cy, p) - cyW;
		float nx = dot(normalize(cxv), n);
		float nz = dot(normalize(cy), n);
		float ny = dot(up, n);
		float h = dot(up, p) - upW;
		float halfW = halfOut > 1.0 ? halfOut : wideCm * 0.5;
		// cm in from her outside: across her (to her wheels' outsides), along her (to her ends)
		float inX = halfW - abs((ax - 0.5) * wideCm);
		float inZ = (0.5 - abs(az - 0.5)) * alongCm;
		float e = 1.0;
		if (abs(nx) >= abs(ny) && abs(nx) >= abs(nz)) e = nx * (ax - 0.5) > 0.0 ? 1.0 - smoothstep(20.0, 40.0, inX) : 0.0;
		else if (abs(nz) >= abs(ny)) e = nz * (az - 0.5) > 0.0 ? 1.0 - smoothstep(60.0, 110.0, inZ) : 0.0;
		else if (ny > 0.0) e = (1.0 - smoothstep(8.0, 20.0, min(inX, inZ))) * (1.0 - smoothstep(hubY + rad * 0.2, hubY + rad * 0.5, h));
		if (rad > 1.0)
		{
			float4 hb = Hub(az * alongCm, h);
			float r = hb.z / rad;
			float low = ny < -0.5 ? 1.0 : 1.0 - smoothstep(hubY + rad * 0.2, hubY + rad * 0.5, h);
			float outer = 1.0 - smoothstep(55.0, 75.0, inX);
			e = max(e, (1.0 - smoothstep(1.5, 1.9, r)) * low * outer);
			// But not a face looking away from the wheel along her, beside or behind it: the back of its mudflap, the
			// back of its arch's leg (the person, 16 Dec 2026: "no mud behind the wheel arch or flap"; "Yes please
			// remove the bit behind the flap", of round 55's brown coat over the back of the flaps).
			float away = nz * (hb.x >= 0.0 ? 1.0 : -1.0);
			float nearW = (1.0 - smoothstep(1.9, 2.3, r)) * (1.0 - smoothstep(hubY + rad * 1.1, hubY + rad * 1.4, h));
			e = e * (1.0 - smoothstep(0.3, 0.6, away) * nearW);
		}
		return e;
	}
	// The mud at p: (cover, thick, height cm, flick share).
	float4 At(float3 p)
	{
		float h = dot(up, p) - upW;
		// (The finest detail fades to its mean as a pixel grows past it: no speckle far off.)
		float fine = saturate(1.6 - px * 0.6);
		// Her panel's own place: cm along her and up from her ground line on her sides (where her wheels'
		// arches are known), else across the face.
		float u = 0.0;
		float v = h;
		hgt = h;
		flat = 0.0;
		if (alongCm > 1.0 && side > 0.5) u = (dot(cy, p) - cyW) * alongCm;
		else
		{
			float3 t = cross(up, n);
			if (dot(t, t) < 0.01) t = cross(float3(1.0, 0.0, 0.0), n);
			u = dot(normalize(t), p);
			if (abs(dot(up, n)) > 0.7)
			{
				v = dot(normalize(cross(n, t)), p);
				flat = 1.0;
			}
		}
		// (Only the mud the Niagara system flung and splatted is drawn (the coat): the bands' painted-on mud and
		// flicks, and the wheels' band mud all round, are gone. Her replicated dirt bands only limit the coat.)
		// The flung coat: its own thickness, ragged by grain (more for globs), edged as crisply.
		float grain = lerp(0.5, N(p * 0.55 + float3(7.1, 7.1, 7.1)) * 0.6 + N(p * 1.9 + float3(2.3, 2.3, 2.3)) * 0.4, fine);
		// (Ragged by its grain in proportion to how thick it is: 0.17.0 added the grain on top, so a faint film of
		// spray, far under the 0.07 that reads as mud, passed it wherever the grain was high, in 15 cm camouflage
		// blotches with pale dry rims all over her cab door: "far too low def".)
		float eC = ct * (1.0 + (grain - 0.5) * (0.6 + 1.2 * lump));
		float covC = ct > 0.0 ? smoothstep(0.07, 0.07 + max(0.012, px * 0.02), eC) : 0.0;
		// A film thinner than that: fine specks of spray, a mm or few across, more of them the thicker the film,
		// each a pixel-sharp drop (the drops are the shader's: her coat's few-cm texels only say how many).
		if (covC < 1.0 && ct > 0.004)
		{
			float sp = N(p * 2.7 + float3(3.3, 1.1, 5.5)) * 0.65 + N(p * 6.1 + float3(8.8, 2.2, 4.4)) * 0.35;
			float want = 1.0 - saturate(ct / 0.07) * 0.32;
			float spe = smoothstep(want, want + max(0.015, px * 0.08), sp) * fine;
			// (Far off, past the specks' own size: their share, as a faint film.)
			covC = max(covC, max(spe * 0.9, (1.0 - fine) * saturate(ct / 0.07) * 0.3));
		}
		float thickC = saturate((ct - 0.08) * 1.8);
		float height = covC * (0.04 + 0.5 * thickC * (0.5 + lump * grain));
		// A tyre's tread packs from the bottom of its grooves up: the coat is the fill's level, so a little
		// mud lies in the grooves' bottoms, more fills them, and a caked tread is buried to its lugs' tops
		// (slick). Packed mud is flat and smooth (pressed in), not lumpy.
		if (groove >= 0.0)
		{
			// (Its level reaches over the lugs' tops well before the coat is thickest: rolling through the bog smears
			// them as it packs the grooves. At ct x 1.5 the tops stayed bare to the end, a fully loaded tread read as
			// pale dusty lugs over dark grooves, the mud that was there taken for empty gaps: Si-Beast rounds 26-27,
			// and the person's 0.18.0 "why is the mud on the tread such a different colour from the tyre wall".)
			// (Then, the person, 16 Dec 2026: "imagine the gaps between the tread slowly filling with layers of mud to the
			// point where the tyre starts to resemble a slick tyre with no discernable grip". So the fill's level is its
			// packing, from the grooves' floor up; full, the lugs are buried in one smooth band (mode 1's flat face).)
			float level = saturate(ct * 1.25);
			float top = 1.0 - groove + (grain - 0.5) * 0.08;
			covC = ct > 0.0 ? 1.0 - smoothstep(level * 1.06 - 0.04, level * 1.06 + 0.02, top) : 0.0;
			thickC = covC * (0.5 + 0.5 * level);
			height = covC * 0.05;
		}
		return float4(covC, covC * thickC, height, 0.0);
	}
};
FMudLook M;
M.up = float3(Plane.x, Plane.y, Plane.z);
M.upW = Plane.w;
M.cy = float3(Cy.x, Cy.y, Cy.z);
M.cyW = Cy.w;
M.alongCm = Box.x;
M.n = normalize(Nl);
M.wheel = Whl;
M.b0 = Lo.x;
M.b1 = Lo.y;
M.b2 = Lo.z;
M.b3 = Lo.w;
M.b4 = Hi.x;
M.b5 = Hi.y;
M.b6 = Hi.z;
M.b7 = Hi.w;
M.ct = Coat.x * CoatOn;
M.lump = Coat.z;
M.washed = saturate(Coat.w * CoatOn);
M.archF = Arch.x;
M.archM = Arch.y;
M.archR = Arch.z;
M.rad = Arch.w;
M.hubY = Box.z;
float3 fw = fwidth(P);
M.px = max(max(fw.x, fw.y), max(fw.z, 0.001));
float3 cx = float3(Cx.x, Cx.y, Cx.z);
float upLen = dot(M.up, M.up);
M.side = (dot(cx, cx) > 1e-14 && abs(dot(normalize(cx), M.n)) > 0.6) ? 1.0 : 0.0;
float anyDirt = max(max(max(Lo.x, Lo.y), max(Lo.z, Lo.w)), max(max(Hi.x, Hi.y), max(Hi.z, Hi.w)));
if (upLen < 0.25 || (anyDirt <= 0.0 && M.ct <= 0.0))
{
	if (Mode < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
	return float4(Bent.x, Bent.y, Bent.z, 0.0);
}
M.up = M.up / sqrt(upLen);
M.upW = M.upW / sqrt(upLen);
M.hgt = 0.0;
M.flat = 0.0;
// On a tyre (its coat's axle and radius in Cx, Cy: Tools/mud/coat.hlsl): how deep in its tread's grooves.
M.groove = -1.0;
if (Whl > 0.5 && dot(cx, cx) > 1e-6 && Cy.w > 1.0)
{
	float3 axn = normalize(cx);
	float rr = length(P - axn * dot(axn, P));
	if (rr > Cy.w * 0.85) M.groove = saturate((Cy.w - rr) / max(Cy.w * 0.07, 1.0));
}
// Where it can reach (Box.w: 1000 x where on her, plus her wheels' outside).
M.expo = 1.0;
if (Whl < 0.5)
{
	float shelter = floor(Box.w / 1000.0 + 0.001);
	float halfOut = Box.w - shelter * 1000.0;
	if (shelter > 1.5) M.expo = 0.3;
	else if (shelter > 0.5) M.expo = 0.0;
	else if (dot(cx, cx) > 1e-14 && dot(M.cy, M.cy) > 1e-14 && M.alongCm > 1.0) M.expo = M.Exposure(P, cx, Cx.w, Box.y, halfOut);
	if (M.expo <= 0.0)
	{
		if (Mode < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
		return float4(Bent.x, Bent.y, Bent.z, 0.0);
	}
}
// (The flung coat too: it is laid by her outside's faces, and read back by every face that looks the same way.)
M.ct = M.ct * M.expo;
float4 m0 = M.At(P);
if (Mode < 0.5)
{
	// Wet: the water's or the coat's own, held longest in thick mud; thin edges, film and drops dry
	// first, in patches, so drying mud is dark in its middles and pale round them.
	float wet0 = max(Coat.y * CoatOn, Wet);
	float blotch = M.N(P * 0.07 + float3(2.2, 2.2, 2.2)) * 0.7 + M.N(P * 0.32 + float3(4.4, 4.4, 4.4)) * 0.3;
	float wet = wet0 > 0.0 ? smoothstep(0.3, 0.7, wet0 * 1.5 - 0.3 + (m0.y - 0.35) * 0.7 + (blotch - 0.5) * 0.9) : 0.0;
	// (Fresh, wet mud keeps a little of its wet where it is thinnest: not a sudden change.)
	wet = max(wet, saturate(wet0 * 2.0 - 1.0));
	// (In a tyre's tread the packed mud is as wet as the mud on its walls: dark and wet, not lighter for being thick
	// and pressed (the person, 0.18.0).)
	if (M.groove >= 0.0) wet = max(wet, saturate(wet0 * 1.6));
	float tone = M.N(P * 0.012 + float3(9.1, 9.1, 9.1)) * 0.55 + M.N(P * 0.16 + float3(1.7, 1.7, 1.7)) * 0.25 + M.N(P * 0.9 + float3(6.4, 6.4, 6.4)) * 0.2;
	// (Its tone, 0..1, + 2 on a wheel: Tools/mud/mud_tint.hlsl darkens a tyre's wet mud further.)
	return float4(m0.x, wet, m0.y, tone + (Whl > 0.5 ? 2.0 : 0.0));
}
// Mode 1: the surface's normal, flattened under mud and bent by its relief (heights' slope across it).
float3 nb = normalize(Bent);
nb = normalize(lerp(nb, M.n, m0.x * 0.85));
// In a tyre's tread the mud fills the grooves: its face is the tread's own round (out from the axle), not the
// lug's side it lies on, so a filled tread is lit as one smooth band of mud, its gaps gone (lit by the lugs'
// own sides, the grooves still showed through it).
if (M.groove >= 0.0 && m0.x > 0.0)
{
	float3 axg = normalize(cx);
	float3 radg = P - axg * dot(axg, P);
	if (dot(radg, radg) > 1e-6) nb = normalize(lerp(nb, normalize(radg), m0.x));
	return float4(nb.x, nb.y, nb.z, m0.x);
}
if (m0.x <= 0.0 || M.px > 2.5) return float4(nb.x, nb.y, nb.z, m0.x);
float3 t1 = cross(M.n, M.up);
if (dot(t1, t1) < 0.01) t1 = cross(M.n, float3(1.0, 0.0, 0.0));
t1 = normalize(t1);
float3 t2 = normalize(cross(t1, M.n));
float st = max(0.12, M.px);
float h1 = M.At(P + t1 * st).z;
float h2 = M.At(P + t2 * st).z;
float3 g = t1 * ((h1 - m0.z) / st) + t2 * ((h2 - m0.z) / st);
nb = normalize(nb - g);
return float4(nb.x, nb.y, nb.z, m0.x);
