#include "Workshop/DIWorkPaint.h"

#include "Async/Async.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"
#include "Rendering/StaticMeshVertexBuffer.h"
#include "StaticMeshResources.h"
#include "TextureResource.h"
#include "Sim/Workshop/FinePaint.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkshopLook.h"
#include "Workshop/DIWorkshopTypes.h"

namespace DIWorkPaintDetail
{
namespace FP = DeadIronWorkshop::FinePaint;

// The part's mesh, as the raster wants it (its own frame, cm). False if its CPU copy or its UV 3 is
// missing (the import gives every part both: Tools/vehicles/ue_import_vehicles.py).
bool ReadMesh(const UStaticMeshComponent* C, std::vector<DeadIronSim::V3>& Pos, std::vector<DeadIronSim::V3>& Nrm, std::vector<double>& U,
	std::vector<double>& V, std::vector<uint32_t>& Idx, double& Area)
{
	const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
	const FStaticMeshRenderData* RD = M ? M->GetRenderData() : nullptr;
	if (!RD || RD->LODResources.Num() == 0) return false;
	const FStaticMeshLODResources& L = RD->LODResources[0];
	const FPositionVertexBuffer& PB = L.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& SB = L.VertexBuffers.StaticMeshVertexBuffer;
	const uint32 N = PB.GetNumVertices();
	if (N == 0 || !PB.GetVertexData() || !SB.GetTangentData() || !SB.GetTexCoordData() || SB.GetNumTexCoords() <= 3 || SB.GetNumVertices() != N)
		return false;
	TArray<uint32> I;
	L.IndexBuffer.GetCopy(I);
	if (I.Num() < 3 || I.Num() != L.IndexBuffer.GetNumIndices()) return false;
	Pos.resize(N);
	Nrm.resize(N);
	U.resize(N);
	V.resize(N);
	for (uint32 K = 0; K < N; ++K)
	{
		const FVector3f P = PB.VertexPosition(K);
		const FVector4f Z = SB.VertexTangentZ(K);
		const FVector2f T = SB.GetVertexUV(K, 3);
		Pos[K] = DeadIronSim::V3(P.X, P.Y, P.Z);
		Nrm[K] = DeadIronSim::V3(Z.X, Z.Y, Z.Z);
		U[K] = T.X;
		V[K] = T.Y;
	}
	Idx.assign(I.GetData(), I.GetData() + I.Num());
	Area = 0;
	for (size_t T = 0; T + 2 < Idx.size(); T += 3)
	{
		const DeadIronSim::V3 A = Pos[Idx[T]], B = Pos[Idx[T + 1]], D = Pos[Idx[T + 2]];
		Area += 0.5 * (B - A).Cross(D - A).Length();
	}
	return true;
}

UTexture2D* MakeTex(int32 Res, EPixelFormat Fmt, const TCHAR* Name)
{
	UTexture2D* T = UTexture2D::CreateTransient(Res, Res, Fmt, MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), FName(Name)));
	if (!T) return nullptr;
	T->SRGB = false;
	// (Read texel for texel: a blend between two charts' points would be a point on neither.)
	T->Filter = TF_Nearest;
	T->AddressX = TA_Clamp;
	T->AddressY = TA_Clamp;
	T->CompressionSettings = Fmt == PF_FloatRGBA ? TC_HDR : TC_VectorDisplacementmap;
	T->NeverStream = true;
	T->UpdateResource();
	return T;
}

template <typename TElem>
void Send(UTexture2D* T, TArray<TElem>&& Data, int32 Res, int32 Bytes)
{
	if (!T) return;
	TArray<TElem>* Owned = new TArray<TElem>(MoveTemp(Data));
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Res, Res);
	T->UpdateTextureRegions(0, 1, Region, uint32(Res * Bytes), uint32(Bytes), reinterpret_cast<uint8*>(Owned->GetData()),
		[Owned](uint8*, const FUpdateTextureRegion2D* R)
		{
			delete Owned;
			delete R;
		});
}

