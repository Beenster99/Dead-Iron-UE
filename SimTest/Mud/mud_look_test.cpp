// The automatic visual check of the mud's look on a truck (Docs/Mud.md, "The look"): Tools/mud/mud_look.hlsl,
// mud_tint.hlsl and Tools/wet/tyre_wet.hlsl compiled here as C++ and rendered over a truck's side panel and
// round a wheel, pixel by pixel as the GPU would, then measured: crisp edges, flicks thrown out from the
// wheels (drops with tails, pointing away from the hub), wet and dry patches while it dries, relief in
// the normal, a clean truck untouched, the whole wheel wet. Writes the pictures to build/mud_look/*.png
// (the CI keeps them) so a person can look as well.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "simtest.h"
#include "../VehicleLook/hlsl_shim.h"

namespace HlslShim
{
float4 MudLook(float3 P, float3 Nl, float3 Bent, float4 Plane, float4 Cx, float4 Cy, float4 Lo, float4 Hi, float4 Coat,
	float CoatOn, float Wet, float Whl, float4 Arch, float4 Box, float Mode)
{
#include "../../Tools/mud/mud_look.hlsl"
}
float4 MudTint(float4 Mud)
{
#include "../../Tools/mud/mud_tint.hlsl"
}
float TyreWet(float3 P, float4 Plane, float Line, float Wet, float Rain, float Whl)
{
#include "../../Tools/wet/tyre_wet.hlsl"
}
} // namespace HlslShim

using namespace HlslShim;

namespace
{
// ---- A tiny PNG writer (stored deflate blocks: no compression library needed) --------------------
uint32_t Crc(const uint8_t* D, size_t N, uint32_t C = 0xffffffffu)
{
	for (size_t I = 0; I < N; ++I)
	{
		C ^= D[I];
		for (int K = 0; K < 8; ++K) C = (C >> 1) ^ (0xedb88320u & (0u - (C & 1u)));
	}
	return C;
}
void Be32(std::vector<uint8_t>& O, uint32_t V)
{
	for (int S = 24; S >= 0; S -= 8) O.push_back(uint8_t(V >> S));
}
void Chunk(std::vector<uint8_t>& O, const char* Type, const std::vector<uint8_t>& Data)
{
	Be32(O, uint32_t(Data.size()));
	std::vector<uint8_t> T(Type, Type + 4);
	T.insert(T.end(), Data.begin(), Data.end());
	O.insert(O.end(), T.begin(), T.end());
	Be32(O, Crc(T.data(), T.size()) ^ 0xffffffffu);
}
bool WritePng(const std::string& Path, int W, int H, const std::vector<uint8_t>& Rgb)
{
	std::vector<uint8_t> Raw;
	for (int Y = 0; Y < H; ++Y)
	{
		Raw.push_back(0);
		Raw.insert(Raw.end(), Rgb.begin() + size_t(Y) * W * 3, Rgb.begin() + size_t(Y + 1) * W * 3);
	}
	std::vector<uint8_t> Z = {0x78, 0x01};
	uint32_t A = 1, B = 0;
	for (uint8_t V : Raw)
	{
		A = (A + V) % 65521;
		B = (B + A) % 65521;
	}
	for (size_t I = 0; I < Raw.size(); I += 65535)
	{
		const size_t N = std::min<size_t>(65535, Raw.size() - I);
		Z.push_back(I + N == Raw.size() ? 1 : 0);
		Z.push_back(uint8_t(N));
		Z.push_back(uint8_t(N >> 8));
		Z.push_back(uint8_t(~N));
		Z.push_back(uint8_t((~N) >> 8));
		Z.insert(Z.end(), Raw.begin() + I, Raw.begin() + I + N);
	}
	Be32(Z, (B << 16) | A);
	std::vector<uint8_t> O = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
	std::vector<uint8_t> Hd;
	Be32(Hd, uint32_t(W));
	Be32(Hd, uint32_t(H));
	Hd.insert(Hd.end(), {8, 2, 0, 0, 0});
	Chunk(O, "IHDR", Hd);
	Chunk(O, "IDAT", Z);
	Chunk(O, "IEND", {});
	FILE* F = std::fopen(Path.c_str(), "wb");
	if (!F) return false;
	std::fwrite(O.data(), 1, O.size(), F);
	std::fclose(F);
	return true;
}

// ---- Her left side, as UDIMudSubsystem places it (part frame = her design frame, cm) -------------
// Unreal axes: X across her (her left side at X = -90, facing -X), Y along (front at 0), Z up from her
// ground line. A Scout-sized box: 440 cm long, 180 wide; wheels of 38 cm on hubs 40 cm up at 80 and 360.
const double Len = 440, Wid = 180, HubZ = 40, Rad = 38, FrontY = 80, RearY = 360;
const double PxCm = 0.25;                        // the panel drawn at a quarter cm a pixel
const int W = int(Len / PxCm), H = int(170 / PxCm); // 0..170 cm up

struct FScene
{
	float4 Lo, Hi;
	double CoatThick = 0, CoatWet = 0, CoatLump = 0;
	double Wet = 0;
	double Washed = 0;   // the coat's A: her band mud washed off by the pressure washer (everywhere, here)
};

struct FPixel
{
	float4 Mud;   // cover, wet, thick, tone
	float3 Bent;
	float3 Colour;
	double Height = 0; // cm above her ground line
	double Along = 0;
};

// The coat as a few glob blots low on the doors and behind the front wheel (what the coat's atlas holds).
double CoatAt(const FScene& S, double Y, double Z)
{
	if (S.CoatThick <= 0) return 0;
	// Globs struck behind and round each arch and along her sills, as the coat's atlas holds them after a
	// bog: small, many, scattered (a fixed scatter, so the pictures stay the same run to run).
	struct FBlob { double Y, Z, R; };
	static std::vector<FBlob> Blobs;
	if (Blobs.empty())
	{
		uint32_t Seed = 12345;
		auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return double(Seed >> 8) / double(1u << 24); };
		for (int K = 0; K < 140; ++K)
		{
			const double Hub = K % 2 ? FrontY : RearY;
			const double Ang = -0.6 + 2.2 * Rnd(), Rr = Rad * (1.05 + 1.6 * Rnd() * Rnd());
			Blobs.push_back({Hub + Rr * std::cos(Ang), HubZ + Rr * std::sin(Ang), 0.8 + 2.6 * Rnd() * Rnd()});
		}
	}
	double T = 0;
	for (const FBlob& B : Blobs)
	{
		const double D2 = ((Y - B.Y) * (Y - B.Y) + (Z - B.Z) * (Z - B.Z)) / (B.R * B.R);
		if (D2 < 9) T += std::exp(-D2) * S.CoatThick;
	}
	return std::min(1.0, T);
}

