#include "Lights/DIWorkLight.h"
#include "Gear/DILoadSpace.h"

#include "Physics/DIRope.h"
#include "Cargo/DICargoComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Lights/DILightProfiles.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Lights/WorkLights.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Vehicle/SimJson.h"

namespace DIWorkLightDetail
{
// How far a pushed light may lag its place before it counts as stuck (cm), and for how long (s).
constexpr float StuckCm = 160.f;
constexpr float StuckSeconds = 1.2f;

FString Cap(FName Kind)
{
	FString S = Kind.ToString();
	if (S.Len() > 0) S[0] = FChar::ToUpper(S[0]);
	return S;
}
} // namespace DIWorkLightDetail
using namespace DIWorkLightDetail;

const FName ADIWorkLight::BusyName(TEXT("worklight"));
const FName ADIWorkLight::PlugBusyName(TEXT("worklight plug"));

ADIWorkLight::ADIWorkLight()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	bAlwaysRelevant = true;   // (a few small actors; everyone in the shed should see them lit)
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->SetSimulatePhysics(false);
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Body);
	Tilter = CreateDefaultSubobject<USceneComponent>(TEXT("Tilter"));
	Tilter->SetupAttachment(Pivot);
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(Tilter);
	// (Looked at, never bumped into: the head is above everyone's knees and turns.)
	Head->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Head->SetCollisionResponseToAllChannels(ECR_Ignore);
	Head->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Lens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lens"));
	Lens->SetupAttachment(Tilter);
	Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lens->SetCastShadow(false);
	Spot = CreateDefaultSubobject<USpotLightComponent>(TEXT("Lamp"));
	Spot->SetupAttachment(Tilter);
	Spot->SetMobility(EComponentMobility::Movable);
	Spot->SetVisibility(false);
	// The beam in the air: a cone along the lamp's X from the lamp, additive and unlit (shaped in Build).
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Spot);
	Beam->SetMobility(EComponentMobility::Movable);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	Beam->SetVisibility(false);
	Beam->bVisibleInRayTracing = false;
	Beam->bVisibleInReflectionCaptures = false;
	// A mast light's second lamp and beam (hidden for the rest), and what goes up and down its mast.
	Spot2 = CreateDefaultSubobject<USpotLightComponent>(TEXT("Lamp2"));
	Spot2->SetupAttachment(Tilter);
	Spot2->SetMobility(EComponentMobility::Movable);
	Spot2->SetVisibility(false);
	Beam2 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam2"));
	Beam2->SetupAttachment(Spot2);
	Beam2->SetMobility(EComponentMobility::Movable);
	Beam2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam2->SetCastShadow(false);
	Beam2->SetVisibility(false);
	Beam2->bVisibleInRayTracing = false;
	Beam2->bVisibleInReflectionCaptures = false;
	Mast = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mast"));
	Mast->SetupAttachment(Body);
	Mast->SetMobility(EComponentMobility::Movable);
	Mast->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mast->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mast->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Its 3-pin plug (Tools/lights/blender_work_lights.py's, /Game/Lights/SM_DIPlug), placed by the game each
	// frame (by its foot, in a hand, in a socket): looked at to take it, never bumped into.
	Plug = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plug"));
	Plug->SetupAttachment(Body);
	Plug->SetUsingAbsoluteLocation(true);
	Plug->SetUsingAbsoluteRotation(true);
	Plug->SetMobility(EComponentMobility::Movable);
	Plug->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Plug->SetCollisionResponseToAllChannels(ECR_Ignore);
	Plug->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Plug->SetCastShadow(false);
	// Its lead, drawn from where it leaves the light (the body's LeadOut socket) to the plug's cord.
	// It lies on the floor, not through it (the person, 0.11.0), and over the bench, a wheel, another lead: a
	// Chaos rope (Physics/DIRope, Docs/Physics.md; until 2026-12-08 the Cable component against the still world).
	// Nothing is stopped by it or looks at it.
	Lead = CreateDefaultSubobject<UDIRopeComponent>(TEXT("Lead"));
	Lead->SetupAttachment(Body);
	Lead->SetRelativeLocation(FVector(0, 0, 8));
	Lead->Init(TEXT("powerLead"), 1600.f);
}

void ADIWorkLight::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWorkLight, KindId);
	DOREPLIFETIME(ADIWorkLight, bOn);
	DOREPLIFETIME(ADIWorkLight, Tilt);
	DOREPLIFETIME(ADIWorkLight, PushedBy);
	DOREPLIFETIME(ADIWorkLight, Reach);
	DOREPLIFETIME(ADIWorkLight, bPowered);
	DOREPLIFETIME(ADIWorkLight, Feed);
	DOREPLIFETIME(ADIWorkLight, Riding);
	DOREPLIFETIME(ADIWorkLight, PlugState);
	DOREPLIFETIME(ADIWorkLight, PlugHand);
	DOREPLIFETIME(ADIWorkLight, PlugWall);
	DOREPLIFETIME(ADIWorkLight, PlugGen);
	DOREPLIFETIME(ADIWorkLight, PlugHole);
	DOREPLIFETIME(ADIWorkLight, Pan);
	DOREPLIFETIME(ADIWorkLight, MastUp);
	DOREPLIFETIME(ADIWorkLight, bPacked);
}

