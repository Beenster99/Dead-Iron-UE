#include "Shop/DIShopPreview.h"

#include "Components/RectLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitItem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Vehicle/SimJson.h"
#include "UObject/ConstructorHelpers.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIEngineCrane.h"

namespace
{
// High over the level, where nothing else is.
const FVector Where(20000.0, 0.0, 150000.0);
constexpr float Fov = 30.f;                  // the capture's, across
constexpr double SpinRate = 24.0;            // degrees a second
constexpr double StartYaw = -145.0;          // a three-quarter view from the front left
constexpr double StartPitch = 12.0;          // looking down a little
constexpr double MinZoom = 0.6, MaxZoom = 3.5;
// A part's mesh hangs on her turned half round (Vehicle/DITruck.cpp's HalfRound).
const FQuat HalfRound(FVector::UpVector, UE_PI);

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }

FString TitleOf(const std::string& Kind)
{
	FString T = S(Kind);
	if (T.Len() > 0) T[0] = FChar::ToUpper(T[0]);
	return T;
}

// A kind's vehicle.json, read once.
const DeadIronSim::Json* VehicleOf(const std::string& Kind)
{
	static TMap<FString, TSharedPtr<DeadIronSim::Json>> Read;
	const FString K = S(Kind);
	if (const TSharedPtr<DeadIronSim::Json>* Had = Read.Find(K)) return Had->Get();
	TSharedPtr<DeadIronSim::Json> J = MakeShared<DeadIronSim::Json>();
	FString Text;
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Vehicles") / K / TEXT("vehicle.json");
	if (!FFileHelper::LoadFileToString(Text, *Path) || !DeadIronSim::Json::Parse(TCHAR_TO_UTF8(*Text), *J)) J.Reset();
	Read.Add(K, J);
	return J.Get();
}

// A machine the shed stands (Item::Stands) that the plate draws from its own actor: the engine crane.
bool IsCrane(const DeadIronShop::Item& I) { return I.Stands == "crane"; }

UStaticMesh* KitModel(const DeadIronShop::Item& I)
{
	return I.KitId.empty() ? nullptr : ADIKitItem::ModelOf(FName(*S(I.KitId)));
}
} // namespace

ADIShopPreview::ADIShopPreview()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Root);
	Holder = CreateDefaultSubobject<USceneComponent>(TEXT("Holder"));
	Holder->SetupAttachment(Pivot);
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->FOVAngle = Fov;
	DIShopStudio::Isolate(Capture, DIShopStudio::ExposureBias);
	TArray<URectLightComponent*> Made;
	DIShopStudio::MakeLights(this, Root, Made);
	for (URectLightComponent* L : Made) Lights.Add(L);
	// The backdrop: a plain sheet behind the subject, lit by the same soft boxes (so the meter, reading
	// it, holds the subject's exposure too).
	Backdrop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Backdrop"));
	Backdrop->SetupAttachment(Root);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Sheet.Succeeded()) Backdrop->SetStaticMesh(Sheet.Object);
	Backdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Backdrop->SetGenerateOverlapEvents(false);
	Backdrop->SetCastShadow(false);
	Backdrop->SetLightingChannels(false, false, true);
	ResetView();
}

ADIShopPreview* ADIShopPreview::For(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController()) return nullptr;
	UWorld* World = PC->GetWorld();
	if (!World) return nullptr;
	for (TActorIterator<ADIShopPreview> It(World); It; ++It)
		if (It->GetOwner() == PC) return *It;
	FActorSpawnParameters SP;
	SP.Owner = PC;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	ADIShopPreview* P = World->SpawnActor<ADIShopPreview>(ADIShopPreview::StaticClass(), Where, FRotator::ZeroRotator, SP);
	if (!P) return nullptr;
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		P->BackdropLook = UMaterialInstanceDynamic::Create(Base, P);
		P->BackdropLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.42f, 0.43f));
		P->Backdrop->SetMaterial(0, P->BackdropLook);
		P->Ghost = UMaterialInstanceDynamic::Create(Base, P);
		P->Ghost->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.20f, 0.21f, 0.22f));
	}
	P->Target = DIShopStudio::MakeTarget(P, PictureW, PictureH);
	P->Capture->TextureTarget = P->Target;
	P->Capture->ShowOnlyActors.Reset();
	P->Capture->ShowOnlyActors.Add(P);
	P->SetActorHiddenInGame(true);
	return P;
}