const float3 PaintC(0.62, 0.52, 0.36);  // her sand paint

std::vector<FPixel> RenderSide(const FScene& S, double Px = PxCm)
{
	PixelCm() = float(Px);
	const int Wp = int(Len / Px), Hp = int(170 / Px);
	std::vector<FPixel> Out(size_t(Wp) * Hp);
	const float4 Plane(0, 0, 1, 0);
	const float4 Cx(1 / Wid, 0, 0, (-Wid / 2) / Wid);   // (a = dot(Cx, P) - Cx.w: 0 her left side .. 1 her right)
	const float4 Cy(0, 1 / Len, 0, 0);
	const float4 Arch(FrontY / Len, -1, RearY / Len, Rad);
	const float4 Box(Len, Wid, HubZ, 0);
	const float3 N(-1, 0, 0);
	for (int Yp = 0; Yp < Hp; ++Yp)
		for (int Xp = 0; Xp < Wp; ++Xp)
		{
			const double Y = (Xp + 0.5) * Px, Z = 170 - (Yp + 0.5) * Px;
			const float3 P(-Wid / 2, Y, Z);
			const double Ct = CoatAt(S, Y, Z);
			const float4 Coat(Ct, S.CoatWet, S.CoatLump, float(S.Washed));
			FPixel& O = Out[size_t(Yp) * Wp + Xp];
			O.Mud = MudLook(P, N, N, Plane, Cx, Cy, S.Lo, S.Hi, Coat, 1, float(S.Wet), 0, Arch, Box, 0);
			const float4 B = MudLook(P, N, N, Plane, Cx, Cy, S.Lo, S.Hi, Coat, 1, float(S.Wet), 0, Arch, Box, 1);
			O.Bent = float3(B.x, B.y, B.z);
			const float4 T = MudTint(O.Mud);
			O.Colour = lerp(PaintC, float3(T.x, T.y, T.z), O.Mud.x);
			O.Height = Z;
			O.Along = Y;
		}
	return Out;
}

// Any face of her (part frame = her design frame, cm): Origin its corner, U and V its two ways (unit) over
// Wcm x Hcm, looking N; BoxW the part's place on her (custom primitive data 7: 1000 x where, plus her outside).
std::vector<FPixel> RenderFace(const FScene& S, float3 Origin, float3 U, float3 V, double Wcm, double Hcm, float3 N, double Px, float BoxW,
	int& Wp, int& Hp)
{
	PixelCm() = float(Px);
	Wp = int(Wcm / Px);
	Hp = int(Hcm / Px);
	std::vector<FPixel> Out(size_t(Wp) * Hp);
	const float4 Plane(0, 0, 1, 0);
	const float4 Cx(1 / Wid, 0, 0, (-Wid / 2) / Wid);   // (a = dot(Cx, P) - Cx.w: 0 her left side .. 1 her right)
	const float4 Cy(0, 1 / Len, 0, 0);
	const float4 Arch(FrontY / Len, -1, RearY / Len, Rad);
	const float4 Box(Len, Wid, HubZ, BoxW);
	for (int Yp = 0; Yp < Hp; ++Yp)
		for (int Xp = 0; Xp < Wp; ++Xp)
		{
			const double A = (Xp + 0.5) * Px, B = Hcm - (Yp + 0.5) * Px;
			const float3 P = Origin + U * float(A) + V * float(B);
			const float4 Coat(0, 0, 0, 0);
			FPixel& O = Out[size_t(Yp) * Wp + Xp];
			O.Mud = MudLook(P, N, N, Plane, Cx, Cy, S.Lo, S.Hi, Coat, 1, float(S.Wet), 0, Arch, Box, 0);
			O.Bent = N;
			const float4 T = MudTint(O.Mud);
			O.Colour = lerp(PaintC, float3(T.x, T.y, T.z), O.Mud.x);
			O.Height = P.z;
			O.Along = P.y;
		}
	return Out;
}

