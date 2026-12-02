#include "Workshop/DIPlugTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIPlugTestDetail
{
const TCHAR* PlugTag = TEXT("plugs");
constexpr double PlugMostSeconds = 150.0;

int32 SwapCount(const DeadIronWorkshop::Register* R, const char* Swap)
{
	int32 N = 0;
	if (R)
		for (const DeadIronWorkshop::Place& P : R->Places) N += P.Swap == Swap ? 1 : 0;
	return N;
}
} // namespace DIPlugTestDetail
using namespace DIPlugTestDetail;

ADIPlugTest::ADIPlugTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIPlugTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIPlugTest"))) return;
	for (TActorIterator<ADIPlugTest> It(World); It; ++It) return;
	World->SpawnActor<ADIPlugTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] plug check started"));
}

ADICharacter* ADIPlugTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADIPlugTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

UDITeardownComponent* ADIPlugTest::TeardownOf(ADITruck* T) { return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr; }

void ADIPlugTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), PlugTag, *S); }

void ADIPlugTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), PlugTag, *S, *Why);
	Quit();
}

void ADIPlugTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), PlugTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIPlugTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIPlugTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIPlugTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

bool ADIPlugTest::LookAtPlace(ADITruck* T, FName Place, FString& Why)
{
	ADICharacter* P = Player();
	UDITeardownComponent* Td = TeardownOf(T);
	if (!P || !Td)
	{
		Why = TEXT("no player or no truck");
		return false;
	}
	const FVector At = Td->PlaceTransform(Place).GetLocation();
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector Right = T->GetActorRightVector(), Fwd = T->GetActorForwardVector();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPlugTestStand), false, P);
	Q.AddIgnoredActor(T);
	// Beside her engine bay, either side, or in front of her nose; as near as there is room.
	for (const FVector Dir : {-Right, Right, Fwd})
		for (const float Dist : {110.f, 150.f, 190.f})
		{
			const FVector Ahead = At + Dir * Dist;
			const FVector Top(Ahead.X, Ahead.Y, At.Z + 150.f);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 500), ECC_Visibility, Q)) continue;
			const FVector Stand(Ahead.X, Ahead.Y, Hit.ImpactPoint.Z + HalfH + 2.f);
			FCollisionQueryParams Q2(SCENE_QUERY_STAT(DIPlugTestRoom), false, P);
			if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q2)) continue;
			const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
			const FRotator Look = (At - Eye).Rotation();
			P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			if (AController* C = P->GetController()) C->SetControlRotation(Look);
			return true;
		}
	Why = TEXT("no room to stand by her engine");
	return false;
}

void ADIPlugTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (GetWorld()->GetTimeSeconds() > PlugMostSeconds)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), PlugMostSeconds, Step));
	ADICharacter* P = Player();
	UDIWorkshopHands* H = Hands();
	if (!P || !H) return;
	ADITruck* S = Scout.Get();
	UDITeardownComponent* Td = TeardownOf(S);
	DeadIronSim::TruckState* Sim = S ? S->SimState() : nullptr;
	const FName Hole(TEXT("plug1"));

	switch (Step)
	{
	case 0:   // a Scout and a Ranger to the bay
	{
		if (StepAge < 2.0) return;
		FString Why;
		Scout = UDIShedSubsystem::HostOrder(this, TEXT("scout"), P, &Why);
		if (!Scout.IsValid()) return Fail(TEXT("models"), TEXT("no Scout: ") + Why);
		Ranger = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), nullptr, &Why);
		if (!Ranger.IsValid()) return Fail(TEXT("models"), TEXT("no Ranger: ") + Why);
		Next();
		return;
	}
	case 1:   // models: her plugs as parts, drawn
	{
		if (StepAge < 4.0) return;   // (they settle on their wheels)
		UDITeardownComponent* Rd = TeardownOf(Ranger.Get());
		if (!Td || !Td->Reg() || !Rd || !Rd->Reg()) return Fail(TEXT("models"), TEXT("their teardown isn't ready"));
		if (SwapCount(Td->Reg(), "plug") != 4 || SwapCount(Rd->Reg(), "glow") != 6)
			return Fail(TEXT("models"), FString::Printf(TEXT("%d spark plugs on the Scout (want 4), %d glow plugs on the Ranger (want 6)"), SwapCount(Td->Reg(), "plug"), SwapCount(Rd->Reg(), "glow")));
		for (const TCHAR* Id : {TEXT("plug0"), TEXT("plug1"), TEXT("plug2"), TEXT("plug3"), TEXT("carburettor")})
		{
			const UStaticMeshComponent* M = Td->MeshOf(Id);
			if (!M || !M->GetStaticMesh()) return Fail(TEXT("models"), FString::Printf(TEXT("the Scout's %s isn't drawn (Tools/vehicles/ue_import_vehicles.py scout)"), Id));
		}
		const UStaticMeshComponent* G = Rd->MeshOf(TEXT("glow0"));
		if (!G || !G->GetStaticMesh()) return Fail(TEXT("models"), TEXT("the Ranger's glow0 isn't drawn (Tools/vehicles/ue_import_vehicles.py)"));
		Pass(TEXT("models"));
		// Her bonnet open (a click on it is the carry check's), and a fouled plug in hole 1.
		if (Td->Reg()->Find("lid")) Td->HostSetOpen(TEXT("lid"), true);
		if (Sim) Sim->SetFault("plug1", "fouled", 1);
		Next();
		return;
	}
	case 2:   // screwout: the torque wrench at plug 1
	{
		if (!Td || !Sim) return Fail(TEXT("screwout"), TEXT("the Scout is gone"));
		// Her plug lead comes off the plug first (stage D3 drew the leads: each sits on its plug, so the plug
		// is in its way until it's pulled off, as on a real engine).
		if (!Lead.IsValid() && !Td->IsGone(TEXT("lead1")))
		{
			ADILoosePart* L = nullptr;
			const FString LeadWhy = Td->HostTakeOff(TEXT("lead1"), false, L);
			if (!LeadWhy.IsEmpty() || !L) return Fail(TEXT("screwout"), TEXT("plug 1's lead wouldn't come off: ") + LeadWhy);
			Lead = L;
		}
		const FString Why = Td->HostTurnBolt(Hole, 0, true, DeadIronWorkshop::ETool::Spanner);
		if (!Why.IsEmpty()) return Fail(TEXT("screwout"), Why);
		if (!Sim->IsLoosened("plug1")) return Fail(TEXT("screwout"), TEXT("screwed out, but the sim doesn't know (TruckState.Loosened)"));
		Pass(TEXT("screwout"));
		Next();
		return;
	}
	case 3:   // takeoff: a loose part with its fault
	{
		ADILoosePart* L = nullptr;
		const FString Why = Td ? Td->HostTakeOff(Hole, false, L) : FString(TEXT("she's gone"));
		if (!Why.IsEmpty() || !L) return Fail(TEXT("takeoff"), Why.IsEmpty() ? FString(TEXT("nothing came off")) : Why);
		if (L->FaultOf(TEXT("fouled")) < 0.5f) return Fail(TEXT("takeoff"), TEXT("the plug didn't carry its fault off her"));
		if (!L->Label().Contains(TEXT("fouled"))) return Fail(TEXT("takeoff"), FString::Printf(TEXT("its name doesn't say so (\"%s\")"), *L->Label()));
		if (!Sim || Sim->FaultIn("plug1", "fouled") > 0 || !Sim->IsGone("plug1")) return Fail(TEXT("takeoff"), TEXT("her hole still has the fault, or isn't empty"));
		Pass(FString::Printf(TEXT("takeoff (%s)"), *L->Label()));
		L->HostDrop();
		Next();
		return;
	}
	case 4:   // fitnew: a new plug in hand, one click at her engine
	{
		if (StepAge < 1.0) return;
		if (StepAge < 1.5)
		{
			UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Scout"), TEXT("plug3"));
			if (!Mesh) return Fail(TEXT("fitnew"), TEXT("no Scout plug3 mesh (Tools/vehicles/ue_import_vehicles.py scout)"));
			FString Why;
			if (!LookAtPlace(S, Hole, Why)) return Fail(TEXT("fitnew"), Why);
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(P->GetActorLocation() + FVector(0, 0, 50)), SP);
			if (!L) return Fail(TEXT("fitnew"), TEXT("couldn't make a new plug"));
			// (A new one, as the parts book delivers: plug3's model, no record.)
			L->HostInit(TEXT("scout"), TEXT("plug3"), Mesh, 0.06f, DIWorkshopLook::Starting(TEXT("plug3"), 0.f));
			Part = L;
			H->ServerPickUp_Implementation(L);
			if (H->Carrying() != L) return Fail(TEXT("fitnew"), TEXT("the new plug didn't go into their hands"));
			StepAge = 1.5;
			return;
		}
		if (StepAge < 2.2) return;
		if (StepAge < 2.3)
		{
			Tap(EDIKey::Work);
			StepAge = 2.3;
			return;
		}
		if (StepAge < 3.5) return;
		if (H->Carrying()) return Fail(TEXT("fitnew"), FString::Printf(TEXT("the click didn't put it in (prompt: %s)"), *H->PromptNow()));
		if (!Td || Td->IsGone(Hole)) return Fail(TEXT("fitnew"), TEXT("it isn't in her empty hole (plug1)"));
		if (!Sim || Sim->FaultIn("plug1", "fouled") > 0) return Fail(TEXT("fitnew"), TEXT("the new plug in her hole is still fouled"));
		Pass(TEXT("fitnew"));
		Next();
		return;
	}
	case 5:   // screwdown
	{
		const FString Why = Td ? Td->HostTurnBolt(Hole, 0, false, DeadIronWorkshop::ETool::Spanner) : FString(TEXT("she's gone"));
		if (!Why.IsEmpty()) return Fail(TEXT("screwdown"), Why);
		if (!Sim || Sim->IsLoosened("plug1")) return Fail(TEXT("screwdown"), TEXT("screwed down, but the sim still has it loose"));
		for (int32 c = 0; c < 4; c++)
		{
			const std::string Id = "plug" + std::to_string(c);
			if (Sim->IsGone(Id.c_str()) || Sim->FaultIn(Id.c_str(), "fouled") > 0) return Fail(TEXT("screwdown"), FString::Printf(TEXT("plug %d out or fouled"), c));
		}
		// And her lead back on the new plug.
		if (ADILoosePart* L = Lead.Get())
		{
			const FString LeadWhy = Td->HostFit(L, TEXT("lead1"));
			if (!LeadWhy.IsEmpty()) return Fail(TEXT("screwdown"), TEXT("plug 1's lead wouldn't go back on: ") + LeadWhy);
			Lead.Reset();
		}
		if (Td->IsGone(TEXT("lead1"))) return Fail(TEXT("screwdown"), TEXT("plug 1's lead isn't back on"));
		Pass(TEXT("screwdown"));
		Next();
		return;
	}
	case 6:   // glow: the Ranger's burnt-out glow plug 2 out, and a new one (another kind's) into her empty hole
	{
		ADITruck* R = Ranger.Get();
		UDITeardownComponent* Rd = TeardownOf(R);
		DeadIronSim::TruckState* RS = R ? R->SimState() : nullptr;
		if (!Rd || !RS) return Fail(TEXT("glow"), TEXT("the Ranger is gone"));
		for (const TCHAR* B : {TEXT("bonnetL"), TEXT("bonnetR")})
			if (Rd->Reg()->Find(TCHAR_TO_UTF8(B))) Rd->HostSetOpen(B, true);
		RS->SetFault("glow2", "burnt", 1);
		FString Why = Rd->HostTurnBolt(TEXT("glow2"), 0, true, DeadIronWorkshop::ETool::Spanner);
		ADILoosePart* L = nullptr;
		if (Why.IsEmpty()) Why = Rd->HostTakeOff(TEXT("glow2"), false, L);
		if (!Why.IsEmpty() || !L) return Fail(TEXT("glow"), TEXT("glow plug 2 wouldn't come out: ") + Why);
		if (L->FaultOf(TEXT("burnt")) < 0.5f || RS->FaultIn("glow2", "burnt") > 0) return Fail(TEXT("glow"), TEXT("the burnt-out glow plug didn't carry its fault"));
		L->Destroy();
		// A new glow plug (another kind's: any glow plug goes in any diesel's hole) into the empty one.
		UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Surveyor"), TEXT("glow5"));
		if (!Mesh) Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), TEXT("glow5"));
		ADILoosePart* N = Mesh ? GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(R->GetActorLocation()), FActorSpawnParameters()) : nullptr;
		if (!N) return Fail(TEXT("glow"), TEXT("couldn't make a new glow plug"));
		N->HostInit(TEXT("surveyor"), TEXT("glow5"), Mesh, 0.04f, DIWorkshopLook::Starting(TEXT("glow5"), 0.f));
		if (Rd->FitPlace(N->Kind(), N->Part(), nullptr) != FName(TEXT("glow2"))) return Fail(TEXT("glow"), TEXT("a loose glow plug isn't offered her empty hole (glow2)"));
		Why = Rd->HostFit(N, TEXT("glow2"));
		if (!Why.IsEmpty()) return Fail(TEXT("glow"), TEXT("the new glow plug wouldn't go in: ") + Why);
		if (Rd->IsGone(TEXT("glow2")) || RS->FaultIn("glow2", "burnt") > 0) return Fail(TEXT("glow"), TEXT("in, but her hole is still empty or burnt"));
		Pass(TEXT("glow"));
		Quit();
		return;
	}
	default:
		return;
	}
}
