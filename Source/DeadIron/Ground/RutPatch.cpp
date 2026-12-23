#include "Ground/RutPatch.h"
#include "Game/DISettings.h"
#include "Bike/DIRideTiming.h"

#include "Wet/DIWetSubsystem.h"

#include "Ground/GroundMemorySubsystem.h"
#include "Sim/Ground/RutShade.h"
#include "Sim/Wet/Puddle.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "ProceduralMeshComponent.h"

namespace
{
// For checks (DIGroundLookTest) and by hand: 0 (deep mud, the default) the patch hidden and the base ground's
// hole shut; 2 the patch hidden and the hole open (the base ground's drop shows by itself).
TAutoConsoleVariable<int32> CVarPatch(TEXT("di.Ground.Patch"), 0,
	TEXT("Rut patch: 0 hidden, hole shut (the default: the base ground's own Nanite displacement draws the ruts, Docs/Ground.md \"Deep mud\"), 1 the old 48 m patch drawn over a hole, 2 hidden with the hole open"));

const TCHAR* PatchMaterialPath = TEXT("/Game/Ground/M_GroundPatch.M_GroundPatch");
const TCHAR* CollectionPath = TEXT("/Game/Ground/MPC_Ground.MPC_Ground");

/** A transient texture's memory is not cleared: zero it before the first upload, or whatever is left in
 *  it draws until every texel has been written (hard-edged black and white squares, 0.4.0). */
void ZeroMips(UTexture2D* T)
{
	FTexturePlatformData* Pd = T ? T->GetPlatformData() : nullptr;
	if (!Pd) return;
	for (FTexture2DMipMap& Mip : Pd->Mips)
	{
		if (void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE))
			FMemory::Memzero(Data, Mip.BulkData.GetBulkDataSize());
		Mip.BulkData.Unlock();
	}
}

UTexture2D* MakeTexture(EPixelFormat Format, TextureFilter Filter, int32 Side)
{
	UTexture2D* T = UTexture2D::CreateTransient(Side, Side, Format);
	T->AddressX = TA_Wrap;
	T->AddressY = TA_Wrap;
	T->Filter = Filter;
	T->SRGB = false;
	T->NeverStream = true;
	ZeroMips(T);
	T->UpdateResource();
	return T;
}

/** Sends a rectangle of texels to the GPU; the bytes are freed once the render thread has them. */
void UpdateRegion(UTexture2D* Tex, const DeadIronSim::FRutRegion& R, uint8* Bytes, uint32 BytesPerTexel)
{
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(R.Tx, R.Ty, 0, 0, R.W, R.H);
	Tex->UpdateTextureRegions(0, 1, Region, R.W * BytesPerTexel, BytesPerTexel, Bytes,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) {
			FMemory::Free(Data);
			delete Regions;
		});
}
} // namespace

ARutPatch::ARutPatch()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the trucks have pressed this frame's ruts.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	PrimaryActorTick.bTickEvenWhenPaused = true; // (the look check pauses the world to hold the wind still)
	bReplicates = false;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Patch"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // players walk on the base ground's collision
	// The trucks read ruts from the dig map itself, never from this mesh (their traces skip this tag too).
	Tags.Add(TEXT("DINotGround"));
	Mesh->ComponentTags.Add(TEXT("DINotGround"));
	Mesh->bUseAsyncCooking = true;
	Mesh->SetCastShadow(true);
}

void ARutPatch::BeginPlay()
{
	Super::BeginPlay();
	Collection = LoadObject<UMaterialParameterCollection>(nullptr, CollectionPath);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, PatchMaterialPath))
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
		// (Registered like the base ground's, so it gets the wet tracks' "WetTex" too.)
		if (UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this)) Ground->AddGroundMaterial(Material);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_ground.py. Ruts are not drawn."), PatchMaterialPath);
	}
	BuildGrid();
	Mesh->SetVisibility(false);
}