const DeadIronLights::Table& ADIWorkLight::Kinds()
{
	static DeadIronLights::Table T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Lights/lights.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronLights::ReadTable(J, T, &Err))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] work lights: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return T;
}

UStaticMesh* ADIWorkLight::MeshOf(FName Kind, const TCHAR* Piece)
{
	const FString Name = FString::Printf(TEXT("SM_%s%s"), *Cap(Kind), Piece);
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Lights/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

const DeadIronLights::Kind* ADIWorkLight::Info() const { return Kinds().Find(TCHAR_TO_UTF8(*KindId.ToString())); }

FString ADIWorkLight::Label() const
{
	const DeadIronLights::Kind* K = Info();
	return K ? FString(UTF8_TO_TCHAR(K->Name.c_str())).ToLower() : KindId.ToString();
}

bool ADIWorkLight::Slides() const
{
	const DeadIronLights::Kind* K = Info();
	return K && K->Slides();
}

bool ADIWorkLight::IsPart(const UPrimitiveComponent* C) const { return C && (C == Body || C == Head || C == Lens || C == Mast); }

ADIWorkLight* ADIWorkLight::SpawnKind(UWorld* World, FName Kind, const FVector& At, float Yaw, bool bStartOn)
{
	if (!World || World->GetNetMode() == NM_Client) return nullptr;
	const DeadIronLights::Kind* K = Kinds().Find(TCHAR_TO_UTF8(*Kind.ToString()));
	if (!K)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: no kind %s in Data/Lights/lights.json"), *Kind.ToString());
		return nullptr;
	}
	const FTransform T(FRotator(0.f, Yaw, 0.f), At);
	ADIWorkLight* L = World->SpawnActorDeferred<ADIWorkLight>(ADIWorkLight::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!L) return nullptr;
	L->KindId = Kind;
	L->Tilt = float(K->TiltStart);
	L->Reach = float(K->HoldCm);
	L->bOn = bStartOn;
	L->FinishSpawning(T);
	return L;
}

void ADIWorkLight::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void ADIWorkLight::OnRep_Kind() { Build(); }

void ADIWorkLight::OnRep_Look() { ApplyLook(); }
void ADIWorkLight::OnRep_Feed() { ApplyFeed(); }
void ADIWorkLight::OnRep_Riding() { ApplyRiding(); }
void ADIWorkLight::OnRep_Packed() { ApplyPacked(); }

FVector ADIWorkLight::SwitchAt() const
{
	const DeadIronLights::Kind* K = Info();
	return GetActorTransform().TransformPosition(K ? FVector(K->Switch[0], K->Switch[1], K->Switch[2]) : FVector::ZeroVector);
}

FVector ADIWorkLight::KnobAt() const
{
	const DeadIronLights::Kind* K = Info();
	return GetActorTransform().TransformPosition(K ? FVector(K->Knob[0], K->Knob[1], K->Knob[2]) : FVector::ZeroVector);
}

