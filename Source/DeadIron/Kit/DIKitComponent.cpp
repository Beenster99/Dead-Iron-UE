#include "Kit/DIKitComponent.h"
#include "UI/Front/DIStyle.h"
#include "UI/DIInputDevice.h"
#include "UI/DIPrompts.h"
#include "EngineUtils.h"
#include "Vehicle/DITruck.h"
#include "Game/DIKeys.h"
// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot.
// (Each key slot, or the action's controller button by Dead Iron's LB rules: Game/DIKeys, Docs/Controller.md.)
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))


#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kit/DIKitItem.h"
#include "Look/DILookDescriber.h"
#include "Gear/DILoadSpace.h"
#include "Kit/DIOilSquirt.h"
#include "Kit/DIKitTable.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/UnrealNetwork.h"

namespace DIKitComponentDetail
{
const TCHAR* HotBarSection = TEXT("DeadIron.HotBar");
// The hot bar's keys in order (1 2 ... 9 0 unless rebound in Settings > Controller > Key bindings).
FString KeyLabel(int32 I) { return FDIKeys::KeyName(FDIKeys::Get((EDIKey)((int32)EDIKey::Hot1 + FMath::Clamp(I, 0, 9)))); }

void Shadowed(UCanvas* C, UFont* F, const FString& S, float X, float Y, const FColor& Col)
{
	C->SetDrawColor(FColor(0, 0, 0, 200));
	C->DrawText(F, S, X + 1.f, Y + 1.f);
	C->SetDrawColor(Col);
	C->DrawText(F, S, X, Y);
}
} // namespace DIKitComponentDetail
using namespace DIKitComponentDetail;

UDIKitComponent::UDIKitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

UDIKitComponent* UDIKitComponent::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIKitComponent>() : nullptr; }

void UDIKitComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIKitComponent, Tool);
	DOREPLIFETIME(UDIKitComponent, Carried);
	DOREPLIFETIME(UDIKitComponent, BusyBy);
	DOREPLIFETIME(UDIKitComponent, BusyTools);
	DOREPLIFETIME_CONDITION(UDIKitComponent, Packed, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDIKitComponent, bSquirt, COND_SkipOwner);
	DOREPLIFETIME(UDIKitComponent, bLeftTorch);
}

APawn* UDIKitComponent::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIKitComponent::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

const FName UDIKitComponent::TorchKind(TEXT("torch"));

void UDIKitComponent::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIKitComponent::DrawHud);
	LoadHotBar();
	Shown = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("KitInHand"));
	Shown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shown->SetCastShadow(false);
	Shown->SetupAttachment(GetOwner()->GetRootComponent());
	Shown->RegisterComponent();
	Shown->SetVisibility(false);
	LeftShown = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("KitInLeftHand"));
	LeftShown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LeftShown->SetCastShadow(false);
	LeftShown->SetupAttachment(GetOwner()->GetRootComponent());
	LeftShown->RegisterComponent();
	LeftShown->SetVisibility(false);
	ShowHands();
	ShowLeft();
}

void UDIKitComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	if (bPanel) OpenPanel(false);
	if (Squirt) Squirt->End();
	// Leaving: what they carried is put down.
	if (GetOwnerRole() == ROLE_Authority && Carried) HostDropCarried();
	Super::EndPlay(Reason);
}

float UDIKitComponent::PackKg() const
{
	float Kg = 0.f;
	for (const FDIPacked& P : Packed)
		if (const DeadIronKit::ItemKind* K = DIKit::Kind(P.Kind)) Kg += float(DIKit::Table().MassOf(*K, P.Amount));
	return Kg;
}

void UDIKitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority)
	{
		// What they carried is no longer theirs (fitted by someone else, destroyed).
		if (Carried && Carried->Holder() != Pawn())
		{
			Carried = nullptr;
			OnRep_Hands();
		}
	}
	if (LocalPC()) Local(DeltaTime);
	TickSquirt(DeltaTime);
}

// ---- the oil can's squirt (Kit/DIOilSquirt) ----

bool UDIKitComponent::Squirting() const { return LocalPC() ? bLocalSquirt : bSquirt; }
int32 UDIKitComponent::SquirtDrops() const { return Squirt ? Squirt->Drops() : 0; }
bool UDIKitComponent::SquirtSounding() const { return Squirt && Squirt->Sounding(); }

void UDIKitComponent::TickSquirt(float Dt)
{
	if (APlayerController* PC = LocalPC())
	{
		// Left mouse held with the can in hand, in the world (no menu or pack open, not sat in a truck).
		const bool bCanInHand = Tool == TEXT("oilcan") && Shown && Shown->IsVisible() && !Shown->bHiddenInGame;
		const bool bWant = bCanInHand && !bPanel && !PC->bShowMouseCursor && (bTestSquirt || DI_DOWN(Work));
		if (bWant != bLocalSquirt)
		{
			bLocalSquirt = bWant;
			if (GetOwnerRole() == ROLE_Authority) bSquirt = bWant;
			else ServerSetSquirt(bWant);
		}
	}
	// (The host's guard: no can in hand, no squirt, should the owner's word not come.)
	if (GetOwnerRole() == ROLE_Authority && bSquirt && Tool != TEXT("oilcan")) bSquirt = false;
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!Squirt)
	{
		if (!Squirting()) return;
		Squirt = MakeShared<FDIOilSquirt>();
	}
	Squirt->Tick(this, Squirting(), Dt);
}