// UDIWorkshopHands' firing to the brush's act (0 blast, 1 prime, 2 paint); -1 none.
int32 ActOf(uint8 Firing) { return Firing == 2 ? 0 : Firing == 3 ? 1 : Firing == 1 ? 2 : -1; }
} // namespace DIWorkPaintDetail

UDIWorkPaintSubsystem* UDIWorkPaintSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWorkPaintSubsystem>() : nullptr;
}

bool UDIWorkPaintSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIWorkPaintSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWorkPaintSubsystem, STATGROUP_Tickables); }

void UDIWorkPaintSubsystem::Deinitialize()
{
	for (TSharedPtr<FFine>& F : Fines)
		if (F.IsValid() && F->Pending.IsValid()) F->Pending.Wait();
	Fines.Reset();
	LastWork.Reset();
	Super::Deinitialize();
}

void UDIWorkPaintSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_DedicatedServer) return;
	++Frame;
	const double Now = W->GetTimeSeconds();
	for (int32 I = Fines.Num() - 1; I >= 0; --I)
	{
		FFine& F = *Fines[I];
		if (!F.C.IsValid() || (Now - F.LastUsed > IdleGone && !F.Pending.IsValid()))
		{
			Drop(I);
			continue;
		}
		// Its raster done on the worker: the textures made and the mask started.
		if (!F.bReady && F.Pending.IsValid() && F.Pending.IsReady())
		{
			TSharedPtr<FRaster> R = F.Pending.Get();
			F.Pending = TFuture<TSharedPtr<FRaster>>();
			if (R.IsValid() && R->Res > 0) Finish(F, *R);
			else
			{
				Drop(I);
				continue;
			}
		}
	}
	for (auto It = LastWork.CreateIterator(); It; ++It)
		if (!It->Key.IsValid()) It.RemoveCurrent();
	for (auto It = Broken.CreateIterator(); It; ++It)
		if (!It->IsValid()) It.RemoveCurrent();
}

UDIWorkPaintSubsystem::FFine* UDIWorkPaintSubsystem::Find(const UStaticMeshComponent* C) const
{
	for (const TSharedPtr<FFine>& F : Fines)
		if (F->C.Get() == C) return F.Get();
	return nullptr;
}

bool UDIWorkPaintSubsystem::IsBroken(const UStaticMeshComponent* C) const
{
	return C && Broken.Contains(TWeakObjectPtr<UStaticMeshComponent>(const_cast<UStaticMeshComponent*>(C)));
}

bool UDIWorkPaintSubsystem::HasMask(const UStaticMeshComponent* C, int32* OutRes) const
{
	const FFine* F = Find(C);
	if (!F || !F->bReady) return false;
	if (OutRes) *OutRes = F->Res;
	return true;
}