double CoverShare(const std::vector<FPixel>& Px)
{
	int N = 0;
	for (const FPixel& P : Px) N += P.Mud.x >= 0.5;
	return Px.empty() ? 0.0 : double(N) / double(Px.size());
}

// A picture of the panel lit from up front and above (so relief shows), with her wheels drawn in grey.
void Save(const std::string& Name, const std::vector<FPixel>& Px, int Wp, int Hp, double PxC = PxCm)
{
	std::vector<uint8_t> Rgb(size_t(Wp) * Hp * 3);
	const float3 L = normalize(float3(-0.6, -0.35, 0.72));
	for (int I = 0; I < Wp * Hp; ++I)
	{
		const FPixel& P = Px[size_t(I)];
		float3 C = P.Colour;
		const double Lit = 0.35 + 0.75 * std::max(0.0, double(dot(normalize(P.Bent), L)));
		// A little gloss where wet.
		const double Spec = P.Mud.x * P.Mud.y * std::pow(std::max(0.0, double(dot(normalize(P.Bent), normalize(float3(-0.3, -0.2, 0.93))))), 60.0) * 0.6;
		for (int K = 0; K < 2; ++K)
		{
			const double Hy = K == 0 ? FrontY : RearY;
			if (std::hypot(P.Along - Hy, P.Height - HubZ) < Rad * 0.97) C = float3(0.06, 0.06, 0.065);
		}
		const double V[3] = {C.x * Lit + Spec, C.y * Lit + Spec, C.z * Lit + Spec};
		for (int K = 0; K < 3; ++K) Rgb[size_t(I) * 3 + K] = uint8_t(std::min(255.0, 255.0 * std::pow(std::max(0.0, V[K]), 1 / 2.2)));
	}
	(void)PxC;
	const std::string Path = "build/mud_look/" + Name + ".png";
	std::printf("       picture %s %s\n", Path.c_str(), WritePng(Path, Wp, Hp, Rgb) ? "written" : "NOT written (no build/mud_look?)");
}

// The pieces of mud standing on their own (4-connected, cover >= 0.5), each with its area, middle and
// long axis (by its second moments).
struct FBlob
{
	int Area = 0;
	double Cx = 0, Cy = 0, Long = 0, Short = 0, AxX = 0, AxY = 0;
};
std::vector<FBlob> Blobs(const std::vector<FPixel>& Px, int Wp, int Hp, double MinZ, double MaxZ)
{
	std::vector<int> Lab(Px.size(), -1);
	std::vector<FBlob> Out;
	std::vector<int> Stack;
	for (int S = 0; S < Wp * Hp; ++S)
	{
		if (Lab[size_t(S)] >= 0 || Px[size_t(S)].Mud.x < 0.5) continue;
		std::vector<int> Members;
		Stack.push_back(S);
		Lab[size_t(S)] = int(Out.size());
		while (!Stack.empty())
		{
			const int I = Stack.back();
			Stack.pop_back();
			Members.push_back(I);
			const int X = I % Wp, Y = I / Wp;
			const int Nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
			for (const auto& D : Nb)
			{
				const int Xn = X + D[0], Yn = Y + D[1];
				if (Xn < 0 || Yn < 0 || Xn >= Wp || Yn >= Hp) continue;
				const int J = Yn * Wp + Xn;
				if (Lab[size_t(J)] >= 0 || Px[size_t(J)].Mud.x < 0.5) continue;
				Lab[size_t(J)] = int(Out.size());
				Stack.push_back(J);
			}
		}
		FBlob B;
		B.Area = int(Members.size());
		for (int I : Members)
		{
			B.Cx += Px[size_t(I)].Along;
			B.Cy += Px[size_t(I)].Height;
		}
		B.Cx /= B.Area;
		B.Cy /= B.Area;
		double Sxx = 0, Syy = 0, Sxy = 0;
		for (int I : Members)
		{
			const double Dx = Px[size_t(I)].Along - B.Cx, Dy = Px[size_t(I)].Height - B.Cy;
			Sxx += Dx * Dx;
			Syy += Dy * Dy;
			Sxy += Dx * Dy;
		}
		Sxx /= B.Area;
		Syy /= B.Area;
		Sxy /= B.Area;
		const double Tr = Sxx + Syy, Det = Sxx * Syy - Sxy * Sxy, Disc = std::sqrt(std::max(0.0, Tr * Tr / 4 - Det));
		B.Long = std::sqrt(std::max(0.0, Tr / 2 + Disc));
		B.Short = std::sqrt(std::max(1e-9, Tr / 2 - Disc));
		const double Ang = 0.5 * std::atan2(2 * Sxy, Sxx - Syy);
		B.AxX = std::cos(Ang);
		B.AxY = std::sin(Ang);
		if (B.Cy >= MinZ && B.Cy <= MaxZ) Out.push_back(B);
		else Out.push_back(FBlob{}); // (kept for the labels; no area counted)
	}
	std::vector<FBlob> Kept;
	for (const FBlob& B : Out)
		if (B.Area > 0) Kept.push_back(B);
	return Kept;
}