void ARutPatch::BuildGrid()
{
	// A flat square of SpanM at the dig map's 12.5 cm, centred on the actor; heights come from the material.
	const double Cell = 0.125;
	const int32 N = FMath::RoundToInt(SpanM / Cell);
	const int32 Side = N + 1;
	TArray<FVector> Verts;
	Verts.Reserve(Side * Side + 2);
	for (int32 J = 0; J < Side; ++J)
		for (int32 I = 0; I < Side; ++I) Verts.Add(FVector((I - N / 2) * Cell * 100.0, (J - N / 2) * Cell * 100.0, 0.0));
	// Two vertices no triangle uses, 200 m above and below, so the bounds take in what the material lifts
	// (the actor stands at the survey's height in the middle; no ground rises 200 m inside 24 m).
	Verts.Add(FVector(0, 0, 20000.0));
	Verts.Add(FVector(0, 0, -20000.0));
	TArray<int32> Index;
	Index.Reserve(N * N * 6);
	for (int32 J = 0; J < N; ++J)
		for (int32 I = 0; I < N; ++I)
		{
			const int32 P = J * Side + I;
			// Split from (+x, -y) to (-x, +y), as the base ground's cells (Sim/Ground/GroundSurvey.h).
			// (Wound as Unreal's procedural meshes face up: 0, 2, 1 for corners 0 (x0, y0), 1 (+x), 2 (+y).)
			Index.Append({P, P + Side, P + 1, P + 1, P + Side, P + Side + 1});
		}
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Verts.Num());
	Mesh->CreateMeshSection(0, Verts, Index, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	if (Material) Mesh->SetMaterial(0, Material);
}

bool ARutPatch::ViewPoint(FVector& Out) const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->IsLocalController()) return false;
	FRotator Rot;
	PC->GetPlayerViewPoint(Out, Rot);
	return true;
}