UDIWorkPaintSubsystem::FFine* UDIWorkPaintSubsystem::Start(UStaticMeshComponent* C)
{
	std::vector<DeadIronSim::V3> Pos, Nrm;
	std::vector<double> U, V;
	std::vector<uint32_t> Idx;
	double Area = 0;
	if (!DIWorkPaintDetail::ReadMesh(C, Pos, Nrm, U, V, Idx, Area))
	{
		UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: %s has no UV 3 or CPU copy (run Tools/vehicles/ue_import_vehicles.py): its fine work mask is off"),
			*GetNameSafe(C ? C->GetStaticMesh() : nullptr));
		return nullptr;
	}
	// Too many: the one left alone longest goes.
	while (Fines.Num() >= MaxParts)
	{
		int32 Oldest = 0;
		for (int32 I = 1; I < Fines.Num(); ++I)
			if (Fines[I]->LastUsed < Fines[Oldest]->LastUsed) Oldest = I;
		if (Fines[Oldest]->Pending.IsValid()) Fines[Oldest]->Pending.Wait();
		Drop(Oldest);
	}
	TSharedPtr<FFine> F = MakeShared<FFine>();
	F->C = C;
	F->LastUsed = GetWorld()->GetTimeSeconds();
	// (A minute's raster at 2048 square on the game thread would be a hitch: a worker does it.)
	F->Pending = Async(EAsyncExecution::ThreadPool,
		[Pos = MoveTemp(Pos), Nrm = MoveTemp(Nrm), U = MoveTemp(U), V = MoveTemp(V), Idx = MoveTemp(Idx), Area]() -> TSharedPtr<FRaster>
		{
			namespace FP = DeadIronWorkshop::FinePaint;
			TSharedPtr<FRaster> R = MakeShared<FRaster>();
			R->Res = FP::ResFor(Area);
			DeadIronSim::V3 Lo(1e30, 1e30, 1e30), Hi(-1e30, -1e30, -1e30);
			for (const DeadIronSim::V3& P : Pos)
			{
				Lo = DeadIronSim::V3(FMath::Min(Lo.x, P.x), FMath::Min(Lo.y, P.y), FMath::Min(Lo.z, P.z));
				Hi = DeadIronSim::V3(FMath::Max(Hi.x, P.x), FMath::Max(Hi.y, P.y), FMath::Max(Hi.z, P.z));
			}
			const DeadIronSim::V3 Mid = (Lo + Hi) * 0.5;
			R->Centre = FVector(Mid.x, Mid.y, Mid.z);
			const std::vector<FP::Texel> T = FP::UvRaster(Pos, Nrm, U, V, Idx, R->Res);
			const int32 Count = R->Res * R->Res;
			R->Pos.SetNumUninitialized(Count * 4);
			R->Nrm.SetNumUninitialized(Count * 4);
			for (int32 K = 0; K < Count; ++K)
			{
				const FP::Texel& X = T[size_t(K)];
				const DeadIronSim::V3 P = X.P - Mid;
				R->Pos[K * 4 + 0] = FFloat16(float(P.x));
				R->Pos[K * 4 + 1] = FFloat16(float(P.y));
				R->Pos[K * 4 + 2] = FFloat16(float(P.z));
				R->Pos[K * 4 + 3] = FFloat16(X.bOn ? 1.f : 0.f);
				auto Byte = [](double N) { return uint8(FMath::Clamp(FMath::RoundToInt((N * 0.5 + 0.5) * 255.0), 0, 255)); };
				// (BGRA.)
				R->Nrm[K * 4 + 0] = Byte(X.N.z);
				R->Nrm[K * 4 + 1] = Byte(X.N.y);
				R->Nrm[K * 4 + 2] = Byte(X.N.x);
				R->Nrm[K * 4 + 3] = X.bOn ? 255 : 0;
			}
			return R;
		});
	Fines.Add(F);
	return F.Get();
}