void ADIWorkLight::ApplyPacked()
{
	// Folded: one small mesh in place of the body (its own box to bump into and look at), the rest put away.
	UStaticMesh* Want = bPacked && PackedMesh ? PackedMesh.Get() : StoodMesh.Get();
	if (Want && Body->GetStaticMesh() != Want) Body->SetStaticMesh(Want);
	for (UStaticMeshComponent* C : {Mast.Get(), Head.Get(), Lens.Get(), Plug.Get()})
	{
		if (!C) continue;
		C->SetVisibility(!bPacked);
		if (C != Lens) C->SetCollisionEnabled(bPacked ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	}
	if (Lead) Lead->SetVisibility(!bPacked);
	ApplyLook();
}

void ADIWorkLight::Build()
{
	if (KindId.IsNone() || BuiltFor == KindId) return;
	const DeadIronLights::Kind* K = Info();
	if (!K) return;
	BuiltFor = KindId;
	UStaticMesh* BodyM = MeshOf(KindId, TEXT("Body"));
	UStaticMesh* HeadM = MeshOf(KindId, TEXT("Head"));
	UStaticMesh* LensM = MeshOf(KindId, TEXT("Lens"));
	if (!BodyM || !HeadM || !LensM)
		{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s's meshes aren't imported (run Tools/lights/ue_import_lights.py): body %s, head %s, lens %s"),
			*KindId.ToString(), BodyM ? TEXT("ok") : TEXT("missing"), HeadM ? TEXT("ok") : TEXT("missing"), LensM ? TEXT("ok") : TEXT("missing")); }
	StoodMesh = BodyM;
	PackedMesh = K->bPacks ? MeshOf(KindId, TEXT("Packed")) : nullptr;
	if (K->HasMast())
	{
		UStaticMesh* MastM = MeshOf(KindId, TEXT("Mast"));
		Mast->SetStaticMesh(MastM);
		if (!MastM || (K->bPacks && !PackedMesh))
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s's mast or folded mesh isn't imported (run Tools/lights/ue_import_lights.py)"), *KindId.ToString()); }
	}
	Body->SetStaticMesh(BodyM);
	Head->SetStaticMesh(HeadM);
	Lens->SetStaticMesh(LensM);
	// The head's pivot: the body's Pivot socket (its X the beam at tilt 0, its Z up). The head and lens
	// meshes have their origin on the pivot in the body's own frame, so they're turned back by the
	// socket's rotation: at tilt 0 they sit exactly as modelled, and Tilter pitches them about the
	// socket's Y (beam up positive).
	FTransform PivotT = FTransform::Identity;
	if (const UStaticMeshSocket* S = BodyM ? BodyM->FindSocket(TEXT("Pivot")) : nullptr)
		PivotT = FTransform(S->RelativeRotation, S->RelativeLocation);
	else if (BodyM)
		{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s has no Pivot socket"), *BodyM->GetName()); }
	Pivot->SetRelativeTransform(PivotT);
	PivotBase = PivotT.GetLocation();
	const FQuat Back = PivotT.GetRotation().Inverse();
	Head->SetRelativeLocationAndRotation(FVector::ZeroVector, Back);
	Lens->SetRelativeLocationAndRotation(FVector::ZeroVector, Back);
	// Where it shines from (the Beam socket on the head, its X the beam), else the pivot.
	FTransform BeamT = FTransform::Identity;
	if (const UStaticMeshSocket* S = HeadM ? HeadM->FindSocket(TEXT("Beam")) : nullptr)
		BeamT = FTransform(S->RelativeRotation, S->RelativeLocation) * FTransform(Back);
	Spot->SetRelativeTransform(BeamT);
	// The lamps: lumens (shared between them), colour, cones, reach and shadows from the kind; kept cheap
	// (Sim/Lights budget). A kind with its lamps listed shines from each of them (the person, 0.11.0: "light beams
	// need to emit from the actual LED lights"): cm from the pivot in the body's own axes, turning with the head.
	const int32 Count = FMath::Clamp(K->LampCount(), 1, 2);
	if (!K->Lamps.empty())
	{
		const auto LampT = [&](int32 i) {
			const std::array<double, 3>& P = K->Lamps[size_t(i)];
			return FTransform(Back, Back.RotateVector(FVector(P[0], P[1], P[2])));
		};
		Spot->SetRelativeTransform(LampT(0));
		if (Count > 1) Spot2->SetRelativeTransform(LampT(1));
	}
	// (Q2) Each lamp a real fitting (Data/Lights/photometry.json byModel: the tripod's 30 W LED floods, the under
	// light's opal LED bar): its IES profile in candela for its share of lights.json's lumens, lights.json's colour,
	// reach and size, its shadow (ray traced by MegaLights) and its light in the fog, shadowed (beams you can see).
	const FName Fixture = DILightProfiles::ForModel(UTF8_TO_TCHAR(K->Id.c_str()));
	for (USpotLightComponent* S : {Spot.Get(), Spot2.Get()})
	{
		if (!Fixture.IsNone()) S->SetRelativeRotation(S->GetRelativeRotation().Quaternion() * DILightProfiles::Turn(Fixture));
		if (Fixture.IsNone() || !DILightProfiles::Apply(S, Fixture, K->Lumens / double(Count), K->bShadows))
		{
			if (Fixture.IsNone())
			{
				S->SetIntensityUnits(ELightUnits::Lumens);
				S->SetIntensity(float(K->Lumens) / float(Count));
				S->SetInnerConeAngle(float(K->InnerCone));
				S->SetOuterConeAngle(float(K->OuterCone));
				S->SetCastShadows(K->bShadows);
				S->SetVolumetricScatteringIntensity(1.0f);
			}
		}
		S->SetUseTemperature(true);
		S->SetTemperature(float(K->TemperatureK));
		S->SetAttenuationRadius(float(K->RadiusCm));
		S->SetSourceRadius(float(K->SourceRadiusCm));
		S->SetSourceLength(float(K->SourceLengthCm));
		S->MaxDrawDistance = 6000.f;
		S->MaxDistanceFadeRange = 1500.f;
		S->MarkRenderStateDirty();
	}
	// The lens: the game's own glowing material (Tools/lights/ue_import_lights.py makes it).
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DIWorkLens.M_DIWorkLens"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		LensLook = UMaterialInstanceDynamic::Create(M, this);
		for (int32 i = 0; i < Lens->GetNumMaterials(); i++) Lens->SetMaterial(i, LensLook);
	}
	// The beam: the engine's cone (apex +Z, base -Z, 100 cm each way) turned so its apex is at the lamp and it opens
	// along the beam, as wide as the outer cone, as long as the light's reach (to BeamMostCm).
	if (UStaticMesh* ConeM = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		// (A lamp among several: a shorter, fainter glow from each panel.)
		const float L = FMath::Min(BeamMostCm, float(K->RadiusCm) * 0.35f) * (Count > 1 ? 0.6f : 1.f);
		const float R = L * FMath::Tan(FMath::DegreesToRadians(float(K->OuterCone) * 0.5f)) * 0.85f;
		for (UStaticMeshComponent* B : {Beam.Get(), Beam2.Get()})
		{
			B->SetStaticMesh(ConeM);
			B->SetRelativeLocationAndRotation(FVector(L * 0.5f + 2.f, 0.f, 0.f), FRotator(90.f, 0.f, 0.f));
			B->SetRelativeScale3D(FVector(R / 50.f, R / 50.f, L / 100.f));
		}
		if (UMaterialInterface* BM = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DIWorkBeam.M_DIWorkBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			BeamLook = UMaterialInstanceDynamic::Create(BM, this);
			for (UStaticMeshComponent* B : {Beam.Get(), Beam2.Get()})
				for (int32 i = 0; i < B->GetNumMaterials(); i++) B->SetMaterial(i, BeamLook);
		}
		else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: /Game/Lights/M_DIWorkBeam isn't imported (run Tools/lights/ue_import_lights.py): no beam")); }
	}
	// The under light rolls over feet and under trucks: players aren't stopped by it.
	if (K->bUnderTrucks) Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// The lead from where it leaves the light (the body's LeadOut socket, else low at its back).
	if (BodyM && BodyM->FindSocket(TEXT("LeadOut")))
	{
		Lead->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("LeadOut"));
		Lead->SetRelativeLocation(FVector::ZeroVector);
	}
	else
		{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: %s has no LeadOut socket (run Tools/lights/ue_import_lights.py)"), BodyM ? *BodyM->GetName() : TEXT("(no body)")); }
	if (UStaticMesh* PlugM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Lights/SM_DIPlug.SM_DIPlug"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Plug->SetStaticMesh(PlugM);
	else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] work lights: /Game/Lights/SM_DIPlug isn't imported (run Tools/lights/ue_import_lights.py)")); }
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DILead.M_DILead"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		Lead->SetLookMaterial(M);
	ApplyPacked();
	ApplyPlug();
}