double AngleDeg(float3 A, float3 B) { return std::acos(std::min(1.0, std::max(-1.0, double(dot(normalize(A), normalize(B)))))) * 57.29578; }

FScene Bog(double Wet)
{
	FScene S;
	S.Lo = float4(1.0, 0.85, 0.45, 0.15);
	S.Hi = float4(0.02, 0, 0, 0);
	S.CoatThick = 0.9;
	S.CoatWet = Wet;
	S.CoatLump = 0.7;
	S.Wet = 0;
	return S;
}

void Clean()
{
	SIMTEST_SECTION("A clean truck: no mud, no flicks, her own normal untouched");
	FScene S;
	const std::vector<FPixel> Px = RenderSide(S, 1.0);
	double MaxCov = 0, MaxAng = 0;
	for (const FPixel& P : Px)
	{
		MaxCov = std::max(MaxCov, double(P.Mud.x));
		MaxAng = std::max(MaxAng, AngleDeg(P.Bent, float3(-1, 0, 0)));
	}
	SIMTEST_CHECK(MaxCov == 0 && MaxAng < 1e-3, "nothing on her");
	// Washed (bands below 0, cleaner than her own grime): still none.
	S.Lo = float4(-0.5, -0.5, -0.3, 0);
	const std::vector<FPixel> Px2 = RenderSide(S, 1.0);
	MaxCov = 0;
	for (const FPixel& P : Px2) MaxCov = std::max(MaxCov, double(P.Mud.x));
	SIMTEST_CHECK(MaxCov == 0, "washed: nothing on her");
}

