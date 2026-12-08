#include "Weld/DIWelder.h"

#include "CableComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Look/DIFittings.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Weld/DIWeldFx.h"
#include "Weld/DIWeldSubsystem.h"

const FName ADIWelder::PlugBusyName(TEXT("welder plug"));
const FName ADIWelder::TorchBusyName(TEXT("weld torch"));

namespace DIWelderDetail
{
// The torch (Tools/fittings migTorch): about 24 cm from its nozzle's mouth (its origin, the nozzle along its z) to
// where its lead leaves its spring guard, the swan neck bending its handle 45 degrees off toward its x.
constexpr float TorchLongCm = 24.f;
}
using namespace DIWelderDetail;

ADIWelder::ADIWelder()
{
	bReplicates = true;
	bAlwaysRelevant = true;   // (one or two in a level; everyone near should see its leads and its arc)
	PrimaryActorTick.bCanEverTick = true;
	// (After the gear has put the cart where it is this frame.)
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	// Its 3-pin plug (the work lights' own, /Game/Lights/SM_DIPlug) and its lead from the cart.
	Plug = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plug"));
	Plug->SetupAttachment(Root);
	Plug->SetUsingAbsoluteLocation(true);
	Plug->SetUsingAbsoluteRotation(true);
	Plug->SetMobility(EComponentMobility::Movable);
	Plug->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plug->SetCastShadow(false);
	Lead = CreateDefaultSubobject<UCableComponent>(TEXT("Lead"));
	Lead->SetupAttachment(Root);
	Lead->SetUsingAbsoluteLocation(true);
	Lead->NumSegments = 16;
	Lead->CableWidth = 1.1f;
	Lead->NumSides = 5;
	Lead->bEnableCollision = false;
	Lead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lead->SetCastShadow(false);
	Lead->bAttachEnd = true;
	Lead->SetAttachEndToComponent(Plug, TEXT("Cord"));
	// Its torch and the torch's lead.
	Torch = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Torch"));
	Torch->SetupAttachment(Root);
	Torch->SetUsingAbsoluteLocation(true);
	Torch->SetUsingAbsoluteRotation(true);
	Torch->SetUsingAbsoluteScale(true);
	Torch->SetMobility(EComponentMobility::Movable);
	Torch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Torch->SetCastShadow(false);
	TorchLead = CreateDefaultSubobject<UCableComponent>(TEXT("TorchLead"));
	TorchLead->SetupAttachment(Root);
	TorchLead->SetUsingAbsoluteLocation(true);
	TorchLead->NumSegments = 20;
	TorchLead->CableWidth = 1.6f;
	TorchLead->NumSides = 6;
	TorchLead->bEnableCollision = false;
	TorchLead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TorchLead->SetCastShadow(false);
	TorchLead->bAttachEnd = true;
	TorchLead->SetAttachEndToComponent(Torch, TEXT("Lead"));   // (the back of its handle: the model's socket)
	TorchLead->EndLocation = FVector::ZeroVector;
	// The arc's glare: a small bright blue-white light at the torch's tip while it is struck.
	Glare = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glare"));
	Glare->SetupAttachment(Root);
	Glare->SetUsingAbsoluteLocation(true);
	Glare->SetMobility(EComponentMobility::Movable);
	Glare->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));
	Glare->SetIntensity(9000.f);
	Glare->SetAttenuationRadius(450.f);
	Glare->SetCastShadows(false);
	Glare->SetVisibility(false);
	WeldFx = CreateDefaultSubobject<UDIWeldFx>(TEXT("WeldFx"));
}

void ADIWelder::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWelder, Cart);
	DOREPLIFETIME(ADIWelder, bPowered);
	DOREPLIFETIME(ADIWelder, Feed);
	DOREPLIFETIME(ADIWelder, PlugState);
	DOREPLIFETIME(ADIWelder, PlugHand);
	DOREPLIFETIME(ADIWelder, PlugWall);
	DOREPLIFETIME(ADIWelder, PlugGen);
	DOREPLIFETIME(ADIWelder, PlugHole);
	DOREPLIFETIME(ADIWelder, TorchHand);
	DOREPLIFETIME(ADIWelder, bArc);
	DOREPLIFETIME(ADIWelder, ArcPoint);
}

ADIWelder* ADIWelder::SpawnFor(AActor* Cart)
{
	UWorld* W = Cart ? Cart->GetWorld() : nullptr;
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIWelder* Wd = W->SpawnActor<ADIWelder>(ADIWelder::StaticClass(), Cart->GetActorTransform(), SP);
	if (!Wd) return nullptr;
	Wd->Cart = Cart;
	Wd->OnRep_Cart();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weld: a welder for %s"), *Cart->GetName());
	return Wd;
}

void ADIWelder::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* PlugM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Lights/SM_DIPlug.SM_DIPlug"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Plug->SetStaticMesh(PlugM);
	else { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: /Game/Lights/SM_DIPlug isn't imported (run Tools/lights/ue_import_lights.py)")); }
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DILead.M_DILead"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Lead->SetMaterial(0, M);
		TorchLead->SetMaterial(0, M);
	}
	if (UStaticMesh* TorchM = DIFittings::Mesh(TEXT("MigTorch"))) Torch->SetStaticMesh(TorchM);
	Follow();
	ApplyLeads();
}

