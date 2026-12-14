#include "Workshop/DISprayJob.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TextureResource.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkPaint.h"

namespace DISprayJobDetail
{
using DeadIronSim::V3;
using namespace DeadIronWorkshop;

V3 ToV3(const FVector& P) { return V3(P.X, P.Y, P.Z); }
FVector ToF(const V3& P) { return FVector(P.x, P.y, P.z); }
FLinearColor Lin(const Rgb& C) { return FLinearColor(float(C.R), float(C.G), float(C.B)); }

// Torque Shed's (TorqueSprayImpl::MakeAtlas, Send).
UTexture2D* MakeAtlas(int32 W, int32 H)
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

void Send(UTexture2D* T, const std::vector<uint8_t>& Bytes, int32 W, int32 Row0, int32 Rows)
{
	if (!T || Rows <= 0) return;
	const SIZE_T Pitch = SIZE_T(W) * 4;
	if (Pitch * SIZE_T(Row0 + Rows) > Bytes.size()) return;
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Pitch * Rows));
	FMemory::Memcpy(Copy, Bytes.data() + Pitch * Row0, Pitch * Rows);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, Row0, 0, 0, W, Rows);
	T->UpdateTextureRegions(0, 1, Region, uint32(Pitch), 4, Copy,
		[](uint8* Src, const FUpdateTextureRegion2D* R)
		{
			FMemory::Free(Src);
			delete R;
		});
}

// What the coat going on looks like (Torque Shed's LookOf for the overlay): bare steel coming up
// under the grit, primer grey, the colour in its finish, or a lacquer's clear layer.
struct FCoatLook
{
	FLinearColor Colour = FLinearColor(0.8f, 0.1f, 0.1f);
	float Rough = 0.15f, Metal = 0.f;
	bool bClear = false;
};

FCoatLook CoatLookOf(const Job& J)
{
	FCoatLook L;
	switch (J.Act)
	{
	case EAct::Blast:
		L.Colour = Lin(Palette::BareSteel());
		L.Rough = 0.55f;
		L.Metal = 1.f;
		break;
	case EAct::Prime:
		L.Colour = Lin(Palette::Primer());
		L.Rough = 0.75f;
		break;
	case EAct::Coat:
		if (Palette::IsLacquer(J.Finish))
		{
			L.bClear = true;
			L.Colour = FLinearColor(0.9f, 0.9f, 0.85f);
			L.Rough = J.Finish == "satin_clear" ? 0.35f : 0.04f;
		}
		else if (J.Finish == "enamel_silver")
		{
			L.Colour = FLinearColor(0.62f, 0.62f, 0.62f);
			L.Rough = 0.3f;
			L.Metal = 0.8f;
		}
		else
		{
			L.Colour = FLinearColor(0.03f, 0.03f, 0.03f);
			L.Rough = 0.12f;
		}
		break;
	case EAct::Paint:
	{
		// The colour as its finish draws it once it's on.
		PartFinish Wet;
		Wet.Colour = J.Colour;
		Wet.Finish = J.Finish.empty() ? std::string("gloss") : J.Finish;
		Wet.PaintQ = 1;
		const Look K = LookOf(Wet, Factory());
		// (sRGB palette into linear, as the part's own paint: DIWorkMaps PaintColor.)
		L.Colour = FLinearColor::FromSRGBColor(Lin(K.Colour).ToFColor(false));
		L.Rough = float(K.Roughness);
		L.Metal = Wet.Finish == "metallic" ? 0.35f : float(K.Metallic);
		break;
	}
	}
	return L;
}
} // namespace DISprayJobDetail
using namespace DISprayJobDetail;

FDISprayJob::~FDISprayJob() { End(); }

UMaterialInterface* FDISprayJob::CoatMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Mat;
	static bool bLooked = false;
	if (!bLooked)
	{
		bLooked = true;
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Workshop/Materials/M_SprayCoat.M_SprayCoat"));
		if (M) M->AddToRoot();
		else { UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: no M_SprayCoat (run Tools/ue_build_workshop.py): the coat won't show going on")); }
		Mat = M;
	}
	return Mat.Get();
}

