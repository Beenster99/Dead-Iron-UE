#include "Workshop/DIWorkshopLook.h"

#include "DeadIron.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Condition/DIConditionLook.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkPaint.h"

namespace DIWorkshopLook
{
UMaterialInterface* PaintMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Mat;
	static bool bLooked = false;
	if (!bLooked)
	{
		bLooked = true;
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Workshop/Materials/M_DIVehiclePaint.M_DIVehiclePaint"));
		if (M) M->AddToRoot();
		else { UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: no M_DIVehiclePaint (run Tools/ue_build_workshop.py): paint, primer and rust won't show")); }
		Mat = M;
	}
	return Mat.Get();
}

UMaterialInterface* SurfaceMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> Mat;
	static bool bLooked = false;
	if (!bLooked)
	{
		bLooked = true;
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Workshop/Materials/M_DIVehicleSurface.M_DIVehicleSurface"));
		if (M) M->AddToRoot();
		else { UE_LOG(LogDIWorkshop, Warning, TEXT("Workshop: no M_DIVehicleSurface (run Tools/surfaces/ue_build_surfaces.py, then Tools/ue_build_workshop.py): rebuilt trucks wear M_DIVehiclePaint")); }
		Mat = M;
	}
	return Mat.Get();
}

// The part's baked wear map (Tools/vehicles/wear/bake_wear.py, imported by Tools/vehicles/ue_import_vehicles.py):
// /Game/Vehicles/<Kind>/SM_<Kind>_<part> has /Game/Vehicles/<Kind>/Wear/T_<Kind>_<part>_Wear. Null when it has none
// (the surface then guesses its wear from the piece's rust box, as before).
// (Loaded without blocking: a LoadObject here, mid-tick in the look pass, flushed every async load, and build
// 30's bay test crashed reading a box trailer part's slot names in that same pass, 8 Dec 2026.) bReady false
// while it is on its way.
static UTexture* WearBakeFor(const UStaticMeshComponent* C, bool& bReady)
{
	bReady = true;
	const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
	if (!Mesh) return nullptr;
	static TMap<FString, TWeakObjectPtr<UTexture>> Found;
	static TSet<FString> Missing, Pending;
	const FString Pkg = Mesh->GetOutermost()->GetName();
	if (Missing.Contains(Pkg)) return nullptr;
	if (const TWeakObjectPtr<UTexture>* T = Found.Find(Pkg))
		if (T->IsValid()) return T->Get();
	FString Folder, Name;
	if (!Pkg.Split(TEXT("/"), &Folder, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !Name.StartsWith(TEXT("SM_")))
	{
		Missing.Add(Pkg);
		return nullptr;
	}
	const FString Tex = TEXT("T_") + Name.Mid(3) + TEXT("_Wear");
	const FString TexPkg = FString::Printf(TEXT("%s/Wear/%s"), *Folder, *Tex);
	const FString TexPath = FString::Printf(TEXT("%s.%s"), *TexPkg, *Tex);
	if (UTexture* T = FindObject<UTexture>(nullptr, *TexPath))
	{
		T->AddToRoot();
		Found.Add(Pkg, T);
		return T;
	}
	if (!FPackageName::DoesPackageExist(TexPkg))
	{
		Missing.Add(Pkg);
		return nullptr;
	}
	bReady = false;
	if (!Pending.Contains(Pkg))
	{
		Pending.Add(Pkg);
		LoadPackageAsync(TexPkg, FLoadPackageAsyncDelegate::CreateLambda(
			[Pkg, TexPath](const FName&, UPackage*, EAsyncLoadingResult::Type) {
				Pending.Remove(Pkg);
				if (UTexture* T = FindObject<UTexture>(nullptr, *TexPath))
				{
					T->AddToRoot();
					Found.Add(Pkg, T);
				}
				else Missing.Add(Pkg);
			}));
	}
	return nullptr;
}

UMaterialInterface* MaterialFor(const UStaticMeshComponent* C)
{
	const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
	if (DIPartShapes::IsRebuilt(Mesh))
		if (UMaterialInterface* S = SurfaceMaterial()) return S;
	return PaintMaterial();
}

bool IsLookBase(const UMaterialInterface* M)
{
	return M && (M == PaintMaterial() || M == SurfaceMaterial());
}

FDIPartFinish Starting(FName Part, float Age)
{
	FDIPartFinish F;
	F.Part = Part;
	F.Rust = FMath::Clamp(Age * 0.6f, 0.f, 1.f);
	F.Grime = FMath::Clamp(0.15f + Age * 0.5f, 0.f, 1.f);
	return F;
}

bool Apply(UStaticMeshComponent* C, FName Kind, FName Part, const FDIPartFinish& F, const FDIWorkDraw* Work)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DIWorkshopLook_Apply);
	UMaterialInterface* Base = MaterialFor(C);
	if (!C || !Base) return true;
	// (A mesh still being loaded has no slot names to read yet: garbage ones crashed build 30's bay test.)
	if (const UStaticMesh* Mesh = C->GetStaticMesh();
		Mesh && (Mesh->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad | RF_NeedPostLoadSubobjects) || Mesh->HasAnyInternalFlags(EInternalObjectFlags_AsyncLoading)))
	{
		UE_LOG(LogDeadIron, Verbose, TEXT("[DeadIron] look: %s's %s waits for its mesh to load"), *Kind.ToString(), *Part.ToString());
		return false;
	}
	// Her surfaces as Dead Iron drew them, by tag.
	const DeadIronWorkshop::Register* Reg = DIPartShapes::RegisterOf(Kind);
	const std::vector<DeadIronWorkshop::Surface>* Surfaces = nullptr;
	if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) Surfaces = &P->Surfaces;
	else if (Reg)
		for (const DeadIronWorkshop::Fixed& S : Reg->Shells)
			if (FName(UTF8_TO_TCHAR(S.Id.c_str())) == Part) Surfaces = &S.Surfaces;
	const DeadIronWorkshop::PartFinish Sim = F.ToSim();
	bool bWearReady = true;
	UTexture* Wear = Base == SurfaceMaterial() ? WearBakeFor(C, bWearReady) : nullptr;
	if (!bWearReady)
	{
		UE_LOG(LogDeadIron, Verbose, TEXT("[DeadIron] look: %s's %s waits for its wear map"), *Kind.ToString(), *Part.ToString());
		return false;
	}
	const TArray<FName> Slots = C->GetMaterialSlotNames();
	for (const FName& Slot : Slots)
	{
		if (!DIPartShapes::IsPaintTag(Slot)) continue;
		const int32 I = C->GetMaterialIndex(Slot);
		if (I == INDEX_NONE) continue;
		DeadIronWorkshop::Factory Own;
		if (Surfaces)
			for (const DeadIronWorkshop::Surface& S : *Surfaces)
				if (FName(UTF8_TO_TCHAR(S.Tag.c_str())) == Slot)
				{
					Own.Colour = {S.Colour[0], S.Colour[1], S.Colour[2]};
					Own.Metallic = S.Metallic;
					Own.Roughness = S.Roughness;
				}
		const DeadIronWorkshop::Look L = DeadIronWorkshop::LookOf(Sim, Own);
		UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(C->GetMaterial(I));
		if (!M || M->Parent != Base)
		{
			M = UMaterialInstanceDynamic::Create(Base, C);
			C->SetMaterial(I, M);
		}
		// (The workshop's palette and primer are sRGB, as the work maps read them (DIWorkMaps); the part's own
		// colour from its export is linear already. Fed in raw, olive came out pale lime: 8 Dec 2026 shots.)
		const bool bFromPalette = !Sim.bBlasted && Sim.Repainted();
		auto Lin = [bFromPalette](double V) {
			const float X = float(FMath::Clamp(V, 0.0, 1.0));
			return !bFromPalette ? float(V) : (X <= 0.04045f ? X / 12.92f : FMath::Pow((X + 0.055f) / 1.055f, 2.4f));
		};
		const FLinearColor Colour(Lin(L.Colour.R), Lin(L.Colour.G), Lin(L.Colour.B), 1.f);
		M->SetVectorParameterValue(TEXT("Color"), Colour);
		M->SetScalarParameterValue(TEXT("Metallic"), float(L.Metallic));
		M->SetScalarParameterValue(TEXT("Roughness"), float(L.Roughness));
		M->SetScalarParameterValue(TEXT("Rust"), float(L.Rust));
		M->SetScalarParameterValue(TEXT("Grime"), float(L.Grime));
		M->SetScalarParameterValue(TEXT("Bare"), float(L.Bare));
		M->SetScalarParameterValue(TEXT("Patchy"), float(FMath::Clamp(L.Patchy, 0.0, 1.0)));
		// Its baked wear (real edges and corners) where it has one.
		M->SetScalarParameterValue(TEXT("WearOn"), Wear ? 1.f : 0.f);
		if (Wear) M->SetTextureParameterValue(TEXT("WearBake"), Wear);
		// The finish as M_DIVehicleSurface (the rebuilt trucks) reads it: roughness, metallic, metal flake, and
		// whether the workshop has painted the whole part (else the library's own paint shows). The 3 Dec
		// playtest: matte and metal flake wings looked the same, both flake once on the truck.
		const bool bRefinished = !Sim.bBlasted && !Sim.bPrimerTop && Sim.Repainted();
		M->SetVectorParameterValue(TEXT("Finish"), FLinearColor(float(L.Roughness), float(L.Metallic),
			bRefinished && Sim.Finish == "metallic" ? 1.f : 0.f, bRefinished ? 1.f : 0.f));
		const bool bWorkPaint = Work && Work->Tex && Work->bPaint;
		// (A part painted all over and nothing laid since: its fresh coat is the work's paint, in its colour and finish.)
		const bool bWholeCoat = !bWorkPaint && bRefinished;
		M->SetVectorParameterValue(TEXT("WorkFinish"), bWorkPaint ? FLinearColor(Work->PaintRough, Work->PaintMetal, Work->PaintFlake, 1.f)
			: bWholeCoat ? FLinearColor(float(L.Roughness), float(L.Metallic), Sim.Finish == "metallic" ? 1.f : 0.f, 1.f)
			: FLinearColor(0.3f, 0.f, 0.f, 0.f));
		if (bWholeCoat) M->SetVectorParameterValue(TEXT("PaintColor"), Colour);
		// (Primer reads as flat grey: the material dulls its sheen when Primed is set.)
		M->SetScalarParameterValue(TEXT("Primed"), F.bPrimerTop ? 1.f : 0.f);
		// A part painted all over is a fresh coat over everything but its holes (M_DIVehicleSurface), not the
		// old paint's wear and rust in the new colour (the painted Scout showed every seam's rust through it).
		M->SetScalarParameterValue(TEXT("Refinished"), bRefinished ? 1.f : 0.f);
		// Where it was blasted, primed and painted (its work map, in the mesh's own frame, cm).
		M->SetScalarParameterValue(TEXT("WorkOn"), Work && Work->Tex ? 1.f : 0.f);
		if (Work && Work->Tex)
		{
			M->SetTextureParameterValue(TEXT("WorkMask"), Work->Tex);
			M->SetVectorParameterValue(TEXT("WorkOrigin"), FLinearColor(float(Work->Origin.X), float(Work->Origin.Y), float(Work->Origin.Z), 0.f));
			M->SetVectorParameterValue(TEXT("WorkDims"), FLinearColor(float(Work->Dims.X), float(Work->Dims.Y), float(Work->Dims.Z), float(Work->Grid)));
			M->SetVectorParameterValue(TEXT("WorkAtlas"), FLinearColor(float(Work->Size.X), float(Work->Size.Y), 0.f, 0.f));
			M->SetScalarParameterValue(TEXT("WorkVoxel"), Work->Voxel);
			if (!bWholeCoat) M->SetVectorParameterValue(TEXT("PaintColor"), Work->PaintColor);
			M->SetScalarParameterValue(TEXT("PaintRough"), Work->PaintRough);
			M->SetScalarParameterValue(TEXT("PaintMetal"), Work->PaintMetal);
			const DeadIronWorkshop::Rgb B = DeadIronWorkshop::Palette::BareSteel(), Pr = DeadIronWorkshop::Palette::Primer();
			M->SetVectorParameterValue(TEXT("BareColor"), FLinearColor(float(B.R), float(B.G), float(B.B)));
			M->SetVectorParameterValue(TEXT("PrimerColor"), FLinearColor(float(Pr.R), float(Pr.G), float(Pr.B)));
		}
	}
	// Its fine work mask, if it has one (DIWorkPaint), put back on the instances, with any layer the map
	// has just filled taken all over it.
	UDIWorkPaintSubsystem::Bind(C, Work);
	// Its rust field, rust-through, chips and dents (Docs/Condition.md).
	DIConditionLook::Apply(C, Kind, Part, F);	return true;
}
}