float ADIWorkLight::LensGlow() const
{
	float G = 0.f;
	if (LensLook) LensLook->GetScalarParameterValue(TEXT("Glow"), G);
	return G;
}

void ADIWorkLight::ApplyLook()
{
	// Turned about the mast, then tilted; up the mast with what goes up and down it.
	Tilter->SetRelativeRotation(FRotator(Tilt, Pan, 0.f));
	Pivot->SetRelativeLocation(PivotBase + FVector(0.f, 0.f, MastUp));
	Mast->SetRelativeLocation(FVector(0.f, 0.f, MastUp));
	// (Switched on with no power: dark, its switch on; it lights as soon as it's plugged into a running generator.)
	const bool bLit = IsLit() && !bPacked;
	const bool bTwo = Info() && Info()->LampCount() > 1;
	Spot->SetVisibility(bLit);
	Spot2->SetVisibility(bLit && bTwo);
	// (Q2) The beam in the air is the real one, its light scattered in the volumetric fog and the shed's dusty air
	// (shadowed: Lights/DILightProfiles). The drawn cone is only for a player who has turned volumetric fog off.
	static IConsoleVariable* FogCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"));
	const bool bDrawnBeam = BeamLook != nullptr && !(FogCVar && FogCVar->GetInt() > 0);
	Beam->SetVisibility(bLit && bDrawnBeam);
	Beam2->SetVisibility(bLit && bTwo && bDrawnBeam);
	if (BeamLook)
	{
		BeamLook->SetScalarParameterValue(TEXT("Strength"), bLit ? BeamOn * (bTwo ? 0.6f : 1.f) : 0.f);
		if (const DeadIronLights::Kind* K = Info()) BeamLook->SetVectorParameterValue(TEXT("Colour"), FLinearColor::MakeFromColorTemperature(float(K->TemperatureK)));
	}
	if (LensLook)
	{
		float Nits = GlowOnNits;
		if (const DeadIronLights::Kind* K = Info())
		{
			const float Own = DILightProfiles::LensNits(DILightProfiles::ForModel(UTF8_TO_TCHAR(K->Id.c_str())));
			if (Own > 0.f) Nits = Own;
		}
		LensLook->SetScalarParameterValue(TEXT("Glow"), bLit ? Nits : 0.f);
		if (const DeadIronLights::Kind* K = Info())
		{
			// The glow's colour: white, a touch of the lamp's temperature (build 26: the panels looked dark and beige).
			const FLinearColor C = FMath::Lerp(FLinearColor::White, FLinearColor::MakeFromColorTemperature(float(K->TemperatureK)), 0.3f);
			LensLook->SetVectorParameterValue(TEXT("Colour"), C);
		}
	}
}