bool FDISprayJob::Begin(UWorld* World, UStaticMeshComponent* C, FName InKind, FName InPart, const DeadIronWorkshop::Job& J, const TArray<const AActor*>& Ignore)
{
	End();
	if (!C) return false;
	const FDIPartShape* S = DIPartShapes::ShapeOf(InKind, InPart, C->GetStaticMesh());
	if (!S || S->PaintTris.Num() == 0) return false;
	PartKind = InKind;
	PartId = InPart;
	JobAsked = J;
	Cov = DeadIronWorkshop::Coverage();
	// (One stroke system for all three since the clip-style rework: the blaster's nozzle, or the guns' even fan.)
	Cov.T = J.Act == EAct::Blast ? Tool::Blaster() : (J.Act == EAct::Prime ? Tool::Primer() : Tool::Sprayer());
	InWorld = World;
	Ignored.Reset();
	for (const AActor* A : Ignore) Ignored.Add(A);
	Shown = C;
	// Its paintable surface (the mesh's own frame, cm): its work map's points (the same on every machine,
	// so what's laid here lands on the host's map point for point), and finer for the cubes it passes.
	const DeadIronWorkshop::WorkMap* Blank = FDIWorkMaps::Blank(InKind, InPart);
	if (!Blank) return false;
	std::vector<V3> Pos;
	Pos.reserve(size_t(S->PaintPos.Num()));
	for (const FVector& P : S->PaintPos) Pos.push_back(ToV3(P));
	std::vector<uint32_t> Idx;
	Idx.reserve(size_t(S->PaintTris.Num()));
	for (int32 I : S->PaintTris) Idx.push_back(uint32_t(I));
	const std::vector<V3>& Points = Blank->Points;
	const std::vector<V3>& Normals = Blank->Normals;
	std::vector<V3> Fine;
	SampleTriangles(Pos, Idx, Spray::Voxel * 0.6 * FMath::Max(1.0, Blank->Spacing / Spray::Cell), Fine, nullptr);
	Sent.assign(Points.size(), 0);
	MapCount = int32(Points.size());
	// Nothing else in the world in the jet's way (the floor, a stand, the trestle), as Torque Shed's trace.
	TWeakObjectPtr<UStaticMeshComponent> WeakC = C;
	TWeakObjectPtr<UWorld> WeakW = World;
	TArray<TWeakObjectPtr<const AActor>> Skip = Ignored;
	Cov.WorldClear = [WeakC, WeakW, Skip](const V3& P, const V3& D)
	{
		UStaticMeshComponent* M = WeakC.Get();
		UWorld* W = WeakW.Get();
		if (!M || !W) return true;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DISprayOpen), false);
		for (const TWeakObjectPtr<const AActor>& A : Skip)
			if (A.IsValid()) Params.AddIgnoredActor(A.Get());
		const FTransform& T = M->GetComponentTransform();
		const FVector Wp = T.TransformPosition(ToF(P)), Wd = T.TransformVectorNoScale(ToF(D)).GetSafeNormal();
		return !W->LineTraceTestByChannel(Wp + Wd * 2.5, Wp + Wd * 70.0, ECC_Visibility, Params);
	};
	if (!Cov.Setup(Points, Normals, Fine)) return false;
	TexA.Reset(MakeAtlas(Cov.AtlasW, Cov.AtlasH));
	TexB.Reset(MakeAtlas(Cov.AtlasW, Cov.AtlasH));
	Upload(true);   // (starts clear: a transient texture's first contents aren't)
	if (UMaterialInterface* Base = CoatMaterial())
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
		Mid.Reset(M);
		// The mask is in the mesh's own frame: the rows are the identity.
		M->SetVectorParameterValue(TEXT("Row0"), FLinearColor(1.f, 0.f, 0.f, 0.f));
		M->SetVectorParameterValue(TEXT("Row1"), FLinearColor(0.f, 1.f, 0.f, 0.f));
		M->SetVectorParameterValue(TEXT("Row2"), FLinearColor(0.f, 0.f, 1.f, 0.f));
		M->SetVectorParameterValue(TEXT("RowOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
		M->SetTextureParameterValue(TEXT("MaskA"), TexA.Get());
		M->SetTextureParameterValue(TEXT("MaskB"), TexB.Get());
		M->SetVectorParameterValue(TEXT("MaskOrigin"), FLinearColor(float(Cov.Origin.x), float(Cov.Origin.y), float(Cov.Origin.z), 0.f));
		M->SetVectorParameterValue(TEXT("MaskDims"), FLinearColor(float(Cov.Dims[0]), float(Cov.Dims[1]), float(Cov.Dims[2]), float(Cov.Grid)));
		M->SetVectorParameterValue(TEXT("AtlasSize"), FLinearColor(float(Cov.AtlasW), float(Cov.AtlasH), 0.f, 0.f));
		M->SetScalarParameterValue(TEXT("Voxel"), float(Cov.Vx));
		M->SetScalarParameterValue(TEXT("RunLevel"), float(Cov.T.RunLevel));
		const FCoatLook L = CoatLookOf(J);
		M->SetVectorParameterValue(TEXT("CoatColor"), L.Colour);
		M->SetScalarParameterValue(TEXT("CoatRough"), L.Rough);
		M->SetScalarParameterValue(TEXT("CoatMetal"), L.Metal);
		M->SetScalarParameterValue(TEXT("ClearLayer"), L.bClear ? 1.f : 0.f);
		// (What it goes over is drawn by the part's own paint material: nothing kept under here.)
		M->SetScalarParameterValue(TEXT("KeepUnder"), 0.f);
		M->SetVectorParameterValue(TEXT("UnderColor"), FLinearColor(0.5f, 0.5f, 0.5f, 0.f));
		M->SetScalarParameterValue(TEXT("UnderRough"), 0.85f);
		C->SetOverlayMaterial(M);
	}
	bLive = true;
	bBegun = false;
	Wet = 1.0;
	ApplyParams();
	UE_LOG(LogDIWorkshop, Log, TEXT("Workshop: job %d on %s %s: %d points, mask %dx%dx%d of %.1f cm"), int32(J.Act),
		*InKind.ToString(), *InPart.ToString(), int32(Cov.SurfacePoints().size()), Cov.Dims[0], Cov.Dims[1], Cov.Dims[2], Cov.Vx);
	return true;
}