void UDIWorkPaintSubsystem::Finish(FFine& F, const FRaster& R)
{
	UWorld* W = GetWorld();
	if (!bBaseTried)
	{
		bBaseTried = true;
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Workshop/Materials/M_WorkBrush.M_WorkBrush"));
		BrushBase = M;
		if (!M)
		{ UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: no M_WorkBrush (run Tools/ue_build_workshop.py): the fine work mask is off")); }
	}
	if (!BrushBase || !W) return;
	F.Res = R.Res;
	F.Centre = R.Centre;
	F.On.Init(false, R.Res * R.Res);
	for (int32 K = 0; K < R.Res * R.Res; ++K) F.On[K] = R.Nrm[K * 4 + 3] != 0;
	F.Pos.Reset(DIWorkPaintDetail::MakeTex(R.Res, PF_FloatRGBA, TEXT("DIWorkPos")));
	F.Nrm.Reset(DIWorkPaintDetail::MakeTex(R.Res, PF_B8G8R8A8, TEXT("DIWorkNrm")));
	DIWorkPaintDetail::Send(F.Pos.Get(), TArray<FFloat16>(R.Pos), R.Res, int32(4 * sizeof(FFloat16)));
	DIWorkPaintDetail::Send(F.Nrm.Get(), TArray<uint8>(R.Nrm), R.Res, 4);
	for (int32 K = 0; K < 2; ++K)
	{
		UTextureRenderTarget2D* T = UKismetRenderingLibrary::CreateRenderTarget2D(W, R.Res, R.Res, RTF_RGBA16f, FLinearColor::Black, false);
		if (T)
		{
			T->Filter = TF_Bilinear;
			T->AddressX = TA_Clamp;
			T->AddressY = TA_Clamp;
			T->UpdateResourceImmediate(true);
		}
		F.RT[K].Reset(T);
	}
	F.Mid.Reset(UMaterialInstanceDynamic::Create(BrushBase, this));
	if (!F.Pos.IsValid() || !F.Nrm.IsValid() || !F.RT[0].IsValid() || !F.RT[1].IsValid() || !F.Mid.IsValid()) return;
	UMaterialInstanceDynamic* M = F.Mid.Get();
	M->SetTextureParameterValue(TEXT("PosTex"), F.Pos.Get());
	M->SetTextureParameterValue(TEXT("NrmTex"), F.Nrm.Get());
	M->SetVectorParameterValue(TEXT("PosCentre"), FLinearColor(float(F.Centre.X), float(F.Centre.Y), float(F.Centre.Z), 0.f));
	F.bReady = true;
	// Started from the work map (anything done on it before), and any layer it has filled taken whole.
	const FLastWork* L = LastWork.Find(F.C);
	if (L && L->Tex.IsValid())
	{
		SetWork(F);
		Pass(F, 1, FVector::ZeroVector, FVector::XAxisVector, 0, 0, 0, 0.f, FLinearColor::Transparent);
		const FLinearColor Take(L->bFull[0] ? 1.f : 0.f, L->bFull[1] ? 1.f : 0.f, L->bFull[2] ? 1.f : 0.f, 0.f);
		if (Take.R + Take.G + Take.B > 0) Pass(F, 2, FVector::ZeroVector, FVector::XAxisVector, 0, 0, 0, 0.f, Take);
		for (int32 K = 0; K < 3; ++K) F.bFull[K] = L->bFull[K];
	}
	else
	{
		UKismetRenderingLibrary::ClearRenderTarget2D(W, F.RT[F.Cur].Get(), FLinearColor::Black);
		Show(F, true);
	}
}

void UDIWorkPaintSubsystem::SetWork(FFine& F) const
{
	const FLastWork* L = LastWork.Find(F.C);
	UMaterialInstanceDynamic* M = F.Mid.Get();
	if (!L || !M) return;
	M->SetTextureParameterValue(TEXT("WorkMask"), L->Tex.Get());
	M->SetVectorParameterValue(TEXT("WorkOrigin"), FLinearColor(float(L->Origin.X), float(L->Origin.Y), float(L->Origin.Z), 0.f));
	M->SetVectorParameterValue(TEXT("WorkDims"), FLinearColor(float(L->Dims.X), float(L->Dims.Y), float(L->Dims.Z), float(L->Grid)));
	M->SetVectorParameterValue(TEXT("WorkAtlas"), FLinearColor(float(L->Size.X), float(L->Size.Y), 0.f, 0.f));
	M->SetScalarParameterValue(TEXT("WorkVoxel"), L->Voxel);
}

void UDIWorkPaintSubsystem::Pass(FFine& F, int32 Mode, const FVector& NozzleL, const FVector& DirL, int32 Act, double Tan, double Rate, float Dt, const FLinearColor& Take)
{
	UWorld* W = GetWorld();
	UMaterialInstanceDynamic* M = F.Mid.Get();
	if (!W || !M || !F.bReady) return;
	M->SetTextureParameterValue(TEXT("Prev"), F.RT[F.Cur].Get());
	M->SetScalarParameterValue(TEXT("Mode"), float(Mode));
	M->SetVectorParameterValue(TEXT("Nozzle"), FLinearColor(float(NozzleL.X), float(NozzleL.Y), float(NozzleL.Z), 0.f));
	M->SetVectorParameterValue(TEXT("Dir"), FLinearColor(float(DirL.X), float(DirL.Y), float(DirL.Z), 0.f));
	M->SetScalarParameterValue(TEXT("Act"), float(Act));
	M->SetScalarParameterValue(TEXT("Tan"), float(Tan));
	M->SetScalarParameterValue(TEXT("Rate"), float(Rate));
	M->SetScalarParameterValue(TEXT("Dt"), Dt);
	M->SetScalarParameterValue(TEXT("Seed"), float(Frame % 997));
	M->SetVectorParameterValue(TEXT("Take"), Take);
	const int32 Next = 1 - F.Cur;
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(W, F.RT[Next].Get(), M);
	F.Cur = Next;
	Show(F, true);
}

void UDIWorkPaintSubsystem::Show(FFine& F, bool bOn) const
{
	UStaticMeshComponent* C = F.C.Get();
	if (!C) return;
	for (int32 I = 0; I < C->GetNumMaterials(); ++I)
	{
		UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(I));
		if (!M || !DIWorkshopLook::IsLookBase(M->Parent)) continue;
		M->SetScalarParameterValue(TEXT("FineOn"), bOn && F.bReady ? 1.f : 0.f);
		if (bOn && F.bReady) M->SetTextureParameterValue(TEXT("FineMask"), F.RT[F.Cur].Get());
	}
}