void UDIKitComponent::ServerSetSquirt_Implementation(bool bOn) { bSquirt = bOn && Tool == TEXT("oilcan"); }

// ---- the owner's machine ----

bool UDIKitComponent::Pressed(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->WasInputKeyJustPressed(K);
}

bool UDIKitComponent::Down(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->IsInputKeyDown(K);
}

void UDIKitComponent::Say(const FString& S, float For)
{
	Said = S;
	const UWorld* W = GetWorld();
	SaidUntil = (W ? W->GetTimeSeconds() : 0.0) + For;
}

void UDIKitComponent::ClientSay_Implementation(const FString& S)
{
	if (!S.IsEmpty()) Say(S);
}

void UDIKitComponent::ClaimAim(float Dist, FName By)
{
	if (ClaimFrame != GFrameCounter)
	{
		ClaimFrame = GFrameCounter;
		ClaimDist = 1e9f;
		ClaimBy = NAME_None;
	}
	if (Dist < ClaimDist)
	{
		ClaimDist = Dist;
		ClaimBy = By;
	}
}

void UDIKitComponent::TakeWorkPress(FName By)
{
	WorkTakenFrame = GFrameCounter;
	WorkTakenBy = By;
}
bool UDIKitComponent::WorkPressTaken() const { return WorkTakenFrame == GFrameCounter; }
FName UDIKitComponent::WorkPressTakenBy() const { return WorkPressTaken() ? WorkTakenBy : NAME_None; }

float UDIKitComponent::ClaimedAim() const { return GFrameCounter - ClaimFrame <= 1 ? ClaimDist : 1e9f; }
FName UDIKitComponent::ClaimedBy() const { return GFrameCounter - ClaimFrame <= 1 ? ClaimBy : NAME_None; }

void UDIKitComponent::LoadHotBar()
{
	HotBar.Init(NAME_None, 10);
	const std::vector<std::string>& Def = DIKit::Table().DefaultHotBar();
	for (int32 i = 0; i < 10 && i < int32(Def.size()); i++) HotBar[i] = DIKit::ToName(Def[size_t(i)]);
	if (!GConfig) return;
	TArray<FString> Saved;
	if (GConfig->GetArray(HotBarSection, TEXT("Keys"), Saved, GGameUserSettingsIni) == 10)
		for (int32 i = 1; i < 10; i++) HotBar[i] = Saved[i].IsEmpty() ? NAME_None : FName(*Saved[i]);
}

void UDIKitComponent::SaveHotBar() const
{
	if (!GConfig) return;
	TArray<FString> S;
	for (const FName& N : HotBar) S.Add(N.IsNone() ? FString() : N.ToString());
	GConfig->SetArray(HotBarSection, TEXT("Keys"), S, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UDIKitComponent::LookAlong()
{
	AimItem = nullptr;
	AimDist = Reach;
	APlayerController* PC = LocalPC();
	if (!PC) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIKitAim), false);
	Q.AddIgnoredActor(GetOwner());
	if (Carried) Q.AddIgnoredActor(Carried);
	FHitResult Hit;
	// (Through a truck's body box to a thing riding on her floor: Gear/DILoadSpace.)
	if (FDILoadSpace::LookThrough(GetWorld(), Eye, Eye + Rot.Vector() * Reach, ECC_Visibility, Q, Hit))
		if (ADIKitItem* I = Cast<ADIKitItem>(Hit.GetActor()))
			if (!I->Holder())
			{
				AimItem = I;
				AimDist = Hit.Distance;
			}
}

// A tool that comes with a shed upgrade (items.json "needs": the impact wrench): to hand once it is bought.
static bool ToolBought(const UObject* Ctx, FName Kind, FString* Why = nullptr)
{
	const DeadIronKit::ItemKind* K = DIKit::Kind(Kind);
	if (!K || K->Needs.empty()) return true;
	const UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(Ctx);
	if (Up && Up->Owns(UTF8_TO_TCHAR(K->Needs.c_str()))) return true;
	if (Why) *Why = FString::Printf(TEXT("No %s yet: buy it on the noticeboard's Upgrades page"), *DIKit::Name(Kind).ToLower());
	return false;
}

