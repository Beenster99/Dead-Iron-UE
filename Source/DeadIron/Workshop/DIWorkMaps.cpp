#include "Workshop/DIWorkMaps.h"
#include "Vehicle/DIPartIds.h"

#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Workshop/DIPartShapes.h"

namespace DIWorkSim = DeadIronWorkshop;

namespace DIWorkMapsDetail
{
using DeadIronSim::V3;
using DeadIronWorkshop::WorkMap;

std::string Std(FName N) { return DIPartIds::Std(N); }

TMap<FName, TSharedPtr<WorkMap>>& Blanks()
{
	static TMap<FName, TSharedPtr<WorkMap>> B;
	return B;
}

FLinearColor Lin(const DIWorkSim::Rgb& C) { return FLinearColor(float(C.R), float(C.G), float(C.B)); }

UTexture2D* MakeTex(int32 W, int32 H)
{
	UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (!T) return nullptr;
	T->SRGB = false;
	T->Filter = TF_Bilinear;
	T->AddressX = TA_Clamp;
	T->AddressY = TA_Clamp;
	T->NeverStream = true;
	T->UpdateResource();
	return T;
}

void Send(UTexture2D* T, const std::vector<uint8_t>& Bytes, int32 W, int32 H)
{
	if (!T || W <= 0 || H <= 0 || Bytes.size() < size_t(W) * H * 4) return;
	const SIZE_T Size = SIZE_T(W) * H * 4;
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Size));
	FMemory::Memcpy(Copy, Bytes.data(), Size);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, W, H);
	T->UpdateTextureRegions(0, 1, Region, uint32(W * 4), 4, Copy,
		[](uint8* Src, const FUpdateTextureRegion2D* R)
		{
			FMemory::Free(Src);
			delete R;
		});
}
} // namespace DIWorkMapsDetail

const DIWorkSim::WorkMap* FDIWorkMaps::Blank(FName Kind, FName Part)
{
	if (Kind.IsNone() || Part.IsNone()) return nullptr;   // (not known yet: nothing kept for it)
	const FName Key(*(Kind.ToString() + TEXT("/") + Part.ToString()));
	if (TSharedPtr<DIWorkSim::WorkMap>* Found = DIWorkMapsDetail::Blanks().Find(Key)) return Found->IsValid() ? Found->Get() : nullptr;
	TSharedPtr<DIWorkSim::WorkMap>& Slot = DIWorkMapsDetail::Blanks().Add(Key);
	const FDIPartShape* S = DIPartShapes::ShapeOf(Kind, Part);
	if (!S || S->PaintTris.Num() == 0) return nullptr;
	std::vector<DeadIronSim::V3> Pos;
	Pos.reserve(size_t(S->PaintPos.Num()));
	for (const FVector& P : S->PaintPos) Pos.push_back(DeadIronSim::V3(P.X, P.Y, P.Z));
	std::vector<uint32_t> Idx;
	Idx.reserve(size_t(S->PaintTris.Num()));
	for (int32 I : S->PaintTris) Idx.push_back(uint32_t(I));
	TSharedPtr<DIWorkSim::WorkMap> M = MakeShared<DIWorkSim::WorkMap>();
	if (!M->Setup(Pos, Idx)) return nullptr;
	Slot = M;
	return M.Get();
}

FDIWorkMaps::FEntry* FDIWorkMaps::Ensure(FName Kind, FName Part)
{
	if (TSharedPtr<FEntry>* Found = Maps.Find(Part)) return Found->Get();
	const DIWorkSim::WorkMap* B = Blank(Kind, Part);
	if (!B) return nullptr;
	TSharedPtr<FEntry> E = MakeShared<FEntry>();
	E->Map = *B;
	Maps.Add(Part, E);
	return E.Get();
}