void FDISprayJob::SetWash(float Grime)
{
	bWash = true;
	WashGrime = FMath::Clamp(Grime, 0.f, 1.f);
	// (Its own look drawn clean under the grime the overlay draws.)
	if (UStaticMeshComponent* C = Shown.Get())
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
			if (UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(C->GetMaterial(I)))
				if (D != Mid.Get()) D->SetScalarParameterValue(TEXT("Grime"), 0.f);
	ApplyParams();
}

void FDISprayJob::End()
{
	if (UStaticMeshComponent* C = Shown.Get())
		if (Mid.IsValid() && C->GetOverlayMaterial() == Mid.Get()) C->SetOverlayMaterial(nullptr);
	Shown.Reset();
	Mid.Reset();
	TexA.Reset();
	TexB.Reset();
	bLive = false;
	bWash = false;
	bHit = false;
}

void FDISprayJob::Step(float Dt, const FVector& Eye, const FVector& Dir, bool bFiring)
{
	UStaticMeshComponent* C = Shown.Get();
	if (!bLive || !C)
	{
		bLive = false;
		return;
	}
	// Into the part's own frame (it may be a loose part moving).
	const FTransform& T = C->GetComponentTransform();
	const V3 E = ToV3(T.InverseTransformPosition(Eye));
	const V3 D = ToV3(T.InverseTransformVectorNoScale(Dir).GetSafeNormal());
	V3 At, N;
	double Along = 0;
	bHit = Cov.SurfaceHit(E, D, Cov.HitWidth(), At, N, Along);
	if (bHit) HitAt = T.TransformPosition(ToF(At));
	const int32 Coated = Cov.Step(Dt, E, D, bHit, At, bFiring);
	if (Coated > 0 && !bBegun)
	{
		bBegun = true;
		ApplyParams();
	}
	SinceUpload += Dt;
	if (Cov.DirtyHi >= Cov.DirtyLo && SinceUpload >= 1.0 / 30.0) Upload(false);
	ApplyParams();
}

bool FDISprayJob::TakeWork(TArray<uint16>& OutIdx, TArray<uint8>& OutAmt, int32 Max)
{
	OutIdx.Reset();
	OutAmt.Reset();
	if (!bLive || MapCount <= 0) return false;
	// How far each of the map's points got (its best face, for a sheet open both sides).
	std::vector<uint8_t> Now(size_t(MapCount), 0);
	const std::vector<int>& Src = Cov.SourceOf();
	for (size_t I = 0; I < Src.size(); ++I)
	{
		const int S = Src[I];
		if (S < 0 || S >= MapCount) continue;
		const uint8_t A = uint8_t(FMath::Clamp(FMath::RoundToInt(Cov.CoverAt(I) * 255.f), 0, 255));
		Now[size_t(S)] = FMath::Max(Now[size_t(S)], A);
	}
	// What's gone on since it was last sent (a few levels' worth, or the last of it to full).
	for (int32 I = 0; I < MapCount && OutIdx.Num() < Max; ++I)
	{
		const uint8_t A = Now[size_t(I)], W = Sent[size_t(I)];
		if (A > W && (A - W >= 12 || A == 255))
		{
			OutIdx.Add(uint16(I));
			OutAmt.Add(A);
			Sent[size_t(I)] = A;
		}
	}
	return OutIdx.Num() > 0;
}