void UDIKitComponent::UseKey(int32 Key)
{
	if (Key == 0)
	{
		ServerEmptyHands();
		return;
	}
	const FName Want = HotBar.IsValidIndex(Key) ? HotBar[Key] : NAME_None;
	if (Want.IsNone())
	{
		Say(FString::Printf(TEXT("Nothing on key %s: put something there from your backpack (%s)"), *KeyLabel(Key), *FDIPrompts::Key(EDIKey::Backpack)));
		return;
	}
	// The torch: into the left hand or away, whatever the right hand holds (busy or not).
	if (Want == TorchKind)
	{
		ServerSetTorch(!bLeftTorch);
		return;
	}
	if (!BusyBy.IsNone())
	{
		// (The workshop's part held up to work on: the sandblaster and the guns come out with it.)
		if (BusyTools.Contains(Want))
		{
			ServerSetTool(Tool == Want ? NAME_None : Want);
			return;
		}
		Say(TEXT("Your hands are full: 1 lets go"));
		return;
	}
	if (DIKit::IsTool(Want))
	{
		FString Why;
		if (Tool != Want && !ToolBought(this, Want, &Why))
		{
			Say(Why);
			return;
		}
		ServerSetTool(Tool == Want ? NAME_None : Want);
		return;
	}
	// A packed thing: take the first of its kind out; again, and it goes back in.
	if (Carried && Carried->Kind() == Want)
	{
		ServerPackCarried();
		return;
	}
	for (int32 i = 0; i < Packed.Num(); i++)
		if (Packed[i].Kind == Want)
		{
			ServerUnpack(i);
			return;
		}
	Say(FString::Printf(TEXT("No %s in your pack"), *DIKit::Name(Want).ToLower()));
}

void UDIKitComponent::OpenPanel(bool bOpen)
{
	APlayerController* PC = LocalPC();
	if (bOpen == bPanel || !PC) return;
	bPanel = bOpen;
	HoverTile = -1;
	PC->bShowMouseCursor = bOpen;
	if (bOpen)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->SetIgnoreLookInput(true);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->ResetIgnoreLookInput();
	}
}

void UDIKitComponent::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	if (!PC) return;
	Prompt.Reset();
	// (A menu is up.)
	if (PC->bShowMouseCursor && !bPanel) return;
	if (bPanel)
	{
		if (DI_PRESSED(Backpack) || Pressed(EKeys::Escape) || (FDIInputDevice::IsPad() && FDIKeys::PadJust(PC, EDIKey::Pack)))
		{
			OpenPanel(false);
			return;
		}
		if (FDIInputDevice::IsPad())
		{
			// A controller: the D-pad's left and right (the tool setting's buttons) step through the tiles.
			if (Tiles.Num() == 0) HoverTile = -1;
			else
			{
				const int32 Step = FDIKeys::PadJust(PC, EDIKey::AdjustUp) ? 1 : FDIKeys::PadJust(PC, EDIKey::AdjustDown) ? -1 : 0;
				HoverTile = Tiles.IsValidIndex(HoverTile) ? (HoverTile + Step + Tiles.Num()) % Tiles.Num() : 0;
			}
		}
		else
		{
			float Mx = 0, My = 0;
			HoverTile = -1;
			if (PC->GetMousePosition(Mx, My))
				for (int32 i = 0; i < Tiles.Num(); i++)
					if (Tiles[i].Box.IsInside(FVector2D(Mx, My))) HoverTile = i;
		}
		if (Tiles.IsValidIndex(HoverTile))
		{
			const FTile& T = Tiles[HoverTile];
			for (int32 k = 1; k < 10; k++)
				if (FDIKeys::Any((EDIKey)((int32)EDIKey::Hot1 + k), [this](const FKey& InKey) { return Pressed(InKey); }))
				{
					for (FName& N : HotBar)
						if (N == T.Kind) N = NAME_None;
					HotBar[k] = T.Kind;
					SaveHotBar();
				}
			if (DI_PRESSED(Work))
			{
				if (T.Pack >= 0) ServerUnpack(T.Pack);
				else ServerSetTool(T.Kind);
				OpenPanel(false);
			}
		}
		return;
	}
	if (DI_PRESSED(Backpack))
	{
		OpenPanel(true);
		return;
	}
	for (int32 k = 0; k < 10; k++)
		if (FDIKeys::Any((EDIKey)((int32)EDIKey::Hot1 + k), [this](const FKey& InKey) { return Pressed(InKey); })) UseKey(k);
	// A controller's RB / LB tap: the next / last thing on the hot bar (empty hands counted), as Dead Iron's.
	{
		const int32 Dir = FDIKeys::PadJust(PC, EDIKey::HotNext) ? 1 : FDIKeys::PadJust(PC, EDIKey::HotPrev) ? -1 : 0;
		if (Dir != 0 && HotBar.Num() > 0)
		{
			int32 At = 0;
			for (int32 k = 1; k < HotBar.Num(); k++)
				if (!Tool.IsNone() && HotBar[k] == Tool) At = k;
			for (int32 Tries = 1; Tries <= HotBar.Num(); Tries++)
			{
				const int32 k = ((At + Dir * Tries) % HotBar.Num() + HotBar.Num()) % HotBar.Num();
				if (k == 0 || !HotBar[k].IsNone())
				{
					UseKey(k);
					break;
				}
			}
		}
	}
	// (Putting down what's carried, left mouse or G at the square, is Gear/DICarryHands': the one rule.)
	if (DI_PRESSED(Pack) && Carried) ServerPackCarried();
	LookAlong();
	if (ADIKitItem* I = AimItem.Get())
	{
		ClaimAim(AimDist, TEXT("kit"));
		if (HandsEmpty())
		{
			Prompt = FString::Printf(TEXT("Left mouse: pick up the %s (%.0f kg)"), *I->Label().ToLower(), I->Mass());
			// (Not when a place on a truck nearer than it has the look: Fix/UDIFixHands ticks first.)
			if (DI_PRESSED(Work) && ClaimedBy() == TEXT("kit"))
			{
				TakeWorkPress(TEXT("kit"));
				ServerTake(I);
			}
		}
		else Prompt = FString::Printf(TEXT("The %s: 1 empties your hands"), *I->Label().ToLower());
	}
	else if (Carried && Carried->Info() && ClaimedBy() != TEXT("fix") && !Carried->OwnsCarryPrompt())
		Prompt = FString::Printf(TEXT("Carrying the %s (%.0f kg)   %s: put it down at the square   Wheel: further / nearer%s"), *Carried->Label().ToLower(), Carried->Mass(),
			*FDIPrompts::Key(EDIKey::Work),
			DIKit::Table().PackRefusal(*Carried->Info(), Carried->Amount(), PackKg()) == DeadIronKit::ERefusal::None ? TEXT("   Q: in your pack") : TEXT(""));
	// By a truck with empty hands: how to get in (0.2.0's players never found the key). A hint for where the
	// player stands, so only with nothing in hand (UI/DIPrompts Place; the person, 1 Dec 2026: "they should
	// only show the buttons for the tool in hand"), and the far one only while looking at her.
	if (HandsEmpty() && Pawn())
	{
		const FVector At = Pawn()->GetActorLocation();
		const ADITruck* Near = nullptr;
		double Best = FMath::Square(1200.0);
		for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		{
			if (It->IsTrailer()) continue;
			const double D = FVector::DistSquared(It->GetActorLocation(), At);
			if (D < Best)
			{
				Best = D;
				Near = *It;
			}
		}
		if (Near && Near->NearDoor(At)) FDIPrompts::Place(FString::Printf(TEXT("%s: get in the driving seat"), *FDIPrompts::Key(EDIKey::Board)));
		else if (Near && FDILookDescriber::LastSeen() == Near)
			FDIPrompts::Place(FString::Printf(TEXT("The driver's door is on its left, beside the cab: stand there and press %s"), *FDIPrompts::Key(EDIKey::Board)));
	}
}