void ARutPatch::Upload(const TArray<DeadIronSim::FRutRegion>& Regions)
{
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (!Ground) return;
	DeadIronSim::FDigMap& Map = Ground->Map();
	const DeadIronSim::IGroundSurvey& Survey = Ground->Survey();
	const double Cell = Map.Config().Cell;
	const double Unit = Map.Config().Unit;
	TArray<float> Padded, Hollow;
	TArray<int> DepthSteps;
	const UDIWetSubsystem* Wet = GetWorld() ? GetWorld()->GetSubsystem<UDIWetSubsystem>() : nullptr;
	const double Fill = Wet ? Wet->PuddleFill() : 0.0;
	for (const DeadIronSim::FRutRegion& R : Regions)
	{
		const int32 Count = R.W * R.H;
		// Puddles (Sim/Wet/Puddle.h, wetness thread): the hollow round each point, from the change a
		// little way beyond the region.
		const int32 Reach = DeadIronSim::Puddle::Reach;
		Padded.SetNumUninitialized((R.W + 2 * Reach) * (R.H + 2 * Reach));
		// Reuse the worn-way lookup and tile traversal for both displacement and shading.
		DepthSteps.SetNumUninitialized(Padded.Num(), EAllowShrinking::No);
		Map.SampleChange(R.I0 - Reach, R.J0 - Reach, R.W + 2 * Reach, R.H + 2 * Reach, Padded.GetData(), DepthSteps.GetData());
		Hollow.SetNumUninitialized(Count);
		DeadIronSim::Puddle::Hollows(Padded.GetData(), R.W, R.H, Hollow.GetData());
		// Texel (i, j) is the point ((i + 0.5) x cell, (j + 0.5) x cell): also the middle of the patch's
		// quad (i, j), so G says whether that quad is drawn (no ground under a bridge's deck: no ruts there).
		FFloat16* Half = static_cast<FFloat16*>(FMemory::Malloc(Count * 4 * sizeof(FFloat16)));
		for (int32 J = 0; J < R.H; ++J)
			for (int32 I = 0; I < R.W; ++I)
			{
				const int32 K = J * R.W + I;
				// Reuse the centre of the padded sample already taken for puddles.
				const int32 Source = (J + Reach) * (R.W + 2 * Reach) + I + Reach;
				const float Change = Padded[Source];
				const double Px = (R.I0 + I + 0.5) * Cell, Pz = (R.J0 + J + 0.5) * Cell;
				const bool bDrawn = Survey.Drawn(Px, Pz);
				// The mud look (Sim/Ground/RutShade.h): softness is asked only where a wheel has pressed.
				const double Depth = bDrawn ? DepthSteps[Source] * Unit : 0.0;
				const float HollowM = bDrawn ? Hollow[K] : 0.0f;
				double Soft = (Depth > 0 || HollowM > 0) ? Survey.Softness(Px, Pz) : 0.0;
				// Worked ground (Docs/Ground.md): churned over and over, it shows as wetter, darker mud.
				if (Depth > 0) Soft += (1.0 - Soft) * 0.6 * Map.Worked(Px, Pz);
				const double Shade = DeadIronSim::RutShade::Shade(Depth, Soft);
				Half[4 * K] = FFloat16(bDrawn ? Change : 0.0f);
				// G: 1 + how well the ground holds water where drawn (so still above the mask's cut), 0 where not.
				Half[4 * K + 1] = FFloat16(bDrawn ? 1.0f + static_cast<float>(HollowM > 0 ? DeadIronSim::Puddle::Holding(Soft) : 0.0) : 0.0f);
				Half[4 * K + 2] = FFloat16(static_cast<float>(Shade));
				// A: the water standing here (m). Near the viewer, what has gathered (Sim/Wet/PuddleWater.h: run down
				// into the low places, level); further out each hollow a share full by the weather (Puddle.h).
				double Water = 0.0;
				if (bDrawn && !(Wet && Wet->PuddleWaterAt(R.I0 + I, R.J0 + J, Water)))
					Water = HollowM > 0 ? DeadIronSim::Puddle::Depth(Change, HollowM, DeadIronSim::Puddle::Holding(Soft), Fill) : 0.0;
				Half[4 * K + 3] = FFloat16(static_cast<float>(Water));
			}
		UpdateRegion(ChangeTex, R, reinterpret_cast<uint8*>(Half), 4 * sizeof(FFloat16));
		if (!bUploadSurvey) continue;
		// The survey at the grid's corners (i x cell): where the patch's vertices stand.
		float* Heights = static_cast<float*>(FMemory::Malloc(Count * sizeof(float)));
		for (int32 J = 0; J < R.H; ++J)
			for (int32 I = 0; I < R.W; ++I)
				Heights[J * R.W + I] = static_cast<float>(Survey.Height((R.I0 + I) * Cell, (R.J0 + J) * Cell));
		UpdateRegion(SurveyTex, R, reinterpret_cast<uint8*>(Heights), sizeof(float));
	}
}

void ARutPatch::SetCollection(const DeadIronSim::FPatchPlace& Place, bool bShown)
{
	if (!Collection) return;
	const int32 TexSize = Window.TexSize();
	UWorld* World = GetWorld();
	// PatchBox: middle (cm), half width (cm), the hole's half width (cm). PatchGrid: cell (cm), texels, fade (cm), drop (cm).
	UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("PatchBox"),
		FLinearColor(Place.CentreX * 100.0, Place.CentreZ * 100.0, Place.Half * 100.0, bShown ? Place.HoleHalf * 100.0 : -1.0));
	UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("PatchGrid"),
		FLinearColor(12.5f, static_cast<float>(TexSize), FadeM * 100.0, DropM * 100.0));
	// RutWindow: the rut picture's middle (cm) and where its fade out starts and ends (cm from the
	// middle), for MF_GroundRuts on the base ground (Dead Iron's 0.42 and 0.48 of the span).
	const double SpanCm = TexSize * 12.5;
	UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("RutWindow"),
		FLinearColor((Window.OriginI() + TexSize / 2) * 12.5, (Window.OriginJ() + TexSize / 2) * 12.5, 0.42 * SpanCm, 0.48 * SpanCm));
}

