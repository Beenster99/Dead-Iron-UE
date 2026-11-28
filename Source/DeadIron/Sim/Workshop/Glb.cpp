#include "Workshop/Glb.h"

#include <cstring>
#include <fstream>
#include <iterator>

#include "Vehicle/SimJson.h"

namespace DeadIronWorkshop
{
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace GlbDetail
{
uint32_t U32(const uint8_t* P) { return uint32_t(P[0]) | (uint32_t(P[1]) << 8) | (uint32_t(P[2]) << 16) | (uint32_t(P[3]) << 24); }

bool Fail(std::string* Error, const char* Why)
{
	if (Error) *Error = Why;
	return false;
}

// An accessor's bytes: where they start in BIN, the stride, the count. False if it doesn't fit.
bool View(const Json& Doc, const std::vector<uint8_t>& Bin, size_t Bin0, size_t BinLen, int Accessor, size_t ElemSize, const uint8_t*& Out,
	size_t& Stride, size_t& Count, int& CompType)
{
	const Json* Accs = Doc.Get("accessors");
	const Json* Views = Doc.Get("bufferViews");
	if (!Accs || !Views || Accessor < 0 || size_t(Accessor) >= Accs->A.size()) return false;
	const Json& A = Accs->A[size_t(Accessor)];
	const int Vi = int(A.Num("bufferView", -1));
	if (Vi < 0 || size_t(Vi) >= Views->A.size()) return false;
	const Json& V = Views->A[size_t(Vi)];
	Count = size_t(A.Num("count"));
	CompType = int(A.Num("componentType"));
	const size_t Off = size_t(V.Num("byteOffset")) + size_t(A.Num("byteOffset"));
	const size_t Len = size_t(V.Num("byteLength"));
	Stride = size_t(V.Num("byteStride", 0));
	if (Stride == 0) Stride = ElemSize;
	if (Count == 0) return false;
	if (Off + Stride * (Count - 1) + ElemSize > size_t(V.Num("byteOffset")) + Len || Off + Stride * (Count - 1) + ElemSize > BinLen) return false;
	Out = Bin.data() + Bin0 + Off;
	return true;
}
} // namespace GlbDetail
using namespace GlbDetail;

bool ParseGlb(const std::vector<uint8_t>& B, std::vector<GlbPrimitive>& Out, std::string* Error)
{
	Out.clear();
	if (B.size() < 20 || std::memcmp(B.data(), "glTF", 4) != 0) return Fail(Error, "not a glb");
	size_t At = 12;
	std::string JsonText;
	size_t Bin0 = 0, BinLen = 0;
	while (At + 8 <= B.size())
	{
		const uint32_t Len = U32(&B[At]), Type = U32(&B[At + 4]);
		At += 8;
		if (At + Len > B.size()) return Fail(Error, "chunk runs past the end");
		if (Type == 0x4E4F534Au) JsonText.assign(reinterpret_cast<const char*>(&B[At]), Len);
		else if (Type == 0x004E4942u)
		{
			Bin0 = At;
			BinLen = Len;
		}
		At += (Len + 3) & ~size_t(3);
	}
	Json Doc;
	if (JsonText.empty() || !Json::Parse(JsonText, Doc, Error)) return Fail(Error, "no JSON chunk");
	const Json* Meshes = Doc.Get("meshes");
	const Json* Mats = Doc.Get("materials");
	if (!Meshes || !Meshes->IsArray()) return Fail(Error, "no meshes");
	for (const Json& M : Meshes->A)
	{
		const Json* Prims = M.Get("primitives");
		if (!Prims || !Prims->IsArray()) continue;
		for (const Json& P : Prims->A)
		{
			if (P.Num("mode", 4) != 4) continue;   // triangles only
			const Json* Attr = P.Get("attributes");
			if (!Attr || !Attr->Get("POSITION")) continue;
			GlbPrimitive G;
			const int Mi = int(P.Num("material", -1));
			if (Mats && Mi >= 0 && size_t(Mi) < Mats->A.size()) G.Material = Mats->A[size_t(Mi)].Str("name");
			const uint8_t* Src = nullptr;
			size_t Stride = 0, Count = 0;
			int Comp = 0;
			if (!View(Doc, B, Bin0, BinLen, int(Attr->Num("POSITION")), 12, Src, Stride, Count, Comp) || Comp != 5126) continue;
			G.Pos.resize(Count);
			for (size_t I = 0; I < Count; ++I)
			{
				float F[3];
				std::memcpy(F, Src + I * Stride, 12);
				G.Pos[I] = V3(F[0], F[1], F[2]);
			}
			// (The rest of each corner: floats, as many to a corner as given, or none.)
			auto Floats = [&](const char* Name, size_t N, std::vector<float>& Into) {
				if (!Attr->Get(Name)) return;
				const uint8_t* S2 = nullptr;
				size_t St2 = 0, C2 = 0;
				int Cp2 = 0;
				if (!View(Doc, B, Bin0, BinLen, int(Attr->Num(Name)), 4 * N, S2, St2, C2, Cp2) || Cp2 != 5126 || C2 != G.Pos.size()) return;
				Into.resize(C2 * N);
				for (size_t I = 0; I < C2; ++I) std::memcpy(&Into[I * N], S2 + I * St2, 4 * N);
			};
			std::vector<float> N3, B1, B2;
			Floats("NORMAL", 3, N3);
			for (size_t I = 0; I + 2 < N3.size(); I += 3) G.Nrm.push_back(V3(N3[I], N3[I + 1], N3[I + 2]));
			Floats("TEXCOORD_0", 2, G.Uv);
			Floats("TEXCOORD_1", 2, B1);
			Floats("TEXCOORD_2", 2, B2);
			if (B1.size() == B2.size() && !B1.empty())
			{
				G.Box.resize(B1.size() * 2);
				for (size_t I = 0; I * 2 < B1.size(); ++I)
				{
					G.Box[I * 4] = B1[I * 2], G.Box[I * 4 + 1] = B1[I * 2 + 1];
					G.Box[I * 4 + 2] = B2[I * 2], G.Box[I * 4 + 3] = B2[I * 2 + 1];
				}
			}
			Floats("COLOR_0", 3, G.Col);
			if (P.Get("indices"))
			{
				const int Ia = int(P.Num("indices"));
				const Json* Accs = Doc.Get("accessors");
				const int CT = Accs && size_t(Ia) < Accs->A.size() ? int(Accs->A[size_t(Ia)].Num("componentType")) : 0;
				const size_t Es = CT == 5121 ? 1 : (CT == 5123 ? 2 : 4);
				if (!View(Doc, B, Bin0, BinLen, Ia, Es, Src, Stride, Count, Comp)) continue;
				G.Idx.resize(Count);
				for (size_t I = 0; I < Count; ++I)
				{
					const uint8_t* E = Src + I * Stride;
					G.Idx[I] = Es == 1 ? E[0] : (Es == 2 ? uint32_t(E[0] | (E[1] << 8)) : U32(E));
				}
			}
			else
			{
				G.Idx.resize(G.Pos.size());
				for (size_t I = 0; I < G.Idx.size(); ++I) G.Idx[I] = uint32_t(I);
			}
			Out.push_back(std::move(G));
		}
	}
	return !Out.empty() || Fail(Error, "no triangles");
}

bool ReadGlb(const std::string& Path, std::vector<GlbPrimitive>& Out, std::string* Error)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F) return Fail(Error, "can't open");
	std::vector<uint8_t> Bytes((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
	return ParseGlb(Bytes, Out, Error);
}
} // namespace DeadIronWorkshop