// ---- drawing ----

void UDIKitComponent::OnRep_Hands() { ShowHands(); }

void UDIKitComponent::HideInHand(bool bHide)
{
	if (Shown && Shown->bHiddenInGame != bHide) Shown->SetHiddenInGame(bHide);
	bLeftHidden = bHide;
	if (LeftShown && LeftShown->bHiddenInGame != bHide) LeftShown->SetHiddenInGame(bHide);
}

void UDIKitComponent::OnRep_Left() { ShowLeft(); }

void UDIKitComponent::ShowLeft()
{
	if (!LeftShown) return;
	if (!bLeftTorch)
	{
		LeftShown->SetVisibility(false);
		return;
	}
	// Its right-hand place (Sim/Avatar/ToolGrip ToolView) mirrored to the left: across the view's (or the body's)
	// up-ahead plane. (A torch is round about its own length: the mirror of its grip is the same grip.)
	USceneComponent* Parent = GetOwner()->GetRootComponent();
	UCameraComponent* Cam = nullptr;
	if (const APawn* P = Pawn(); P && P->IsLocallyControlled()) Cam = GetOwner()->FindComponentByClass<UCameraComponent>();
	const FTransform R = ADIKitItem::ViewOf(TorchKind, Cam != nullptr);
	const FRotator Rot = R.Rotator();
	const FTransform L(FRotator(Rot.Pitch, -Rot.Yaw, -Rot.Roll), FVector(R.GetLocation().X, -R.GetLocation().Y, R.GetLocation().Z));
	LeftShown->AttachToComponent(Cam ? (USceneComponent*)Cam : Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (UStaticMesh* Model = ADIKitItem::ModelOf(TorchKind))
	{
		LeftShown->SetStaticMesh(Model);
		LeftShown->SetRelativeTransform(ADIKitItem::GripAt(Model, L));
	}
	else
	{
		FString MeshPath;
		FVector Size;
		FLinearColor Colour;
		ADIKitItem::ShapeOf(TorchKind, MeshPath, Size, Colour);
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *MeshPath)) LeftShown->SetStaticMesh(M);
		LeftShown->SetRelativeTransform(FTransform(FRotator(-80.f, 0.f, 0.f), L.GetLocation(), Size / 100.f));
	}
	LeftShown->SetHiddenInGame(bLeftHidden);
	LeftShown->SetVisibility(true);
}