bool ADIWorkLight::HostSwitch(bool bNewOn, bool bEvenUnpowered)
{
	if (!HasAuthority()) return false;
	// (No power, no switching: the person, 2026-11-30.)
	if (!bPowered && !bEvenUnpowered) return false;
	if (bPacked && bNewOn) return false;
	bOn = bNewOn;
	ApplyLook();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s %s"), *GetName(), bOn ? TEXT("on") : TEXT("off"));
	return true;
}

void ADIWorkLight::HostAdjust(int32 Notches)
{
	if (!HasAuthority() || Notches == 0) return;
	const DeadIronLights::Kind* K = Info();
	if (!K) return;
	if (PushedBy && K->Slides()) Reach = float(DeadIronLights::Slide(*K, Reach, Notches));
	else Tilt = float(DeadIronLights::Tilt(*K, Tilt, Notches));
	ApplyLook();
}

void ADIWorkLight::HostSetTilt(float Deg)
{
	if (!HasAuthority()) return;
	if (const DeadIronLights::Kind* K = Info()) Tilt = float(DeadIronLights::Tilt(*K, Deg, 0));
	ApplyLook();
}

void ADIWorkLight::HostAim(float Dx, float Dy)
{
	const DeadIronLights::Kind* K = Info();
	if (!HasAuthority() || !K || bPacked) return;
	const DeadIronLights::Aim A = DeadIronLights::Drag(*K, DeadIronLights::Aim{Pan, Tilt}, Dx, Dy);
	Pan = float(A.Pan);
	Tilt = float(A.Tilt);
	ApplyLook();
}

void ADIWorkLight::HostMast(int32 Notches)
{
	const DeadIronLights::Kind* K = Info();
	if (!HasAuthority() || !K || !K->HasMast() || bPacked || Notches == 0) return;
	MastUp = float(DeadIronLights::Mast(*K, MastUp, Notches));
	ApplyLook();
}

void ADIWorkLight::HostSetMast(float InPan, float InUpCm)
{
	const DeadIronLights::Kind* K = Info();
	if (!HasAuthority() || !K) return;
	Pan = float(FMath::Clamp(double(InPan), -K->PanMax, K->PanMax));
	MastUp = K->HasMast() ? float(DeadIronLights::Mast(*K, InUpCm, 0)) : 0.f;
	ApplyLook();
}

bool ADIWorkLight::HostPack(bool bFold)
{
	const DeadIronLights::Kind* K = Info();
	if (!HasAuthority() || !K || !K->bPacks || bPacked == bFold) return false;
	if (bFold)
	{
		// Folded: switched off, its plug pulled out and put away with it.
		bOn = false;
		HostCoil();
	}
	else
	{
		// Stood up again where it lies, on the ground only.
		if (Riding) return false;
		if (PushedBy) HostLetGo();
	}
	bPacked = bFold;
	ApplyPacked();
	ForceNetUpdate();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s %s"), *GetName(), bPacked ? TEXT("folded up") : TEXT("stood up"));
	return true;
}

void ADIWorkLight::IgnoreWhileMoving(AActor* Other, bool bIgnore)
{
	if (!Other) return;
	Body->IgnoreActorWhenMoving(Other, bIgnore);
	if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Other->GetRootComponent())) P->IgnoreActorWhenMoving(this, bIgnore);
}

bool ADIWorkLight::HostPush(APawn* Who)
{
	if (!HasAuthority() || !Who || PushedBy) return false;
	// Taken hold of on a truck's bed: it comes down to the ground in front of them as they push it.
	if (AActor* T = Riding.Get())
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Riding = nullptr;
		ApplyRiding();
		CameOff = T;
		CameOffFor = 1.5f;
		SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f));
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s taken off %s"), *GetName(), *T->GetName());
	}
	const DeadIronLights::Kind* K = Info();
	PushedBy = Who;
	Reach = K ? float(K->HoldCm) : 90.f;
	StuckFor = 0.f;
	IgnoreWhileMoving(Who, true);
	// (Their hands are on it: no tool can be taken till they let go, and key 1 lets go: Lights/DIWorkLightHands.)
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(BusyName);
	if (K && K->bUnderTrucks)
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* T : Trucks->All())
				if (IsValid(T)) Body->IgnoreActorWhenMoving(T, true);
	return true;
}

void ADIWorkLight::HostLetGo()
{
	if (!HasAuthority() || !PushedBy) return;
	IgnoreWhileMoving(PushedBy, false);
	if (UDIKitComponent* Kit = UDIKitComponent::Of(PushedBy)) Kit->ClearHandsBusy(BusyName);
	// A folded one carried in the arms: set down on what is under it (the floor, a bench).
	if (LiftNow > 0.f)
	{
		// (Not onto a truck's body beside it, as FloorAt: lifted onto her bed it rides her, Riding. With her
		// collision from her real pieces, 9 Dec, PR 573, worklights:truck: stood 86 cm up on her side.)
		FVector At = GetActorLocation();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightSetDown), false, this);
		Q.AddIgnoredActor(PushedBy);
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* T : Trucks->All())
				if (IsValid(T)) Q.AddIgnoredActor(T);
		FHitResult Hit;
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 5), At - FVector(0, 0, LiftNow + 60.f), ECC_WorldStatic, Q)) At.Z = Hit.ImpactPoint.Z + FloorLift;
		else At.Z = FloorAt(At, float(At.Z - LiftNow));
		SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
		LiftNow = 0.f;
	}
	PushedBy = nullptr;
	if (const DeadIronLights::Kind* K = Info()) Reach = float(K->HoldCm);
}