bool ADIShopPreview::HasModel(const DeadIronShop::Item& I)
{
	if (I.Aisle == DeadIronShop::EAisle::Parts || I.Aisle == DeadIronShop::EAisle::Upgrades)
		return !I.Places.empty() && ADITruck::PartMeshOf(TitleOf(I.Kind), S(I.Places.front())) != nullptr;
	if (IsCrane(I)) return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Workshop/Crane/SM_CraneFrame.SM_CraneFrame"), nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr;
	return KitModel(I) != nullptr;
}

void ADIShopPreview::ResetView()
{
	Yaw = StartYaw;
	Pitch = StartPitch;
	Zoom = 1.0;
}

void ADIShopPreview::Clear()
{
	TArray<USceneComponent*> Under;
	Holder->GetChildrenComponents(true, Under);
	for (USceneComponent* C : Under)
		if (C) C->DestroyComponent();
	Shown.Reset();
	Holder->SetRelativeLocation(FVector::ZeroVector);
}

UStaticMeshComponent* ADIShopPreview::Add(UStaticMesh* Mesh, const FTransform& At, bool bGhost)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetLightingChannels(false, false, true);
	C->SetupAttachment(Holder);
	C->SetRelativeTransform(At);
	if (bGhost && Ghost)
		for (int32 M = 0; M < FMath::Max(1, C->GetNumMaterials()); ++M) C->SetMaterial(M, Ghost);
	C->RegisterComponent();
	Shown.Add(C);
	return C;
}

void ADIShopPreview::BuildPart(const DeadIronShop::Item& I, const FString& Place, bool bOnHer)
{
	const FString Title = TitleOf(I.Kind);
	if (!bOnHer)
	{
		Add(ADITruck::PartMeshOf(Title, Place), FTransform(HalfRound), false);
		return;
	}
	// The whole of her as her model hangs (Vehicle/DITruck.cpp BuildModel), about her design origin: the
	// picked part in its own colours, the rest in plain grey.
	const DeadIronSim::Json* V = VehicleOf(I.Kind);
	const DeadIronSim::Json* Parts = V ? V->Get("parts") : nullptr;
	if (!Parts || !Parts->IsArray()) return;
	for (const DeadIronSim::Json& P : Parts->A)
	{
		const FString Id = S(P.Str("id"));
		const bool bPicked = Id == Place;
		if (P.Bool("leftOff") || (P.Bool("addon") && !bPicked)) continue;
		const DeadIronSim::Json* Pv = P.Get("pivot");
		// (glTF to her design frame, to Unreal: DITruck.cpp's DesignOfGltf and DITruckFrame::ToUnreal.)
		const FVector At = Pv && Pv->IsArray() && Pv->Size() >= 3 ? FVector(-Pv->At(0), -Pv->At(2), Pv->At(1)) * 100.0 : FVector::ZeroVector;
		Add(ADITruck::PartMeshOf(Title, Id), FTransform(HalfRound, At), !bPicked);
	}
}

void ADIShopPreview::BuildCrane()
{
	UWorld* W = GetWorld();
	if (!W) return;
	// Stood on this machine only (not replicated), far below the studio, and gone again this frame.
	FActorSpawnParameters SP;
	SP.bDeferConstruction = true;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SP.ObjectFlags |= RF_Transient;
	const FTransform Away(FRotator::ZeroRotator, GetActorLocation() - FVector(0.0, 0.0, 50000.0));
	ADIEngineCrane* Crane = W->SpawnActor<ADIEngineCrane>(ADIEngineCrane::StaticClass(), Away, SP);
	if (!Crane) return;
	Crane->SetReplicates(false);
	Crane->FinishSpawning(Away);
	if (Crane->HasModel())
	{
		TArray<UStaticMeshComponent*> Parts;
		Crane->GetComponents(Parts);
		for (UStaticMeshComponent* P : Parts)
			if (P && P->GetStaticMesh()) Add(P->GetStaticMesh(), P->GetRelativeTransform(), false);
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shop: no engine crane model for its plate (Tools/crane/ue_import_crane.py)"));
	}
	Crane->Destroy();
}

void ADIShopPreview::Show(const DeadIronShop::Item* I, const FString& InPlace, bool bOnHer)
{
	FString NewKey, Place = InPlace;
	if (I)
	{
		if (I->Aisle != DeadIronShop::EAisle::Parts && I->Aisle != DeadIronShop::EAisle::Upgrades) bOnHer = false;
		else if (Place.IsEmpty() && !I->Places.empty()) Place = S(I->Places.front());
		NewKey = S(I->Sku) + TEXT("@") + Place + (bOnHer ? TEXT("+her") : TEXT(""));
	}
	if (NewKey == Key) return;
	// The same part by itself and on her keeps the view; anything else starts at the start view.
	const bool bKeepView = !Key.IsEmpty() && !NewKey.IsEmpty() && Key.Replace(TEXT("+her"), TEXT("")) == NewKey.Replace(TEXT("+her"), TEXT(""));
	Key = NewKey;
	Clear();
	if (I)
	{
		if (I->Aisle == DeadIronShop::EAisle::Parts || I->Aisle == DeadIronShop::EAisle::Upgrades) BuildPart(*I, Place, bOnHer);
		else if (IsCrane(*I)) BuildCrane();
		else Add(KitModel(*I), FTransform::Identity, false);
	}
	Framed();
	if (!bKeepView) ResetView();
}