void ARutPatch::Tick(float DeltaSeconds)
{
	DIRideTiming::FMeasure Measure(DIRideTiming::Current.Rut);
	Super::Tick(DeltaSeconds);
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	FVector Eye;
	if (!Ground || !ViewPoint(Eye)) return;
	const double X = DIGround::SimX(Eye), Z = DIGround::SimZ(Eye);
	const double BaseCell = Ground->Survey().Cell();
	if (!Placer || PlacerCell != BaseCell)
	{
		Placer = MakeUnique<DeadIronSim::FPatchPlacer>(BaseCell, SpanM, 4.0);
		PlacerCell = BaseCell;
		Ground->Map().bWiped = true;
	}
	// Nanite uses ChangeTex alone. Only the legacy mesh samples SurveyTex.
	// Refill the entire wrapped window before showing it after a live mode switch.
	const int32 Mode = CVarPatch.GetValueOnGameThread();
	if (Mode == 1 && !bUploadSurvey) Ground->Map().bWiped = true;
	bUploadSurvey = Mode == 1;
	// Preserve 12.5 cm detail. Coalesce slider changes before refilling the wrapped texture.
	const float Scale = FMath::Clamp(FDISettings::Get().DrawDistance, 0.5f, 2.f);
	const int32 Wanted = FMath::RoundToInt(Scale * 16.f) * 128;
	if (PendingSide != Wanted)
	{
		PendingSide = Wanted;
		ResizeAt = FPlatformTime::Seconds() + 0.5;
	}
	if (!ChangeTex || (Window.TexSize() != Wanted && FPlatformTime::Seconds() >= ResizeAt))
	{
		Window = DeadIronSim::FRutWindow(Wanted);
		ChangeTex = MakeTexture(PF_FloatRGBA, TF_Bilinear, Wanted);
		Ground->SetRutTexture(ChangeTex);
		if (Material) Material->SetTextureParameterValue(TEXT("ChangeTex"), ChangeTex);
	}
	// The Nanite path never reads the legacy height texture.
	if (bUploadSurvey && (!SurveyTex || SurveyTex->GetSizeX() != Window.TexSize()))
	{
		SurveyTex = MakeTexture(PF_R32_FLOAT, TF_Bilinear, Window.TexSize());
		if (Material) Material->SetTextureParameterValue(TEXT("SurveyTex"), SurveyTex);
	}
	const std::vector<DeadIronSim::FRutRegion> Regions = Window.Follow(X, Z, Ground->Map());
	if (!Regions.empty()) Upload(TArray<DeadIronSim::FRutRegion>(Regions.data(), static_cast<int32>(Regions.size())));
	const DeadIronSim::FPatchPlace& Place = Placer->Follow(X, Z);
	if (Place.bMoved)
	{
		const double Base = Ground->Survey().Height(Place.CentreX, Place.CentreZ);
		SetActorLocation(DIGround::ToUnreal(Place.CentreX, Base, Place.CentreZ));
		if (Material) Material->SetScalarParameterValue(TEXT("PatchBaseZ"), static_cast<float>(Base * 100.0));
	}
	// Drawn only where it can be told apart from the base ground: on a level's own terrain, whose
	// material drops out of its way (MF_GroundPatchHole), never on the default flat pad (a plain
	// mesh in the same plane: z-fighting, the first PC run); and only where a wheel has pressed, so
	// the base ground is whole wherever there are no ruts. While hidden, the hole is shut (-1).
	const bool bWanted = Mode != 0 && Material && Ground->HasLevelSurvey() &&
		Ground->Map().AnyIn(Place.CentreX - Place.Half, Place.CentreZ - Place.Half, Place.CentreX + Place.Half, Place.CentreZ + Place.Half);
	const bool bShown = bWanted && Mode == 1;
	if (bShown != Mesh->IsVisible()) Mesh->SetVisibility(bShown);
	SetCollection(Place, bShown || (bWanted && Mode == 2));
	if (Material)
	{
		// The texture window's corner in grid points, for the shader to wrap world positions to texels.
		Material->SetVectorParameterValue(TEXT("WindowOrigin"), FLinearColor(Window.OriginI(), Window.OriginJ(), 0, 0));
	}
}