void ADIWelder::OnRep_Cart() { Follow(); }

bool ADIWelder::IsInUse() const { return IsValid(Cart) && !Cart->IsHidden(); }

FBox ADIWelder::CartBox() const
{
	if (!IsValid(Cart)) return FBox::BuildAABB(GetActorLocation() + FVector(0, 0, 50), FVector(30.f));
	FVector Mid, Half;
	Cart->GetActorBounds(true, Mid, Half);
	if (Half.IsNearlyZero()) Half = FVector(30.f);
	return FBox::BuildAABB(Mid, Half);
}

void ADIWelder::Follow()
{
	if (IsValid(Cart)) SetActorLocationAndRotation(Cart->GetActorLocation(), Cart->GetActorRotation());
	const bool bShow = IsInUse();
	if (IsHidden() == bShow) SetActorHiddenInGame(!bShow);
}

void ADIWelder::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Follow();
	if (HasAuthority())
	{
		// Put away (the upgrade sold, or the cart out of use): the plug and the torch come back.
		if (!IsInUse())
		{
			if (PlugState != uint8(DeadIronLights::EPlugAt::Coiled)) HostCoil();
			if (TorchHand) HostHangTorch();
		}
		// The torch's lead won't reach: it's pulled from the hand and hangs back on the cart.
		if (TorchHand)
		{
			const double Most = UDIWeldSubsystem::Tune().TorchLeadCm + 60.0;
			if (!IsValid(TorchHand) || FVector::Dist(TorchHand->GetActorLocation(), TorchHook()) > Most)
			{
				if (IsValid(TorchHand))
					if (UDIKitComponent* K = UDIKitComponent::Of(TorchHand)) K->ClientSay(TEXT("The welding torch's lead won't reach: it's back on the welder"));
				HostHangTorch();
			}
		}
		if (bArc)
		{
			ArcFor -= DeltaSeconds;
			if (ArcFor <= 0.f || !bPowered || !TorchHand)
			{
				bArc = false;
				ArcFor = 0.f;
			}
		}
	}
	ApplyLeads();
}

// ---- power ----

double ADIWelder::DrawW() const
{
	const DeadIronWeld::WeldTuning& T = UDIWeldSubsystem::Tune();
	return bArc ? T.ArcW : T.IdleW;
}

void ADIWelder::HostFeed(AActor* Gen, bool bNewPowered)
{
	if (!HasAuthority()) return;
	if (Feed.Get() == Gen && bPowered == bNewPowered) return;
	Feed = Gen;
	bPowered = bNewPowered;
	if (!bPowered) bArc = false;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weld: %s %s"), *GetName(), bPowered ? TEXT("has power") : TEXT("lost its power"));
	ForceNetUpdate();
}

FVector ADIWelder::LeadOut() const
{
	// Low at the cart's back corner.
	const FBox B = CartBox();
	const FVector Back = -GetActorForwardVector() * B.GetExtent().X * 0.8 + GetActorRightVector() * B.GetExtent().Y * 0.6;
	return FVector(B.GetCenter().X + Back.X, B.GetCenter().Y + Back.Y, B.Min.Z + 25.0);
}

void ADIWelder::PlugPlace(FVector& At, FRotator& Rot) const
{
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	switch (DeadIronLights::EPlugAt(PlugState))
	{
	case DeadIronLights::EPlugAt::Hand:
		if (IsValid(PlugHand))
		{
			// In the right hand, low in front of them, pins forward (as a work light's).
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
	// Coiled: on the floor by the cart's back corner, on its side, where it's seen and clicked.
	const FBox B = CartBox();
	const FVector Out = -GetActorForwardVector() * (B.GetExtent().X + 22.0) + GetActorRightVector() * B.GetExtent().Y * 0.6;
	At = FVector(B.GetCenter().X + Out.X, B.GetCenter().Y + Out.Y, B.Min.Z + 2.7);
	Rot = FRotator(0.f, GetActorRotation().Yaw + 150.f, 90.f);
}

void ADIWelder::HostTakePlug(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Hand);
	PlugHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(PlugBusyName);
	ForceNetUpdate();
}

void ADIWelder::HostPlugWall(int32 Socket, int32 Outlet)
{
	if (!HasAuthority()) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Wall);
	PlugWall = Socket;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weld: %s plugged into wall socket %d (%d)"), *GetName(), Socket, Outlet);
	ForceNetUpdate();
}

void ADIWelder::HostPlugGenerator(AActor* Gen, int32 Outlet)
{
	if (!HasAuthority() || !Gen) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Generator);
	PlugGen = Gen;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weld: %s plugged into %s (%d)"), *GetName(), *Gen->GetName(), Outlet);
	ForceNetUpdate();
}

void ADIWelder::HostCoil()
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

// ---- the torch ----