void Muddy()
{
	SIMTEST_SECTION("After a bog: crisp edges, flicks out from the wheels, relief, wet then drying in patches");
	{
		// A muddy track rather than a bog: no caked band up her side, the panels round the arches splattered.
		FScene T;
		T.Lo = float4(0.55, 0.3, 0.05, 0);
		T.Wet = 0;
		const std::vector<FPixel> Track = RenderSide(T);
		Save("side_track", Track, W, H);
	}
	const std::vector<FPixel> Fresh = RenderSide(Bog(0.9));
	Save("side_fresh", Fresh, W, H);
	const std::vector<FPixel> Drying = RenderSide(Bog(0.3), 0.5);
	Save("side_drying", Drying, W / 2, H / 2);
	const std::vector<FPixel> Dry = RenderSide(Bog(0.0), 0.5);
	Save("side_dry", Dry, W / 2, H / 2);

	// Crisp: pixels part way between mud and paint, per pixel of the mud's edge. A soft stain has a wide
	// band of in-between; mud stuck on has its edge within a pixel or two (a quarter cm each here).
	int Between = 0, Edge = 0, Covered = 0;
	// (Measured mid-door, between the wheels' flicks: the band mud's own edge.)
	for (int Y = 1; Y < H - 1; ++Y)
		for (int X = int(160 / PxCm); X < int(280 / PxCm); ++X)
		{
			const double C = Fresh[size_t(Y) * W + X].Mud.x;
			if (C > 0.1 && C < 0.9) ++Between;
			if (C >= 0.5)
			{
				++Covered;
				const double Nb[4] = {Fresh[size_t(Y) * W + X + 1].Mud.x, Fresh[size_t(Y) * W + X - 1].Mud.x, Fresh[size_t(Y + 1) * W + X].Mud.x,
					Fresh[size_t(Y - 1) * W + X].Mud.x};
				if (*std::min_element(Nb, Nb + 4) < 0.5) ++Edge;
			}
		}
	const double EdgeWidth = Edge ? double(Between) / Edge : 99;
	std::printf("       %d px covered, %d px of edge, %d in between: an edge %.2f px (%.2f cm) wide\n", Covered, Edge, Between, EdgeWidth,
		EdgeWidth * PxCm);
	// No band (0.9, the person: "no more sludge band"): between the wheels no height is covered all along,
	// it thins upward, and the arches carry far more than mid-door at the same height.
	{
		double WorstRow = 0, Low = 0, High = 0;
		int NLow = 0, NHigh = 0;
		for (int Y = 0; Y < H; ++Y)
		{
			const double Z = 170 - (Y + 0.5) * PxCm;
			if (Z < 12 || Z > 90) continue;
			int Got = 0, All = 0;
			for (int X = int(170 / PxCm); X < int(270 / PxCm); ++X)
			{
				++All;
				Got += Fresh[size_t(Y) * W + X].Mud.x >= 0.5;
			}
			const double Share = double(Got) / All;
			WorstRow = std::max(WorstRow, Share);
			if (Z < 25) { Low += Share; ++NLow; }
			if (Z > 50) { High += Share; ++NHigh; }
		}
		Low /= std::max(1, NLow);
		High /= std::max(1, NHigh);
		int ArchGot = 0, ArchAll = 0;
		for (int Y = 0; Y < H; ++Y)
			for (int X = 0; X < W; ++X)
			{
				const FPixel& P = Fresh[size_t(Y) * W + X];
				for (double Hx : {FrontY, RearY})
				{
					const double Dx = P.Along - Hx, Dz = P.Height - HubZ, R = std::hypot(Dx, Dz) / Rad;
					if (R > 1.0 && R < 1.3 && Dx > 0 && Dz < Rad * 0.6)
					{
						++ArchAll;
						ArchGot += P.Mud.x >= 0.5;
					}
				}
			}
		const double Arch = ArchAll ? double(ArchGot) / ArchAll : 0;
		std::printf("       no band: mid-door the most covered row (12-90 cm up) is %.0f%% covered; 12-25 cm %.0f%%, 50-90 cm %.0f%%; "
			"behind the arches' lips %.0f%%\n", 100 * WorstRow, 100 * Low, 100 * High, 100 * Arch);
		SIMTEST_CHECK(WorstRow < 0.6, "no band: between the wheels no height is covered all along");
		SIMTEST_CHECK(Low > 1.5 * High + 0.01, "it thins up her panels");
		SIMTEST_CHECK(Arch > 0.5 && Arch > 2 * WorstRow, "packed round the arches, behind the wheels, far more than mid-door");
	}
	SIMTEST_CHECK(EdgeWidth < 2.0, "the mud's edges are crisp (under 2 px, half a cm, from paint to mud)");

	// Flicks: small pieces standing on their own between 20 and 130 cm up (the band mud's solid part is
	// below), round the arches more than in the middle of the door, many drawn out into tails, and those
	// tails pointing out from the nearest hub.
	const std::vector<FBlob> Bs = Blobs(Fresh, W, H, 20, 130);
	int Spots = 0, Tails = 0, NearArch = 0, MidDoor = 0, Behind = 0, Ahead = 0;
	double Along = 0;
	for (const FBlob& B : Bs)
	{
		if (B.Area < 2 || B.Area > 900) continue;
		++Spots;
		const double Df = std::hypot(B.Cx - FrontY, B.Cy - HubZ), Dr = std::hypot(B.Cx - RearY, B.Cy - HubZ);
		const double D = std::min(Df, Dr);
		if (D > Rad * 1.05 && D < Rad * 1.9) ++NearArch;
		if (B.Cx > 190 && B.Cx < 250 && B.Cy > 95) ++MidDoor;
		// Behind or ahead of the wheel it's nearest (her front at along 0: behind is further along).
		if (D < Rad * 3)
		{
			const double Hx = Df < Dr ? FrontY : RearY;
			if (B.Cx > Hx + Rad * 0.3) ++Behind;
			if (B.Cx < Hx - Rad * 0.3) ++Ahead;
		}
		if (B.Long > 2.2 * B.Short && B.Long * PxCm > 0.0 && B.Area >= 12)
		{
			++Tails;
			const double Hx = Df < Dr ? FrontY : RearY;
			const double Rx = B.Cx - Hx, Ry = B.Cy - HubZ, Rl = std::max(1e-6, std::hypot(Rx, Ry));
			Along += std::fabs((Rx * B.AxX + Ry * B.AxY) / Rl);
		}
	}
	const double Aligned = Tails ? Along / Tails : 0;
	std::printf("       %d spots on their own, %d round the arches, %d high mid-door; %d with tails, lined up with the way out from the hub %.2f\n",
		Spots, NearArch, MidDoor, Tails, Aligned);
	SIMTEST_CHECK(Spots >= 120, "splatter: well over a hundred separate spots of mud");
	SIMTEST_CHECK(NearArch >= 4 * std::max(1, MidDoor), "the spots gather round the wheel arches");
	std::printf("       %d spots behind a wheel, %d ahead of one\n", Behind, Ahead);
	SIMTEST_CHECK(Behind >= 3 * std::max(1, Ahead), "the flicks land behind each wheel (where the tread throws them), few ahead");
	SIMTEST_CHECK(Tails >= 8, "many flicks drawn out into streaks");
	SIMTEST_CHECK(Aligned > 0.8, "the streaks point out from the wheel that threw them");

	// Relief: the normal bent over mud (by its lumps and its edges), not over paint.
	double Sum = 0, Max = 0;
	int Nm = 0;
	for (const FPixel& P : Fresh)
		if (P.Mud.x > 0.5)
		{
			const double A = AngleDeg(P.Bent, float3(-1, 0, 0));
			Sum += A;
			Max = std::max(Max, A);
			++Nm;
		}
	const double Mean = Nm ? Sum / Nm : 0;
	std::printf("       relief: the normal over mud bent %.1f degrees on average, %.0f at most\n", Mean, Max);
	SIMTEST_CHECK(Mean > 3.0 && Max < 80.0, "the mud has relief (thickness shows in the light)");

	// Wet and dry: fresh it is all wet; drying it is patchy, wet in places and dry in others; dry, none wet.
	auto Share = [](const std::vector<FPixel>& Px, double Lo, double Hi) {
		int N = 0, In = 0;
		for (const FPixel& P : Px)
			if (P.Mud.x > 0.5)
			{
				++N;
				if (P.Mud.y >= Lo && P.Mud.y <= Hi) ++In;
			}
		return N ? double(In) / N : 0.0;
	};
	const double FreshWet = Share(Fresh, 0.6, 1), DryingWet = Share(Drying, 0.6, 1), DryingDry = Share(Drying, 0, 0.25), DryWet = Share(Dry, 0.01, 1);
	std::printf("       wet (over 0.6): fresh %.0f%%, drying %.0f%% (and %.0f%% dry), dry %.0f%% any wet\n", 100 * FreshWet, 100 * DryingWet,
		100 * DryingDry, 100 * DryWet);
	SIMTEST_CHECK(FreshWet > 0.85, "fresh from the bog it is wet nearly all over");
	SIMTEST_CHECK(DryingWet > 0.1 && DryingDry > 0.1, "drying, it is wet in patches and dry in others");
	SIMTEST_CHECK(DryWet == 0, "dry, none of it wet");
	// And wet mud is darker than dry.
	auto Lum = [](const std::vector<FPixel>& Px) {
		double S = 0;
		int N = 0;
		for (const FPixel& P : Px)
			if (P.Mud.x > 0.9)
			{
				S += P.Colour.x + P.Colour.y + P.Colour.z;
				++N;
			}
		return N ? S / N : 0.0;
	};
	SIMTEST_CHECK(Lum(Fresh) < 0.7 * Lum(Dry), "wet mud is darker than dry");

	// Far off (3 cm a pixel), no shimmering drops: flicks become a faint, even tint.
	// (Without the coat: the coat's atlas is the flung mud's own and drawn as it lies; this is the look's detail.)
	FScene FarS = Bog(0.9);
	FarS.CoatThick = 0;
	const std::vector<FPixel> Far = RenderSide(FarS, 3.0);
	const int Wf = int(Len / 3.0), Hf = int(170 / 3.0);
	Save("side_far", Far, Wf, Hf, 3.0);
	int Speckle = 0;
	for (int Y = 1; Y < Hf - 1; ++Y)
		for (int X = 1; X < Wf - 1; ++X)
		{
			const FPixel& P = Far[size_t(Y) * Wf + X];
			if (P.Height < 75) continue;
			if (P.Mud.x > 0.5 && Far[size_t(Y) * Wf + X + 1].Mud.x < 0.2 && Far[size_t(Y) * Wf + X - 1].Mud.x < 0.2) ++Speckle;
		}
	SIMTEST_CHECK(Speckle < 6, "far off, no single-pixel speckle (it would shimmer)");
}