void ADIWorkLight::HostLay(const FVector& At, float Yaw)
{
	if (!HasAuthority()) return;
	const float Z = FloorAt(At, float(At.Z));
	SetActorLocationAndRotation(FVector(At.X, At.Y, Z), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

float ADIWorkLight::FloorAt(const FVector& At, float Fallback) const
{
	UWorld* W = GetWorld();
	if (!W) return Fallback;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightFloor), false, this);
	if (PushedBy) Q.AddIgnoredActor(PushedBy);
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* T : Trucks->All())
			if (IsValid(T)) Q.AddIgnoredActor(T);
	FHitResult Hit;
	// From a little above the light's own feet (not from 3 m: under a truck, that's her).
	const FVector From(At.X, At.Y, Fallback + 40.f);
	if (W->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 120.f), ECC_WorldStatic, Q)) return float(Hit.ImpactPoint.Z) + FloorLift;
	// Nothing within reach under it (taken off a truck's bed 1.4 m up, 9 Dec: it stood there in the air):
	// down to whatever floor is further below.
	if (W->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 500.f), ECC_WorldStatic, Q)) return float(Hit.ImpactPoint.Z) + FloorLift;
	return Fallback;
}

void ADIWorkLight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyPlug();
	if (!HasAuthority()) return;
	CameOffFor = FMath::Max(0.f, CameOffFor - DeltaSeconds);
	if (!PushedBy) return;
	// Let go when its pusher has gone, sits in a truck (no longer their own pawn), or it's stuck.
	const AController* C = IsValid(PushedBy) ? PushedBy->GetController() : nullptr;
	if (!C || C->GetPawn() != PushedBy)
	{
		HostLetGo();
		return;
	}
	const FVector Me = PushedBy->GetActorLocation();
	const FVector Now = GetActorLocation();
	const DeadIronLights::Pose Want = DeadIronLights::HeldAt({Me.X, Me.Y, PushedBy->GetActorRotation().Yaw}, Reach);
	const DeadIronLights::Pose Next = DeadIronLights::Follow({Now.X, Now.Y, GetActorRotation().Yaw}, Want, DeltaSeconds);
	// (A folded one is carried in the arms, PackedCarryCm over the floor.)
	const float Carry = bPacked ? PackedCarryCm : 0.f;
	const float Z = FloorAt(FVector(Next.X, Next.Y, Now.Z - LiftNow), float(Now.Z) - LiftNow) + Carry;
	LiftNow = Carry;
	// Swept against walls, props and trucks with its body's box lifted a few centimetres off the floor:
	// a sweep along the floor that starts touching it never moves (0.3.0: "they rotate but do not move").
	const FQuat Turn = FRotator(0.f, float(Next.Yaw), 0.f).Quaternion();
	const FVector To(Next.X, Next.Y, Z);
	FVector Go = To;
	if (UWorld* W = GetWorld())
	{
		const FBox B = Body->GetStaticMesh() ? Body->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-20.0), FVector(20.0));
		const FVector Ext = B.GetExtent();
		const FVector Mid = B.GetCenter();
		const FVector Lift(0.0, 0.0, 4.0);
		const FVector Start = Now + GetActorQuat().RotateVector(Mid) + Lift;
		const FVector End = To + Turn.RotateVector(Mid) + Lift;
		const FVector Half(FMath::Max(2.0, Ext.X * 0.95), FMath::Max(2.0, Ext.Y * 0.95), FMath::Max(2.0, Ext.Z - 4.0));
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightPush), false, this);
		Q.AddIgnoredActor(PushedBy);
		const DeadIronLights::Kind* K = Info();
		if (K && K->bUnderTrucks)
			if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
				for (ADITruck* T : Trucks->All())
					if (IsValid(T)) Q.AddIgnoredActor(T);
		// (Coming down off a truck's bed: clear of her first.)
		if (CameOffFor > 0.f && CameOff.IsValid()) Q.AddIgnoredActor(CameOff.Get());
		FCollisionResponseParams R;
		R.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		FHitResult Hit;
		if (W->SweepSingleByChannel(Hit, Start, End, Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Q, R))
		{
			if (Hit.bStartPenetrating) Go = FVector::DotProduct(End - Start, Hit.ImpactNormal) >= 0.0 ? To : FVector(Now.X, Now.Y, Z);
			else Go = Now + (To - Now) * Hit.Time;
		}
	}
	SetActorLocationAndRotation(Go, Turn, false, nullptr, ETeleportType::TeleportPhysics);
	// Up against a wall or a wheel with its pusher walking on: let go, where it is.
	const float Lag = float(FVector::Dist2D(GetActorLocation(), FVector(Want.X, Want.Y, 0.0)));
	StuckFor = Lag > StuckCm ? StuckFor + DeltaSeconds : 0.f;
	if (StuckFor > StuckSeconds)
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s caught on something, let go"), *GetName());
		HostLetGo();
	}
}