FVector ADIWelder::TorchHook() const
{
	// Hung at the cart's front top corner.
	const FBox B = CartBox();
	const FVector Front = GetActorForwardVector() * B.GetExtent().X * 0.9 + GetActorRightVector() * B.GetExtent().Y * 0.7;
	return FVector(B.GetCenter().X + Front.X, B.GetCenter().Y + Front.Y, B.Max.Z - 4.0);
}

FVector ADIWelder::TorchTip() const
{
	if (IsValid(TorchHand))
	{
		const FRotator View = TorchHand->IsLocallyControlled() && TorchHand->GetController() ? TorchHand->GetController()->GetControlRotation() : TorchHand->GetBaseAimRotation();
		const FRotator Flat(0.f, View.Yaw, 0.f);
		return TorchHand->GetPawnViewLocation() + View.Vector() * (48.0 + TorchLongCm) + FRotationMatrix(Flat).GetUnitAxis(EAxis::Y) * 10.0 - FVector(0, 0, 16);
	}
	return TorchHook() - FVector(0, 0, TorchLongCm);
}

void ADIWelder::HostTakeTorch(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	if (TorchHand && TorchHand != Who) HostHangTorch();
	TorchHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(TorchBusyName);
	ForceNetUpdate();
}

void ADIWelder::HostHangTorch()
{
	if (!HasAuthority()) return;
	if (IsValid(TorchHand))
		if (UDIKitComponent* Kit = UDIKitComponent::Of(TorchHand)) Kit->ClearHandsBusy(TorchBusyName);
	TorchHand = nullptr;
	bArc = false;
	ForceNetUpdate();
}

void ADIWelder::HostArc(const FVector& At)
{
	if (!HasAuthority() || !bPowered) return;
	bArc = true;
	ArcFor = ArcHold;
	ArcPoint = At;
}

void ADIWelder::ApplyLeads()
{
	const bool bShow = !IsHidden();
	// The plug and its lead.
	FVector At;
	FRotator Rot;
	PlugPlace(At, Rot);
	Plug->SetWorldLocationAndRotation(At, Rot);
	const FVector From = LeadOut();
	Lead->SetWorldLocation(From);
	const FVector To = Plug->GetStaticMesh() && Plug->DoesSocketExist(TEXT("Cord")) ? Plug->GetSocketLocation(TEXT("Cord")) : At;
	const float D = float(FVector::Dist(From, To));
	Lead->CableLength = PlugState == uint8(DeadIronLights::EPlugAt::Coiled) ? D + 25.f : D * 1.06f + 30.f;
	// The torch: in a hand, its nozzle pointing where they look and its handle under it; else hung by the back of
	// its handle from the cart's hook, its nozzle down.
	const FVector Tip = TorchTip();
	const FVector Hook = TorchHook();
	const UStaticMesh* TorchM = Torch->GetStaticMesh();
	FVector Along = FVector(0, 0, -1);
	if (IsValid(TorchHand))
	{
		const FRotator View = TorchHand->IsLocallyControlled() && TorchHand->GetController() ? TorchHand->GetController()->GetControlRotation() : TorchHand->GetBaseAimRotation();
		Along = View.Vector();
		// (The model's nozzle along its z, its handle off toward its x: x down, or ahead of the cart looking straight down.)
		const FVector Under = FMath::Abs(Along.Z) > 0.95 ? GetActorForwardVector() : FVector::DownVector;
		Torch->SetWorldTransform(DIFittings::Put(TorchM, FTransform(FRotationMatrix::MakeFromZX(Along, Under).ToQuat(), Tip)));
	}
	else
	{
		const FVector Back = DIFittings::At(TorchM, TEXT("Lead"), FVector(0, 0, -TorchLongCm));
		const FQuat Hang = FQuat(FRotator(0.f, GetActorRotation().Yaw, 0.f)) * FQuat::FindBetweenNormals(Back.GetSafeNormal(), FVector::UpVector);
		Torch->SetWorldTransform(DIFittings::Put(TorchM, FTransform(Hang, Hook - Hang.RotateVector(Back))));
	}
	TorchLead->SetWorldLocation(FVector(Hook.X, Hook.Y, CartBox().Min.Z + 40.0));
	const float TD = float(FVector::Dist(TorchLead->GetComponentLocation(), Tip));
	TorchLead->CableLength = IsValid(TorchHand) ? TD * 1.08f + 40.f : TD + 30.f;
	// The arc's glare at the tip.
	const bool bGlare = bShow && bArc;
	Glare->SetWorldLocation(Tip + Along * 3.0);
	if (Glare->IsVisible() != bGlare) Glare->SetVisibility(bGlare);
	if (bGlare) Glare->SetIntensity(7000.f + 4000.f * FMath::FRand());
	for (USceneComponent* C : {static_cast<USceneComponent*>(Plug), static_cast<USceneComponent*>(Lead), static_cast<USceneComponent*>(Torch), static_cast<USceneComponent*>(TorchLead)})
		if (C->IsVisible() != bShow) C->SetVisibility(bShow);
}