void FDIWorkMaps::FromRep(FName Kind, const TArray<FDIWorkChunk>& Chunks, const TArray<FDIWorkPaint>& Paints)
{
	// Laid again from what arrived (a few thousand bytes a part); only the parts that differ are redrawn.
	TSet<FName> Seen;
	for (const FDIWorkChunk& C : Chunks) Seen.Add(C.Part);
	for (auto It = Maps.CreateIterator(); It; ++It)
		if (!Seen.Contains(It.Key()))
		{
			Changed.Add(It.Key());
			DoneKeys.Remove(It.Key());
			It.RemoveCurrent();
		}
	for (const FName& P : Seen)
	{
		FEntry* E = Ensure(Kind, P);
		if (!E) continue;
		const std::vector<uint8_t> B0 = E->Map.Bare, P0 = E->Map.Primer, C0 = E->Map.Paint;
		const int Col0 = E->Map.PaintColour;
		const std::string Fin0 = E->Map.PaintFinish;
		E->Map.Clear();
		for (const FDIWorkChunk& C : Chunks)
			if (C.Part == P) E->Map.SetChunk(C.Chunk, C.Bytes.GetData(), size_t(C.Bytes.Num()));
		for (const FDIWorkPaint& W : Paints)
			if (W.Part == P)
			{
				E->Map.PaintColour = W.Colour;
				E->Map.PaintFinish = DIWorkMapsDetail::Std(W.Finish);
			}
		if (B0 != E->Map.Bare || P0 != E->Map.Primer || C0 != E->Map.Paint || Col0 != E->Map.PaintColour || Fin0 != E->Map.PaintFinish)
		{
			E->bDirty = true;
			Changed.Add(P);
		}
	}
}

FString FDIWorkMaps::KeyOf(const DIWorkSim::Job& J)
{
	return FString::Printf(TEXT("%d %d %hs"), int32(J.Act), J.Act == DIWorkSim::EAct::Paint ? J.Colour : -1, J.Act == DIWorkSim::EAct::Paint ? J.Finish.c_str() : "");
}

bool FDIWorkMaps::HostIsDone(FName Part, const DIWorkSim::Job& J) const
{
	const FString* K = DoneKeys.Find(Part);
	return K && *K == KeyOf(J);
}

void FDIWorkMaps::HostSetDone(FName Part, const DIWorkSim::Job& J) { DoneKeys.Add(Part, KeyOf(J)); }
void FDIWorkMaps::HostClearDone(FName Part) { DoneKeys.Remove(Part); }

bool FDIWorkMaps::HostLay(FName Kind, FName Part, const DIWorkSim::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt, TArray<FDIWorkChunk>& Chunks, TArray<FDIWorkPaint>& Paints)
{
	FEntry* E = Ensure(Kind, Part);
	if (!E || Idx.Num() != Amt.Num() || J.Act == DIWorkSim::EAct::Coat) return false;
	std::vector<uint32_t> I(size_t(Idx.Num()));
	std::vector<uint8_t> A(size_t(Amt.Num()));
	TSet<int32> Touched;
	for (int32 K = 0; K < Idx.Num(); ++K)
	{
		I[size_t(K)] = Idx[K];
		A[size_t(K)] = Amt[K];
		Touched.Add(int32(Idx[K]) / DIWorkSim::WorkMap::ChunkPoints);
	}
	const int OldColour = E->Map.PaintColour;
	const std::string OldFinish = E->Map.PaintFinish;
	if (E->Map.Lay(J.Act, I, A, J.Colour, J.Finish) == 0 && OldColour == E->Map.PaintColour && OldFinish == E->Map.PaintFinish) return false;
	E->bDirty = true;
	Changed.Add(Part);
	// (Other work on it: its finish is worked out again when that fills. More of the same changes nothing.)
	if (!HostIsDone(Part, J)) DoneKeys.Remove(Part);
	// The touched chunks into the replicated array (added the first time something is done on them).
	for (int32 C : Touched)
	{
		if (C < 0 || C >= E->Map.Chunks()) continue;
		const std::vector<uint8_t> B = E->Map.ChunkBytes(C);
		FDIWorkChunk* Into = Chunks.FindByPredicate([&](const FDIWorkChunk& W) { return W.Part == Part && W.Chunk == C; });
		if (!Into)
		{
			Into = &Chunks.AddDefaulted_GetRef();
			Into->Part = Part;
			Into->Chunk = int16(C);
		}
		Into->Bytes.SetNumUninitialized(int32(B.size()));
		FMemory::Memcpy(Into->Bytes.GetData(), B.data(), B.size());
	}
	if (J.Act == DIWorkSim::EAct::Paint)
	{
		FDIWorkPaint* P = Paints.FindByPredicate([&](const FDIWorkPaint& W) { return W.Part == Part; });
		if (!P)
		{
			P = &Paints.AddDefaulted_GetRef();
			P->Part = Part;
		}
		P->Colour = int8(E->Map.PaintColour);
		P->Finish = E->Map.PaintFinish.empty() ? NAME_None : FName(UTF8_TO_TCHAR(E->Map.PaintFinish.c_str()));
	}
	return true;
}

double FDIWorkMaps::Share(FName Part, DIWorkSim::EAct Act) const
{
	const TSharedPtr<FEntry>* E = Maps.Find(Part);
	return E ? (*E)->Map.Share(Act) : 0.0;
}