// ---- power ----

void ADIWorkLight::HostFeed(AActor* Gen, bool bNewPowered)
{
	if (!HasAuthority()) return;
	if (Feed.Get() == Gen && bPowered == bNewPowered) return;
	const bool bWasLit = IsLit();
	Feed = Gen;
	bPowered = bNewPowered;
	ApplyFeed();
	ApplyLook();
	if (bWasLit != IsLit())
		{ UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s %s"), *GetName(), IsLit() ? TEXT("has power: lit") : TEXT("lost its power")); }
}

void ADIWorkLight::ApplyFeed() { ApplyLook(); }

// ---- the plug ----

FVector ADIWorkLight::LeadOut() const
{
	if (Body->GetStaticMesh() && Body->GetStaticMesh()->FindSocket(TEXT("LeadOut"))) return Body->GetSocketLocation(TEXT("LeadOut"));
	return GetActorLocation() - GetActorForwardVector() * 15.0 + FVector(0, 0, 8);
}

void ADIWorkLight::PlugPlace(FVector& At, FRotator& Rot) const
{
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	switch (DeadIronLights::EPlugAt(PlugState))
	{
	case DeadIronLights::EPlugAt::Hand:
		if (IsValid(PlugHand))
		{
			// In the right hand, low in front of them, pins forward.
			const FRotator View = PlugHand->IsLocallyControlled() && PlugHand->GetController() ? PlugHand->GetController()->GetControlRotation() : PlugHand->GetBaseAimRotation();
			const FRotator Flat(0.f, View.Yaw, 0.f);
			At = PlugHand->GetPawnViewLocation() + View.Vector() * 42.0 + FRotationMatrix(Flat).GetUnitAxis(EAxis::Y) * 14.0 - FVector(0, 0, 24);
			Rot = FRotator(FMath::Clamp(View.Pitch, -40.f, 30.f), View.Yaw, 0.f);
			return;
		}
		break;
	case DeadIronLights::EPlugAt::Wall:
		if (Pw && Pw->SocketOutlet(PlugWall, PlugHole, At, Rot)) return;
		break;
	case DeadIronLights::EPlugAt::Generator:
		if (Pw && IsValid(PlugGen) && Pw->GenOutlet(PlugGen, PlugHole, At, Rot)) return;
		break;
	default:
		break;
	}
	// A mast light keeps its plug in the dummy socket on its mast (the person, 0.11.0: "plug needs to hang on the
	// side rather than clip through the floor"): pins into it, the way the light faces.
	if (const DeadIronLights::Kind* K = Info(); K && K->bSwitchBox)
	{
		At = GetActorTransform().TransformPosition(FVector(K->Hook[0], K->Hook[1], K->Hook[2]));
		Rot = GetActorRotation();
		return;
	}
	// Coiled: lying on its side on the floor (or the truck's bed) just clear of the light's back, where you stand
	// to push it, so it is seen and clicked (0.6.0 tucked one under its frame, hard to pick up).
	double Back = -30.0;
	if (const UStaticMesh* BM = Body->GetStaticMesh()) Back = FMath::Min(Back, double(BM->GetBoundingBox().Min.X));
	At = GetActorLocation() + GetActorForwardVector() * (Back - 22.0) + GetActorRightVector() * 18.0 + FVector(0, 0, 2.7);
	Rot = FRotator(0.f, GetActorRotation().Yaw + 150.f, 90.f);
}

void ADIWorkLight::ApplyPlug()
{
	if (!Plug || !Lead || bPacked) return;
	FVector At;
	FRotator Rot;
	PlugPlace(At, Rot);
	Plug->SetWorldLocationAndRotation(At, Rot);
	// The lead: its length the straight run with a little slack (coiled: a short loop), so it lies and sags.
	const FVector From = Lead->GetComponentLocation();
	const FVector To = Plug->GetStaticMesh() && Plug->DoesSocketExist(TEXT("Cord")) ? Plug->GetSocketLocation(TEXT("Cord")) : At;
	const float D = float(FVector::Dist(From, To));
	if (!Lead->IsVisible()) Lead->SetVisibility(true);
	Lead->Lay(From, To, PlugState == uint8(DeadIronLights::EPlugAt::Coiled) ? D + 25.f : D * 1.06f + 30.f);
}

void ADIWorkLight::HostTakePlug(APawn* Who)
{
	if (!HasAuthority() || !Who || bPacked) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Hand);
	PlugHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(PlugBusyName);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s's plug in %s's hand"), *GetName(), *Who->GetName());
	ForceNetUpdate();
}