bool FDISprayJob::Hit(FVector& OutAt) const
{
	OutAt = HitAt;
	return bHit;
}

DeadIronWorkshop::Job FDISprayJob::Result() const
{
	DeadIronWorkshop::Job J = JobAsked;
	J.Quality = FMath::Max(0.001f, Quality());
	J.Runs = Runs();
	return J;
}

void FDISprayJob::Upload(bool bAll)
{
	if (!TexA.IsValid() || !TexB.IsValid()) return;
	const int32 TileRows = FMath::DivideAndRoundUp(Cov.Dims[2], Cov.Grid);
	int32 Lo = Cov.DirtyLo, Hi = Cov.DirtyHi;
	if (bAll)
	{
		Lo = 0;
		Hi = TileRows - 1;
	}
	Hi = FMath::Min(Hi, TileRows - 1);
	if (Hi < Lo) return;
	const int32 Row0 = Lo * Cov.Dims[1], Rows = (Hi - Lo + 1) * Cov.Dims[1];
	Send(TexA.Get(), Cov.BytesA, Cov.AtlasW, Row0, FMath::Min(Rows, Cov.AtlasH - Row0));
	Send(TexB.Get(), Cov.BytesB, Cov.AtlasW, Row0, FMath::Min(Rows, Cov.AtlasH - Row0));
	Cov.ClearDirty();
	SinceUpload = 0;
}

void FDISprayJob::ApplyParams()
{
	UMaterialInstanceDynamic* M = Mid.Get();
	UStaticMeshComponent* C = Shown.Get();
	if (!M || !C) return;
	// Which way is up in the part's frame (drips run down).
	const FVector Up = C->GetComponentTransform().InverseTransformVectorNoScale(FVector::UpVector);
	M->SetVectorParameterValue(TEXT("UpInModel"), FLinearColor(float(Up.X), float(Up.Y), float(Up.Z), 0.f));
	// (Primer goes on and dries dead matt: a wet film's mirror gloss on it drew a silvery fringe round the
	// sprayed patch, where the coarse coat's specks run past the fine mask's edge. 0.16.0, the person: "a sort
	// of silvery edge to the area which is being sprayed and its distracting".)
	const bool bMatt = JobAsked.Act == EAct::Blast || JobAsked.Act == EAct::Prime;
	M->SetScalarParameterValue(TEXT("Wet"), bMatt ? 0.f : float(Wet));
	M->SetScalarParameterValue(TEXT("Scan"), 0.f);
	M->SetScalarParameterValue(TEXT("ScanT"), 0.f);
	M->SetScalarParameterValue(TEXT("Flash"), 0.f);
	M->SetScalarParameterValue(TEXT("Begun"), bBegun ? 1.f : 0.f);
	// Blasting a part whose fine mask is showing: the mask is the surface coming up, a millimetre at a time,
	// and the coarse coat over it only a pale haze across the panel (build 26's rebuilt wing: "the surface
	// isn't changing at all"). The coat stays for primer and paint (wet film, runs) and for a part with no mask.
	M->SetScalarParameterValue(TEXT("Wash"), bWash ? 1.f : 0.f);
	M->SetScalarParameterValue(TEXT("WashGrime"), WashGrime);
	const UDIWorkPaintSubsystem* Fine = UDIWorkPaintSubsystem::Get(C);
	// Priming and painting likewise: the fine mask draws the coat speck by speck (a first pass a mist, then
	// solid), so the coarse coat over it only added a glossy, silvery halo past the work's edge (0.16.0, the
	// person, of primer and paint both). Its runs and wet film stay for a part with no fine mask.
	const bool bHide = !bWash && Fine && Fine->HasMask(C) && !Fine->IsBroken(C);
	UMaterialInterface* Want = bHide ? nullptr : static_cast<UMaterialInterface*>(M);
	if (C->GetOverlayMaterial() != Want && (C->GetOverlayMaterial() == M || C->GetOverlayMaterial() == nullptr)) C->SetOverlayMaterial(Want);
}