void Wheels()
{
	SIMTEST_SECTION("Tools/wet/tyre_wet.hlsl: the whole wheel wet, drying in patches");
	const float4 Plane(0, 0, 1, -40);
	auto Ring = [&](double Line, double Wet, double Rain, double& Share, double& Mean) {
		int N = 0, In = 0;
		double S = 0;
		for (int A = 0; A < 360; ++A)
			for (int R = 0; R < 6; ++R)
				for (int Xs = 0; Xs < 3; ++Xs)
				{
					// Round the tread and across the rim's face, a 38 cm wheel 25 cm wide.
					const double An = A * 3.14159265 / 180, Rr = 14 + R * 4.8;
					const float3 P(-12.5 + Xs * 12.5, Rr * std::cos(An), Rr * std::sin(An));
					const double V = TyreWet(P, Plane, float(Line), float(Wet), float(Rain), 1);
					S += V;
					++N;
					if (V > 0.5) ++In;
				}
		Share = double(In) / N;
		Mean = S / N;
	};
	double Sh, Mn;
	Ring(12, 1.0, 0, Sh, Mn);
	std::printf("       out of a 12 cm puddle: %.0f%% of her wheel wet (mean %.2f)\n", 100 * Sh, Mn);
	SIMTEST_CHECK(Sh > 0.97, "just out of the water the whole wheel is wet, top too (not a band at the bottom)");
	Ring(12, 0.12, 0, Sh, Mn);
	std::printf("       drying: %.0f%% wet (mean %.2f)\n", 100 * Sh, Mn);
	SIMTEST_CHECK(Sh > 0.1 && Sh < 0.8, "drying, it dries in patches");
	Ring(12, 0.0, 0, Sh, Mn);
	SIMTEST_CHECK(Mn == 0, "dry: dry");
	Ring(0, 0.0, 0.8, Sh, Mn);
	SIMTEST_CHECK(Sh > 0.97, "rain wets it all");
	SIMTEST_CHECK(TyreWet(float3(0, 0, 0), Plane, 12, 1, 0, 0) < 0, "any other part: not a wheel (the wet line as before)");
}
} // namespace