FTransform UDIKitComponent::ViewPlace(FName K) const
{
	FTransform T = ADIKitItem::ViewOf(K, true);
	T.SetRotation((ViewTurn * T.GetRotation()).GetNormalized());
	T.AddToTranslation(ViewNudge);
	return T;
}

void UDIKitComponent::SetViewPose(const FQuat& Turn, const FVector& Nudge)
{
	if (Turn.Equals(ViewTurn, 1e-4) && Nudge.Equals(ViewNudge, 0.01)) return;
	ViewTurn = Turn;
	ViewNudge = Nudge;
	// (Only the real model, seen from your own eyes: on the camera.)
	if (!Shown || ShownKind.IsNone() || !Cast<UCameraComponent>(Shown->GetAttachParent())) return;
	if (UStaticMesh* Model = ADIKitItem::ModelOf(ShownKind)) Shown->SetRelativeTransform(ADIKitItem::GripAt(Model, ViewPlace(ShownKind)));
}

void UDIKitComponent::SetShownAs(FName Look)
{
	if (ShownAsKind == Look && ShownAsFor == Tool) return;
	ShownAsKind = Look;
	ShownAsFor = Tool;
	ShowHands();
}

void UDIKitComponent::ShowHands()
{
	if (!Shown) return;
	// (The tool drawn as another while it does that one's job: the filler's sander.)
	// (Only for the tool it was asked for: switched to another, that one is drawn.)
	const FName K = !Tool.IsNone() && !ShownAsKind.IsNone() && ShownAsFor == Tool ? ShownAsKind : Tool;
	if (K == ShownKind) return;
	ShownKind = K;
	if (K.IsNone())
	{
		Shown->SetVisibility(false);
		return;
	}
	// Its owner sees it low and to the right of the view; the others at the player's right hip.
	USceneComponent* Parent = GetOwner()->GetRootComponent();
	UCameraComponent* Cam = nullptr;
	if (const APawn* P = Pawn(); P && P->IsLocallyControlled()) Cam = GetOwner()->FindComponentByClass<UCameraComponent>();
	if (UStaticMesh* Model = ADIKitItem::ModelOf(K))
	{
		// The real tool (Tools/tools): its Grip socket in the hand, at its real size.
		Shown->SetStaticMesh(Model);
		Shown->EmptyOverrideMaterials();
		Shown->AttachToComponent(Cam ? (USceneComponent*)Cam : Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Shown->SetRelativeTransform(ADIKitItem::GripAt(Model, Cam ? ViewPlace(K) : ADIKitItem::ViewOf(K, false)));
		Shown->SetVisibility(true);
		return;
	}
	FString MeshPath;
	FVector Size;
	FLinearColor Colour;
	ADIKitItem::ShapeOf(K, MeshPath, Size, Colour);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *MeshPath)) Shown->SetStaticMesh(M);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		UMaterialInstanceDynamic* MI = UMaterialInstanceDynamic::Create(Base, Shown);
		MI->SetVectorParameterValue(TEXT("Color"), Colour);
		Shown->SetMaterial(0, MI);
	}
	FVector At(30.f, 40.f, 0.f);
	if (Cam)
	{
		Parent = Cam;
		At = FVector(45.f, 20.f, -22.f);
	}
	Shown->AttachToComponent(Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Shown->SetRelativeLocation(At);
	Shown->SetRelativeRotation(FRotator(-10.f, 0.f, 10.f));
	Shown->SetWorldScale3D(Size / 100.f);
	Shown->SetVisibility(true);
}

void UDIKitComponent::SetPrompt(const FString& S)
{
	if (LocalPC()) FDIPrompts::Add(S);
}