void UDIWorkPaintSubsystem::Drop(int32 Index)
{
	if (!Fines.IsValidIndex(Index)) return;
	Show(*Fines[Index], false);
	Fines.RemoveAt(Index);
}

void UDIWorkPaintSubsystem::Brush(UStaticMeshComponent* C, const FVector& Nozzle, const FVector& Dir, uint8 Firing, float Dt)
{
	namespace FP = DeadIronWorkshop::FinePaint;
	const int32 Act = DIWorkPaintDetail::ActOf(Firing);
	if (!C || Act < 0 || Dt <= 0.f || !GetWorld()) return;
	if (Broken.Contains(TWeakObjectPtr<UStaticMeshComponent>(C))) return;
	FFine* F = Find(C);
	if (!F) F = Start(C);
	if (!F)
	{
		// (No UV 3 or CPU copy: said once, and it stays on its work map.)
		Broken.Add(TWeakObjectPtr<UStaticMeshComponent>(C));
		return;
	}
	F->LastUsed = GetWorld()->GetTimeSeconds();
	if (!F->bReady) return;
	// Once, after a few seconds of jet close on it: is it showing? If not (its unwrap or its material not
	// taking the brush), it goes back to the 2 cm work map, which follows the rules' coverage, rather than
	// show nothing at all.
	if (!F->bProven && C->Bounds.GetBox().ComputeSquaredDistanceToPoint(Nozzle) < FMath::Square(ProofReach))
	{
		F->Brushed += FMath::Min(Dt, 0.05f);
		if (F->Brushed >= BrushProof)
		{
			const double Share = ShareNow(C, Act, 0.25f);
			if (Share >= 0.0 && Share < 0.001)
			{
				UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: %s's fine mask isn't taking the jet (%.2f%% after %.0f s close): drawn from its work map instead"),
					*GetNameSafe(C->GetStaticMesh()), Share * 100.0, F->Brushed);
				Broken.Add(TWeakObjectPtr<UStaticMeshComponent>(C));
				Drop(Fines.IndexOfByPredicate([F](const TSharedPtr<FFine>& X) { return X.Get() == F; }));
				return;
			}
			F->bProven = true;
			UE_LOG(LogDIWorkshop, Log, TEXT("Workshop: %s's fine mask takes the jet (%.2f%% after %.0f s)"), *GetNameSafe(C->GetStaticMesh()), Share * 100.0, F->Brushed);
		}
	}
	// (In the part's own frame, as its raster is.)
	const FTransform& X = C->GetComponentTransform();
	const FVector NL = X.InverseTransformPosition(Nozzle);
	const FVector DL = X.InverseTransformVectorNoScale(Dir).GetSafeNormal();
	const bool bBlast = Act == 0;
	// (A long frame is cut short: no great blot from a hitch.)
	// (Primer at its own, slower build than colour: 0.13.0, "the primer seemed to go on far too quickly".)
	const double Rate = bBlast ? FP::BlastRate : (Act == 1 ? FP::PrimeRate : FP::GunRate);
	Pass(*F, 0, NL, DL, Act, bBlast ? FP::BlastTan : FP::GunTan, Rate, FMath::Min(Dt, 0.05f), FLinearColor::Transparent);
}