void ADIWorkLight::HostPlugWall(int32 Socket, int32 Outlet)
{
	if (!HasAuthority()) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Wall);
	PlugWall = Socket;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s plugged into wall socket %d (%d)"), *GetName(), Socket, Outlet);
	ForceNetUpdate();
}

void ADIWorkLight::HostPlugGenerator(AActor* Gen, int32 Outlet)
{
	if (!HasAuthority() || !Gen) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Generator);
	PlugGen = Gen;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s plugged into %s (%d)"), *GetName(), *Gen->GetName(), Outlet);
	ForceNetUpdate();
}

void ADIWorkLight::HostCoil()
{
	if (!HasAuthority()) return;
	if (PlugHand)
		if (UDIKitComponent* Kit = UDIKitComponent::Of(PlugHand)) Kit->ClearHandsBusy(PlugBusyName);
	PlugState = uint8(DeadIronLights::EPlugAt::Coiled);
	PlugHand = nullptr;
	PlugWall = -1;
	PlugGen = nullptr;
	PlugHole = 0;
	ForceNetUpdate();
}

// ---- riding on a truck ----

void ADIWorkLight::ApplyRiding()
{
	// On her: looked at (to take hold of again), never bumped into; her body is the physics.
	if (Riding)
	{
		Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Body->SetCollisionResponseToAllChannels(ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	else
	{
		Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		if (const DeadIronLights::Kind* K = Info())
			if (K->bUnderTrucks) Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
}

bool ADIWorkLight::LoadSpot(const FVector& From, ADITruck*& OutTruck, FVector& OutAt, FString& Why) const
{
	OutTruck = nullptr;
	// The nearest truck's load floor (Gear/DILoadSpace: her bed, her deck, the floor behind a car's seats; her
	// body's box over it doesn't count), within LoadNear of the light, reached by whoever lifts it on.
	TArray<FDILoadSpace> Spaces;
	FDILoadSpace::Near(this, GetActorLocation(), 1500.f, Spaces);
	const FDILoadSpace* Best = nullptr;
	double BestD = LoadNear;
	FVector Mine = FVector::ZeroVector;
	for (const FDILoadSpace& S : Spaces)
	{
		if (S.bRoof) continue;
		const FVector L = S.Frame().InverseTransformPosition(GetActorLocation());
		const double D = DeadIronGear::DistToRect(S.Rect, L.X, L.Y);
		if (D >= BestD) continue;
		BestD = D;
		Best = &S;
		Mine = L;
	}
	if (!Best)
	{
		Why = TEXT("Push it up to a truck's bed or deck, or look into her, to lift it on");
		return false;
	}
	// (Whoever stands at From: the host checks the one lifting it.)
	const FVector MeAt = Best->Frame().InverseTransformPosition(From);
	if (!DeadIronGear::CanReachFloor(DeadIronGear::DistToRect(Best->Rect, MeAt.X, MeAt.Y) - 60.0))
	{
		Why = FString::Printf(TEXT("Go up to her to lift it %s"), *Best->OnWords());
		return false;
	}
	// On her floor: in from its edge by the light's own half size, nearest where it stands.
	const FBox B = Body->GetStaticMesh() ? Body->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-20.0), FVector(20.0));
	// (A folded one is long and narrow: its narrow half, so it goes in a car's boot; it may lie a little over an edge.)
	const double Half = (bPacked ? FMath::Min(B.GetExtent().X, B.GetExtent().Y) : FMath::Max(B.GetExtent().X, B.GetExtent().Y)) + 5.0;
	const DeadIronGear::LoadRect& R = Best->Rect;
	if (R.X1 - R.X0 < 2.0 * Half || R.Y1 - R.Y0 < 2.0 * Half)
	{
		Why = FString::Printf(TEXT("No room for it %s"), *Best->OnWords());
		return false;
	}
	const double X = FMath::Clamp(Mine.X, R.X0 + Half, R.X1 - Half), Y = FMath::Clamp(Mine.Y, R.Y0 + Half, R.Y1 - Half);
	OutTruck = Best->Truck.Get();
	OutAt = Best->ToWorld(X, Y) + FVector(0.0, 0.0, FloorLift);
	return OutTruck != nullptr;
}

bool ADIWorkLight::HostLoadOn(ADITruck* Truck, const FVector& At, float Yaw)
{
	if (!HasAuthority() || !IsValid(Truck)) return false;
	if (PushedBy) HostLetGo();
	LiftNow = 0.f;
	// (Its plug comes out and is coiled by its foot: it rides unplugged.)
	HostCoil();
	Riding = Truck;
	ApplyRiding();
	SetActorLocationAndRotation(At, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	// (Not welded into her physics: carried along by her, as a thing on her bed.)
	AttachToActor(Truck, FAttachmentTransformRules(EAttachmentRule::KeepWorld, false));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] work lights: %s lifted onto %s at %s"), *GetName(), *Truck->GetName(), *At.ToCompactString());
	return true;
}