void UDIKitComponent::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Pawn();
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC()) return;
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	if (!Font || !Small) return;
	// The hot bar along the bottom: ten keys, what's on each, the one in hand bright.
	const float Cell = 96.f, Gap = 6.f;
	const float X0 = (Canvas->ClipX - (Cell + Gap) * 10.f) * 0.5f, Y0 = Canvas->ClipY - 58.f;
	const FName Holding = Carried ? Carried->Kind() : Tool;
	// With a pad the bar is stepped along by its shoulder buttons (RB / LB tapped), so they are shown at
	// its ends in place of the number keys (UI/DIPrompts draws them for the pad in use).
	const bool bPad = FDIInputDevice::IsPad();
	if (bPad)
	{
		const float S = FMath::Max(1.f, FDIPrompts::ScaleFor(Canvas->ClipY) * 0.8f);
		const FString Prev = FDIPrompts::Key(EDIKey::HotPrev), Next = FDIPrompts::Key(EDIKey::HotNext);
		const float Pw = FDIPrompts::DrawLine(Canvas, Small, Prev, 0.f, 0.f, FLinearColor::White, S, false);
		FDIPrompts::DrawLine(Canvas, Small, Prev, X0 - Pw - 8.f, Y0 + 8.f, FLinearColor::White, S);
		FDIPrompts::DrawLine(Canvas, Small, Next, X0 + (Cell + Gap) * 10.f + 2.f, Y0 + 8.f, FLinearColor::White, S);
	}
	for (int32 i = 0; i < 10; i++)
	{
		const float X = X0 + i * (Cell + Gap);
		const FName K = HotBar.IsValidIndex(i) ? HotBar[i] : NAME_None;
		const bool bOn = i == 0 ? HandsEmpty() : (!K.IsNone() && (K == Holding || (K == TorchKind && bLeftTorch)));
		FCanvasTileItem Back(FVector2D(X, Y0), FVector2D(Cell, 44.f), bOn ? FLinearColor(0.9f, 0.7f, 0.3f, 0.55f) : FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Back.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Back);
		FString Name = i == 0 ? TEXT("Hands") : K.IsNone() ? TEXT("") : DIKit::Name(K);
		if (Name.Len() > 13) Name = Name.Left(12) + TEXT(".");
		int32 Count = 0;
		if (!K.IsNone() && !DIKit::IsTool(K))
			for (const FDIPacked& Pk : Packed) Count += Pk.Kind == K ? 1 : 0;
		if (!bPad) Shadowed(Canvas, Small, KeyLabel(i), X + 4.f, Y0 + 2.f, FColor(200, 200, 200));
		Shadowed(Canvas, Small, Name, X + 4.f, Y0 + 22.f, bOn ? FColor(255, 230, 160) : FColor(220, 220, 220));
		if (Count > 1) Shadowed(Canvas, Small, FString::Printf(TEXT("x%d"), Count), X + Cell - 22.f, Y0 + 2.f, FColor(220, 220, 220));
	}
	FDIPrompts::DrawLine(Canvas, Small, FString::Printf(TEXT("Pack %.1f / %.0f kg   %s: backpack"), PackKg(), DIKit::Table().PackKg(), *FDIPrompts::Key(EDIKey::Backpack)),
		X0, Y0 - 20.f, FLinearColor(FColor(215, 215, 215)), 1.f);
	// What you're at, and what was said back: in the band just above the hot bar (UI/DIPrompts.h).
	if (!Prompt.IsEmpty()) FDIPrompts::Add(Prompt);
	if (!Said.IsEmpty() && GetWorld() && GetWorld()->GetTimeSeconds() < SaidUntil) FDIPrompts::Said(Said);
	if (bPanel) DrawPanel(Canvas);
}