// The mud builds up with time (0.11, the person: "it should build and build with time so that you can almost tell
// how long the vehicle has been in the mud"): her bands' dirt rises slowly (Sim/Wet/BodyWet), and the look shows
// each step of it, the fine spray first and the globs and caked arches later.
void BuildsUp()
{
	SIMTEST_SECTION("Building up: a little fine spray first, then more and more, the globs and caked arches last");
	const double Steps[5] = {0.04, 0.12, 0.3, 0.6, 1.0};
	double Was = -1, Cover[5] = {}, BigShare[5] = {};
	bool bRising = true;
	for (int I = 0; I < 5; ++I)
	{
		FScene S;
		const double D = Steps[I];
		S.Lo = float4(float(D), float(D * 0.85), float(D * 0.45), float(D * 0.15));
		const std::vector<FPixel> Px = RenderSide(S, 0.5);
		const int Wp = int(Len / 0.5), Hp = int(170 / 0.5);
		Cover[I] = CoverShare(Px);
		int Big = 0, All = 0;
		for (const FBlob& B : Blobs(Px, Wp, Hp, 0, 170))
		{
			++All;
			if (B.Area >= 8) ++Big;   // 2 cm² and over at half a cm a pixel
		}
		BigShare[I] = All ? double(Big) / All : 0.0;
		std::printf("       dirt %.2f: %.1f%% of her side covered; %.0f%% of its pieces 2 cm2 or more\n", D, 100 * Cover[I], 100 * BigShare[I]);
		if (Cover[I] <= Was * 1.15) bRising = false;
		Was = Cover[I];
		char Name[32];
		std::snprintf(Name, sizeof Name, "build_%d", I + 1);
		Save(Name, Px, Wp, Hp, 0.5);
	}
	SIMTEST_CHECK(Cover[0] > 0.0 && Cover[0] < 0.01, "a little mud: a few specks, under 1% of her side");
	SIMTEST_CHECK(bRising, "each step muddier than the last (so how muddy she is says how long she has been in it)");
	SIMTEST_CHECK(Cover[4] > 5 * Cover[1], "caked is many times a light spray");
	SIMTEST_CHECK(BigShare[0] < 0.25 && BigShare[0] < BigShare[4], "the first of it is fine spray; the bigger pieces come later");
}

// Her back (0.11, the person: "the mud splats up the back of the vehicles in large globs not fine spray"):
// a fine spray, many small specks thinning upward, no globs and no blotches.
void Back()
{
	SIMTEST_SECTION("Her back: a fine spray, no globs, no blotches");
	FScene S;
	S.Lo = float4(1.0, 0.85, 0.45, 0.15);
	S.Hi = float4(0.02, 0, 0, 0);
	int Wp = 0, Hp = 0;
	const std::vector<FPixel> Px = RenderFace(S, float3(-Wid / 2, Len, 0), float3(1, 0, 0), float3(0, 0, 1), Wid, 170, float3(0, 1, 0), 0.25, 0, Wp, Hp);
	Save("back_fresh", Px, Wp, Hp, 0.25);
	int Biggest = 0, Pieces = 0, Low = 0, High = 0;
	for (const FBlob& B : Blobs(Px, Wp, Hp, 35, 170))
	{
		++Pieces;
		Biggest = std::max(Biggest, B.Area);
		if (B.Cy < 70) ++Low;
		if (B.Cy > 100) ++High;
	}
	std::printf("       %d specks on her back above 35 cm (%d below 70 cm, %d above 1 m), the biggest %.2f cm2\n", Pieces, Low, High, Biggest * 0.0625);
	SIMTEST_CHECK(Pieces > 150, "a spray of mud up her back");
	SIMTEST_CHECK(Biggest * 0.0625 < 0.6, "all of it fine: no piece over 0.6 cm2 (0.10: blotches tens of cm across)");
	SIMTEST_CHECK(Low > 2 * High, "thinning upward");
}