void ADIShopPreview::Framed()
{
	// Its box with the turntable square, centred on the pivot.
	Pivot->SetRelativeRotation(FRotator::ZeroRotator);
	FBox Box(ForceInit);
	for (UStaticMeshComponent* C : Shown)
		if (C)
		{
			C->UpdateBounds();
			Box += C->Bounds.GetBox();
		}
	if (!Box.IsValid)
	{
		Radius = 50.0;
		return;
	}
	const FVector Off = Box.GetCenter() - Pivot->GetComponentLocation();
	Holder->SetRelativeLocation(Holder->GetRelativeLocation() - Off);
	Radius = FMath::Max(Box.GetExtent().Size(), 5.0);
}

UTextureRenderTarget2D* ADIShopPreview::Picture()
{
	WantFor = 0.25;
	return Shown.Num() > 0 ? Target.Get() : nullptr;
}

void ADIShopPreview::Drag(const FVector2D& Delta)
{
	// Across turns it, up and down tips the view (never under the floor, never straight down).
	Yaw = FMath::Fmod(Yaw + Delta.X * 0.45, 360.0);
	Pitch = FMath::Clamp(Pitch + Delta.Y * 0.3, -15.0, 70.0);
}

void ADIShopPreview::Wheel(float Dir)
{
	if (Dir != 0.f) Zoom = FMath::Clamp(Zoom * (Dir > 0.f ? 1.12 : 1.0 / 1.12), MinZoom, MaxZoom);
}

void ADIShopPreview::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	WantFor -= DeltaSeconds;
	const bool bOn = WantFor > 0.0 && Shown.Num() > 0 && Target;
	Capture->bCaptureEveryFrame = bOn;
	SetActorHiddenInGame(!bOn);
	// The exposure: held at the studio's (the backdrop's top corners are clear of the subject at the
	// start zoom or further out).
	Meter.Tick(DeltaSeconds, bOn, Zoom <= 1.0 + 1e-3, Capture, Target, DIShopStudio::ExposureBias);
	if (!bOn) return;

	if (bSpin) Yaw = FMath::Fmod(Yaw + SpinRate * DeltaSeconds, 360.0);
	Pivot->SetRelativeRotation(FRotator(0.0, Yaw, 0.0));

	// The camera looks at the pivot from far enough to fit the subject's sphere in the picture.
	const double Aspect = double(PictureW) / double(PictureH);
	const double TanH = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
	const double TanV = TanH / Aspect;
	const double Fit = Radius / FMath::Max(FMath::Min(TanH, TanV), 0.01);
	const double Dist = FMath::Max(Fit * 1.06 / Zoom, Radius * 0.45 + 5.0);
	const FRotator View(-Pitch, 0.0, 0.0);
	const FVector Fwd = View.Vector();
	const FVector Right = FRotationMatrix(View).GetScaledAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(View).GetScaledAxis(EAxis::Z);
	const FVector Centre = Pivot->GetComponentLocation();
	const FVector Eye = Centre - Fwd * Dist;
	Capture->SetWorldLocationAndRotation(Eye, View);

	// The backdrop behind it, square to the view and filling the picture (the plane's face is its +z).
	const double Back = Dist + Radius * 1.8 + 20.0;
	const double W = 2.0 * Back * TanH * 1.08, H = 2.0 * Back * TanV * 1.08;
	Backdrop->SetWorldLocationAndRotation(Eye + Fwd * Back, FRotationMatrix::MakeFromZY(-Fwd, Right).Rotator());
	Backdrop->SetWorldScale3D(FVector(H / 100.0, W / 100.0, 1.0));

	// The soft boxes stay with the camera (the subject turns under them), further out and brighter for a
	// bigger subject, so a wing mirror and a whole lorry are lit the same.
	TArray<URectLightComponent*> L;
	for (URectLightComponent* C : Lights) L.Add(C);
	DIShopStudio::PlaceLights(L, Centre, Fwd, Right, Up, Radius);
}