void UDIKitComponent::DrawPanel(UCanvas* Canvas)
{
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	Tiles.Reset();
	const float W = FMath::Min(900.f, Canvas->ClipX - 40.f), H = FMath::Min(520.f, Canvas->ClipY - 140.f);
	const float X0 = (Canvas->ClipX - W) * 0.5f, Y0 = (Canvas->ClipY - H) * 0.5f - 30.f;
	FCanvasTileItem Back(FVector2D(X0, Y0), FVector2D(W, H), FLinearColor(0.02f, 0.02f, 0.02f, 0.82f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	Shadowed(Canvas, Font, TEXT("Backpack"), X0 + 16.f, Y0 + 10.f, FColor(255, 230, 160));
	const FString PanelHint = FDIInputDevice::IsPad()
		? FString::Printf(TEXT("%s / %s: pick   %s: take in hand   %s: shut"), *FDIPrompts::Key(EDIKey::AdjustDown), *FDIPrompts::Key(EDIKey::AdjustUp),
			  *FDIPrompts::Key(EDIKey::Work), *FDIPrompts::Key(EDIKey::Pack))
		: FString::Printf(TEXT("%s: take in hand.  Point and press 2-9 or 0 to put it on that key.  %s: shut"), *FDIPrompts::Key(EDIKey::Work),
			  *FDIPrompts::Key(EDIKey::Backpack));
	Shadowed(Canvas, Small, FDIPrompts::Resolve(PanelHint), X0 + 140.f, Y0 + 16.f, FColor(200, 200, 200));
	const float Cell = 130.f, CellH = 56.f, Gap = 8.f;
	const int32 Per = FMath::Max(1, int32((W - 32.f + Gap) / (Cell + Gap)));
	auto Row = [&](const FString& Head, float& Y, const TArray<FTile>& Add) {
		Shadowed(Canvas, Small, Head, X0 + 16.f, Y, FColor(170, 200, 140));
		Y += 20.f;
		for (int32 i = 0; i < Add.Num(); i++)
		{
			FTile T = Add[i];
			const float X = X0 + 16.f + (i % Per) * (Cell + Gap), Ty = Y + (i / Per) * (CellH + Gap);
			T.Box = FBox2D(FVector2D(X, Ty), FVector2D(X + Cell, Ty + CellH));
			const int32 Me = Tiles.Add(T);
			const bool bHover = Me == HoverTile;
			FCanvasTileItem Tile(FVector2D(X, Ty), FVector2D(Cell, CellH), bHover ? FLinearColor(0.9f, 0.7f, 0.3f, 0.6f) : FLinearColor(0.2f, 0.2f, 0.2f, 0.7f));
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
			Shadowed(Canvas, Small, DIKit::Name(T.Kind), X + 6.f, Ty + 6.f, FColor::White);
			FString Sub;
			const int32 Key = HotBar.IndexOfByKey(T.Kind);
			if (Key > 0) Sub = FString::Printf(TEXT("key %s"), *KeyLabel(Key));
			if (T.Pack >= 0)
			{
				const FDIPacked& Pk = Packed[T.Pack];
				const DeadIronKit::ItemKind* K = DIKit::Kind(Pk.Kind);
				if (K && K->Capacity > 0) Sub += FString::Printf(TEXT("  %.0f l"), Pk.Amount);
			}
			if (T.Kind == Tool) Sub += TEXT("  in hand");
			Shadowed(Canvas, Small, Sub, X + 6.f, Ty + 30.f, FColor(190, 190, 190));
		}
		Y += FMath::DivideAndRoundUp(Add.Num(), Per) * (CellH + Gap) + 10.f;
	};
	float Y = Y0 + 46.f;
	TArray<FTile> ToolTiles, PackTiles;
	for (const DeadIronKit::ItemKind& K : DIKit::Table().All())
		if (K.bBackpack && ToolBought(this, DIKit::ToName(K.Id))) ToolTiles.Add({DIKit::ToName(K.Id), -1, FBox2D()});
	for (int32 i = 0; i < Packed.Num(); i++) PackTiles.Add({Packed[i].Kind, i, FBox2D()});
	Row(TEXT("Tools"), Y, ToolTiles);
	Row(FString::Printf(TEXT("Pack  %.1f / %.0f kg"), PackKg(), DIKit::Table().PackKg()), Y, PackTiles);
	if (Carried)
		Shadowed(Canvas, Small, FDIPrompts::Resolve(FString::Printf(TEXT("In your hands: %s   (%s puts it down, %s packs it)"), *Carried->Label(),
			*FDIPrompts::Key(EDIKey::Work), *FDIPrompts::Key(EDIKey::Pack))), X0 + 16.f, Y, FColor(220, 220, 220));
}

// ---- host ----

bool UDIKitComponent::HostNearTo(const FVector& At) const
{
	const AActor* O = GetOwner();
	return O && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear);
}

void UDIKitComponent::SetHandsBusy(FName By, const TArray<FName>& Tools)
{
	if (GetOwnerRole() != ROLE_Authority || By.IsNone()) return;
	if (Carried) HostDropCarried();
	Tool = NAME_None;
	BusyBy = By;
	BusyTools = Tools;
	OnRep_Hands();
}

void UDIKitComponent::ClearHandsBusy(FName By)
{
	if (GetOwnerRole() != ROLE_Authority || BusyBy != By) return;
	BusyBy = NAME_None;
	BusyTools.Reset();
}

void UDIKitComponent::HostSetTool(FName Kind)
{
	if (GetOwnerRole() != ROLE_Authority) return;
	if (Kind == TorchKind)
	{
		HostSetTorch(true);
		return;
	}
	// (Busy with another area's thing: only the tools it lets come out with it, or putting one away.)
	if (!BusyBy.IsNone() && !Kind.IsNone() && !BusyTools.Contains(Kind)) return;
	if (!Kind.IsNone() && !DIKit::IsTool(Kind)) return;
	if (!Kind.IsNone() && !ToolBought(this, Kind)) return;
	if (!Kind.IsNone() && Carried && !HostPackCarried())
	{
		// (Too big for the pack: it is put down at your feet.)
		HostDropCarried();
	}
	Tool = Kind;
	OnRep_Hands();
}

void UDIKitComponent::HostSetTorch(bool bIn)
{
	if (GetOwnerRole() != ROLE_Authority || bLeftTorch == bIn) return;
	bLeftTorch = bIn;
	OnRep_Left();
}

void UDIKitComponent::ServerSetTorch_Implementation(bool bIn) { HostSetTorch(bIn); }

bool UDIKitComponent::HostTake(ADIKitItem* Item)
{
	if (GetOwnerRole() != ROLE_Authority || !Item || !BusyBy.IsNone()) return false;
	if (Item->Holder() && Item->Holder() != Pawn()) return false;
	if (Carried == Item) return true;
	if (Carried && !HostPackCarried()) HostDropCarried();
	Tool = NAME_None;
	Item->HostHold(Pawn());
	Carried = Item;
	OnRep_Hands();
	return true;
}

ADIKitItem* UDIKitComponent::HostDropCarried()
{
	if (GetOwnerRole() != ROLE_Authority || !Carried) return nullptr;
	ADIKitItem* I = Carried;
	Carried = nullptr;
	// Put down at your feet, in front of you.
	const AActor* O = GetOwner();
	const FRotator Yaw(0.f, O->GetActorRotation().Yaw, 0.f);
	FVector At = O->GetActorLocation() + Yaw.Vector() * 60.f;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIKitDrop), false);
	Q.AddIgnoredActor(O);
	Q.AddIgnoredActor(I);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 50), At - FVector(0, 0, 300), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 25);
	I->HostLay(FTransform(Yaw, At));
	OnRep_Hands();
	return I;
}