const DIWorkSim::WorkMap* FDIWorkMaps::Find(FName Part) const
{
	const TSharedPtr<FEntry>* E = Maps.Find(Part);
	return E ? &(*E)->Map : nullptr;
}

void FDIWorkMaps::Move(FName Part, TArray<FDIWorkChunk>& FromC, TArray<FDIWorkPaint>& FromP, TArray<FDIWorkChunk>& ToC, TArray<FDIWorkPaint>& ToP, FName ToPart)
{
	ToC.RemoveAll([&](const FDIWorkChunk& W) { return W.Part == ToPart; });
	ToP.RemoveAll([&](const FDIWorkPaint& W) { return W.Part == ToPart; });
	for (const FDIWorkChunk& W : FromC)
		if (W.Part == Part)
		{
			FDIWorkChunk& N = ToC.Add_GetRef(W);
			N.Part = ToPart;
		}
	for (const FDIWorkPaint& W : FromP)
		if (W.Part == Part)
		{
			FDIWorkPaint& N = ToP.Add_GetRef(W);
			N.Part = ToPart;
		}
	FromC.RemoveAll([&](const FDIWorkChunk& W) { return W.Part == Part; });
	FromP.RemoveAll([&](const FDIWorkPaint& W) { return W.Part == Part; });
}

void FDIWorkMaps::Remove(FName Part)
{
	if (Maps.Remove(Part)) Changed.Add(Part);
	DoneKeys.Remove(Part);
}

bool FDIWorkMaps::TakeChanged(float Dt, TArray<FName>& Out)
{
	Wait -= Dt;
	if (Changed.Num() == 0 || Wait > 0.f) return false;
	Wait = 0.1f;
	Out = Changed.Array();
	Changed.Reset();
	return true;
}

const FDIWorkDraw* FDIWorkMaps::Draw(FName Part)
{
	TSharedPtr<FEntry>* Found = Maps.Find(Part);
	if (!Found) return nullptr;
	FEntry& E = **Found;
	if (E.bDirty)
	{
		E.bDirty = false;
		E.bAny = E.Map.Any();
		if (E.bAny)
		{
			DIWorkSim::WorkAtlas A;
			A.Build(E.Map);
			if (!E.Tex.IsValid() || E.Tex->GetSizeX() != A.W || E.Tex->GetSizeY() != A.H) E.Tex.Reset(DIWorkMapsDetail::MakeTex(A.W, A.H));
			DIWorkMapsDetail::Send(E.Tex.Get(), A.Bytes, A.W, A.H);
			E.D.Tex = E.Tex.Get();
			E.D.Origin = FVector(A.Origin.x, A.Origin.y, A.Origin.z);
			E.D.Dims = FIntVector(A.Dims[0], A.Dims[1], A.Dims[2]);
			E.D.Grid = A.Grid;
			E.D.Size = FIntPoint(A.W, A.H);
			E.D.Voxel = float(A.Vx);
			E.D.bFull[0] = E.Map.Share(DIWorkSim::EAct::Blast) >= 0.999;
			E.D.bFull[1] = E.Map.Share(DIWorkSim::EAct::Prime) >= 0.999;
			E.D.bFull[2] = E.Map.Share(DIWorkSim::EAct::Paint) >= 0.999;
			// The painted areas' look: its colour in its finish, as the whole part would be.
			if (E.Map.PaintColour >= 0)
			{
				DIWorkSim::PartFinish Wet;
				Wet.Colour = E.Map.PaintColour;
				Wet.Finish = E.Map.PaintFinish.empty() ? std::string("gloss") : E.Map.PaintFinish;
				Wet.PaintQ = 1;
				const DIWorkSim::Look K = DIWorkSim::LookOf(Wet, DIWorkSim::Factory());
				// (The palette's colours are as you'd pick them on screen (sRGB): into linear for the material.
				// Build 26's purple flake, taken as linear, showed light pink.)
				E.D.PaintColor = FLinearColor::FromSRGBColor(DIWorkMapsDetail::Lin(K.Colour).ToFColor(false));
				E.D.PaintRough = float(K.Roughness);
				E.D.PaintMetal = float(K.Metallic);
				E.D.PaintFlake = Wet.Finish == "metallic" ? 1.f : 0.f;
			}
			E.D.bPaint = E.Map.PaintColour >= 0;
		}
	}
	return E.bAny && E.D.Tex ? &E.D : nullptr;
}