// None in her cab and only a little in her engine bay (0.11, the person: "there should not be mud splatters
// inside the vehicle and only some in the engine bay").
void Inside()
{
	SIMTEST_SECTION("Where it can reach: none in her cab, a little in her engine bay, her outside as before");
	FScene S;
	S.Lo = float4(1.0, 0.85, 0.45, 0.15);
	S.Hi = float4(0.02, 0, 0, 0);
	int Wp = 0, Hp = 0;
	// Her outside, her left side, round the rear arch (as the side pictures).
	const double Outside = CoverShare(RenderFace(S, float3(-Wid / 2, RearY - 90, 0), float3(0, 1, 0), float3(0, 0, 1), 180, 120, float3(-1, 0, 0), 0.5, 0, Wp, Hp));
	// Her cab's left wall from inside, looking in toward her middle, from her floor up (62 cm, a Scout's).
	const double Wall = CoverShare(RenderFace(S, float3(-Wid / 2 + 3, 150, 62), float3(0, 1, 0), float3(0, 0, 1), 200, 100, float3(1, 0, 0), 0.5, 0, Wp, Hp));
	// Her cab floor, 62 cm up, looking up.
	const double Floor = CoverShare(RenderFace(S, float3(-70, 120, 62), float3(1, 0, 0), float3(0, 1, 0), 140, 200, float3(0, 0, 1), 0.5, 0, Wp, Hp));
	// A seat's side looking out toward her side, 45 cm in from it.
	const double Seat = CoverShare(RenderFace(S, float3(-Wid / 2 + 45, 160, 62), float3(0, 1, 0), float3(0, 0, 1), 60, 60, float3(-1, 0, 0), 0.5, 0, Wp, Hp));
	// Her dash, looking back along her toward her middle, from her floor up.
	const double Dash = CoverShare(RenderFace(S, float3(-80, 140, 62), float3(1, 0, 0), float3(0, 0, 1), 160, 80, float3(0, 1, 0), 0.5, 0, Wp, Hp));
	// Her cab's fittings (custom primitive data 7: 1000), even on a face that looks out.
	const double Fitting = CoverShare(RenderFace(S, float3(-Wid / 2, RearY - 90, 0), float3(0, 1, 0), float3(0, 0, 1), 180, 120, float3(-1, 0, 0), 0.5, 1000, Wp, Hp));
	// Her engine bay (2000), the same face.
	const double Bay = CoverShare(RenderFace(S, float3(-Wid / 2, RearY - 90, 0), float3(0, 1, 0), float3(0, 0, 1), 180, 120, float3(-1, 0, 0), 0.5, 2000, Wp, Hp));
	// The front of her rear mudguard, looking forward toward her middle but right by the wheel, low down.
	const double Guard = CoverShare(RenderFace(S, float3(-Wid / 2, RearY - Rad * 1.15, 0), float3(1, 0, 0), float3(0, 0, 1), 40, HubZ, float3(0, -1, 0), 0.5, 0, Wp, Hp));
	// A sill's top, on her very edge, low.
	const double Sill = CoverShare(RenderFace(S, float3(-Wid / 2, 140, 30), float3(1, 0, 0), float3(0, 1, 0), 8, 140, float3(0, 0, 1), 0.5, 0, Wp, Hp));
	std::printf("       covered: her outside %.1f%%; inside her cab: wall %.2f%%, floor %.2f%%, seat side %.2f%%, dash %.2f%%, fittings %.2f%%;\n"
		"       her engine bay %.1f%%; the front of her rear mudguard %.1f%%; a sill's top %.1f%%\n",
		100 * Outside, 100 * Wall, 100 * Floor, 100 * Seat, 100 * Dash, 100 * Fitting, 100 * Bay, 100 * Guard, 100 * Sill);
	SIMTEST_CHECK(Outside > 0.1, "her outside muddy round the arch");
	SIMTEST_CHECK(Wall == 0 && Floor == 0 && Dash == 0 && Fitting == 0, "none on her cab's walls, floor, dash or fittings");
	SIMTEST_CHECK(Seat == 0, "nor on a seat");
	SIMTEST_CHECK(Bay > 0.0 && Bay < 0.35 * Outside, "a little in her engine bay");
	SIMTEST_CHECK(Guard > 0.2, "but a mudguard's face by the wheel packs with it, whichever way it looks");
	SIMTEST_CHECK(Sill > 0.02, "and a sill's top gets some");
}

// The pressure washer: where the coat's A says her band mud is washed off, it is gone (0.8.0 / 0.9.0: the jet on
// her body took nothing off it, as her band mud is drawn from her bands and nothing else).
void Washed()
{
	SIMTEST_SECTION("Washed by the pressure washer: her band mud gone where the coat's A says");
	FScene S;
	S.Lo = float4(1.0, 0.85, 0.45, 0.15);
	S.Hi = float4(0.02, 0, 0, 0);
	auto Share = [](const std::vector<FPixel>& Px, int Wp, double Pxcm) {
		int All = 0, Got = 0;
		(void)Pxcm;
		// (Where her mud lies thickest: the arches' lips behind her wheels. There is no band mid-door.)
		for (int Y = 0; Y < int(Px.size()) / Wp; ++Y)
			for (int X = 0; X < Wp; ++X)
			{
				const FPixel& P = Px[size_t(Y) * Wp + X];
				bool Lip = false;
				for (const double Hx : {FrontY, RearY})
				{
					const double Dx = P.Along - Hx, Dz = P.Height - HubZ, R = std::hypot(Dx, Dz) / Rad;
					Lip = Lip || (R > 1.0 && R < 1.3 && Dx > 0 && Dz < Rad * 0.6);
				}
				if (!Lip) continue;
				++All;
				Got += P.Mud.x >= 0.5;
			}
		return All ? double(Got) / All : 0.0;
	};
	const double Was = Share(RenderSide(S, 1.0), int(Len), 1.0);
	S.Washed = 1.0;
	const double Now = Share(RenderSide(S, 1.0), int(Len), 1.0);
	std::printf("  band mud on the arches' lips: %.0f%% covered, washed %.0f%%\n", Was * 100, Now * 100);
	SIMTEST_CHECK(Was > 0.5, "her band mud packs the arches' lips");
	SIMTEST_CHECK(Now < 0.05, "washed there, it's gone");
	S.Washed = 0.5;
	const double Half = Share(RenderSide(S, 1.0), int(Len), 1.0);
	SIMTEST_CHECK(Half < Was, "half washed, less of it");
}

int main()
{
	std::error_code Ec;
	std::filesystem::create_directories("build/mud_look", Ec);
	Clean();
	Muddy();
	Wheels();
	Washed();
	BuildsUp();
	Back();
	Inside();
	return SimTest::Finish("mud_look_test");
}