void UDIWorkPaintSubsystem::Bind(UStaticMeshComponent* C, const FDIWorkDraw* Work)
{
	UDIWorkPaintSubsystem* S = C ? Get(C) : nullptr;
	if (!S) return;
	if (S->Broken.Contains(TWeakObjectPtr<UStaticMeshComponent>(C))) return;
	if (Work && Work->Tex)
	{
		FLastWork& L = S->LastWork.FindOrAdd(C);
		L.Tex = Work->Tex;
		L.Origin = Work->Origin;
		L.Dims = Work->Dims;
		L.Grid = Work->Grid;
		L.Size = Work->Size;
		L.Voxel = Work->Voxel;
		for (int32 K = 0; K < 3; ++K) L.bFull[K] = Work->bFull[K];
	}
	else S->LastWork.Remove(C);
	FFine* F = S->Find(C);
	if (!F || !F->bReady) return;
	// The layers the map has just filled, taken all over (a part finished at 80 % shows done everywhere).
	const FLastWork* L = S->LastWork.Find(C);
	bool bNew[3] = {false, false, false};
	for (int32 K = 0; K < 3; ++K)
	{
		const bool bNow = L && L->bFull[K];
		bNew[K] = bNow && !F->bFull[K];
		F->bFull[K] = bNow;
	}
	if (bNew[0] || bNew[1] || bNew[2])
	{
		S->SetWork(*F);
		S->Pass(*F, 2, FVector::ZeroVector, FVector::XAxisVector, 0, 0, 0, 0.f, FLinearColor(bNew[0] ? 1.f : 0.f, bNew[1] ? 1.f : 0.f, bNew[2] ? 1.f : 0.f, 0.f));
	}
	else S->Show(*F, true);
}

double UDIWorkPaintSubsystem::ShareNow(const UStaticMeshComponent* C, int32 Act, float Least) const
{
	const FFine* F = Find(C);
	if (!F || !F->bReady || Act < 0 || Act > 2) return -1.0;
	UTextureRenderTarget2D* T = F->RT[F->Cur].Get();
	FTextureRenderTargetResource* R = T ? T->GameThread_GetRenderTargetResource() : nullptr;
	if (!R) return -1.0;
	TArray<FLinearColor> Px;
	if (!R->ReadLinearColorPixels(Px) || Px.Num() == 0) return -1.0;
	// (Against the part's own texels, from its raster: those off it never change.)
	int64 On = 0, Got = 0;
	const int32 N = FMath::Min(Px.Num(), F->On.Num());
	for (int32 K = 0; K < N; ++K)
	{
		if (!F->On[K]) continue;
		++On;
		const FLinearColor& P = Px[K];
		if ((Act == 0 ? P.R : Act == 1 ? P.G : P.B) >= Least) ++Got;
	}
	return On > 0 ? double(Got) / double(On) : 0.0;
}