ADIKitItem* UDIKitComponent::HostLayCarried(const FTransform& At)
{
	if (GetOwnerRole() != ROLE_Authority || !Carried) return nullptr;
	ADIKitItem* I = Carried;
	Carried = nullptr;
	I->HostLay(At);
	OnRep_Hands();
	return I;
}

void UDIKitComponent::HostReleaseCarried()
{
	if (GetOwnerRole() != ROLE_Authority) return;
	Carried = nullptr;
	OnRep_Hands();
}

bool UDIKitComponent::HasPackedOrCarried(FName Kind) const
{
	if (Kind.IsNone()) return false;
	if (Carried && Carried->Kind() == Kind) return true;
	for (const FDIPacked& P : Packed)
		if (P.Kind == Kind) return true;
	return false;
}

bool UDIKitComponent::HostUsePacked(FName Kind)
{
	if (GetOwnerRole() != ROLE_Authority || Kind.IsNone()) return false;
	for (int32 i = 0; i < Packed.Num(); i++)
		if (Packed[i].Kind == Kind)
		{
			Packed.RemoveAt(i);
			return true;
		}
	if (Carried && Carried->Kind() == Kind)
	{
		ADIKitItem* Used = Carried;
		HostReleaseCarried();
		Used->Destroy();
		return true;
	}
	return false;
}

bool UDIKitComponent::HostAddPacked(FName Kind, FString* Why)
{
	if (GetOwnerRole() != ROLE_Authority || Kind.IsNone()) return false;
	const DeadIronKit::ItemKind* K = DIKit::Table().Find(TCHAR_TO_UTF8(*Kind.ToString()));
	if (!K) return false;
	if (DIKit::Table().PackRefusal(*K, 0.0, PackKg()) != DeadIronKit::ERefusal::None)
	{
		if (Why) *Why = TEXT("Your pack is full");
		return false;
	}
	FDIPacked P;
	P.Kind = Kind;
	P.Amount = 0.f;
	Packed.Add(P);
	return true;
}

bool UDIKitComponent::HostPackCarried(FString* Why)
{
	if (GetOwnerRole() != ROLE_Authority || !Carried) return false;
	const DeadIronKit::ItemKind* K = Carried->Info();
	if (!K) return false;
	const DeadIronKit::ERefusal R = DIKit::Table().PackRefusal(*K, Carried->Amount(), PackKg());
	if (R != DeadIronKit::ERefusal::None)
	{
		if (Why) *Why = UTF8_TO_TCHAR(DeadIronKit::RefusalWords(R));
		return false;
	}
	Packed.Add({Carried->Kind(), Carried->Amount()});
	ADIKitItem* I = Carried;
	Carried = nullptr;
	I->Destroy();
	OnRep_Hands();
	return true;
}

bool UDIKitComponent::HostUnpack(int32 Index)
{
	if (GetOwnerRole() != ROLE_Authority || !Packed.IsValidIndex(Index) || !BusyBy.IsNone()) return false;
	const FDIPacked P = Packed[Index];
	Packed.RemoveAt(Index);
	if (Carried && !HostPackCarried()) HostDropCarried();
	Tool = NAME_None;
	ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), P.Kind, GetOwner()->GetActorTransform(), P.Amount);
	if (!I) return false;
	I->HostHold(Pawn());
	Carried = I;
	OnRep_Hands();
	return true;
}

void UDIKitComponent::ServerSetTool_Implementation(FName Kind) { HostSetTool(Kind); }

void UDIKitComponent::ServerTake_Implementation(ADIKitItem* Item)
{
	if (!Item || !HostNearTo(Item->GetActorLocation())) return;
	if (!HostTake(Item)) ClientSay(TEXT("Your hands are full"));
}

void UDIKitComponent::ServerDrop_Implementation() { HostDropCarried(); }

void UDIKitComponent::ServerUnpack_Implementation(int32 Index) { HostUnpack(Index); }

void UDIKitComponent::ServerPackCarried_Implementation()
{
	FString Why;
	if (!HostPackCarried(&Why) && !Why.IsEmpty()) ClientSay(Why);
}

void UDIKitComponent::ServerEmptyHands_Implementation()
{
	if (!BusyBy.IsNone())
	{
		// (A tool out with the thing in hand, the workshop's part held up to work on: the tool goes away
		// first, and the thing is carried again; key 1 again lets go of it.)
		if (!Tool.IsNone())
		{
			Tool = NAME_None;
			OnRep_Hands();
			return;
		}
		BusyLetGo.Broadcast(BusyBy);
		return;
	}
	// (Nothing in the right hand: key 1 puts the torch away.)
	if (!Carried && Tool.IsNone() && bLeftTorch)
	{
		HostSetTorch(false);
		return;
	}
	if (Carried) HostDropCarried();
	Tool = NAME_None;
	OnRep_Hands();
}
