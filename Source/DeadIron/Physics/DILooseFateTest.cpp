#include "Physics/DILooseFateTest.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Physics/DILooseFate.h"
#include "Sim/Fix/Charger.h"
#include "Sim/Water/EstateWater.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterSubsystem.h"
#include "Workshop/DILoosePart.h"

namespace DILooseFateTestDetail
{
const TCHAR* const TestTag = TEXT("fate");
constexpr double TimeoutS = 240.0;
} // namespace DILooseFateTestDetail
using namespace DILooseFateTestDetail;

bool ADILooseFateTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DILooseFateTest")); }

ADILooseFateTest::ADILooseFateTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ADILooseFateTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADILooseFateTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADILooseFateTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
}

void ADILooseFateTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

ADILoosePart* ADILooseFateTest::Part(FName Name, const FVector& Mid, float Kg)
{
	UStaticMeshComponent* M = Truck.IsValid() ? Truck->PartMesh(Name) : nullptr;
	UStaticMesh* Mesh = M ? M->GetStaticMesh().Get() : nullptr;
	if (!Mesh) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// (Its middle at Mid: a part's mesh is built where it sits on her, DICargoTest.)
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(Mid - Mesh->GetBounds().Origin), SP);
	if (!L) return nullptr;
	L->HostInit(TEXT("ranger"), Name, Mesh, Kg, FDIPartFinish());
	L->HostDrop();
	return L;
}

bool ADILooseFateTest::FindFord()
{
	// The yard's ford (as DIWaterTest finds it): the crossing nearest the yard.
	const UDIWaterSubsystem* S = UDIWaterSubsystem::Get(this);
	const DeadIronSim::FEstateWater* W = S ? S->Estate() : nullptr;
	if (!W || W->Fords.empty()) return false;
	const double Yx = 3060.0, Yz = -1870.0;   // the yard (Docs/Map.md)
	const DeadIronSim::FWaterFord* F = nullptr;
	for (const DeadIronSim::FWaterFord& Fo : W->Fords)
		if (!F || FMath::Square(Fo.X - Yx) + FMath::Square(Fo.Z - Yz) < FMath::Square(F->X - Yx) + FMath::Square(F->Z - Yz)) F = &Fo;
	DeadIronSim::WaterHere H;
	if (!W->At(F->X, F->Z, H)) return false;
	FordAt = FVector(F->X * 100.0, F->Z * 100.0, H.Surface * 100.0);
	SurfaceZ = H.Surface * 100.0;
	CurrentMs = FMath::Sqrt(H.CurrentX * H.CurrentX + H.CurrentZ * H.CurrentZ);
	// (The way the water runs, in Unreal's frame: the sim's x east and z south are Unreal's X and Y.)
	Downstream = CurrentMs > 0.01 ? FVector(H.CurrentX, H.CurrentZ, 0.0).GetSafeNormal() : FVector::ZeroVector;
	return true;
}

void ADILooseFateTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > TimeoutS)
	{
		Fail(TEXT("time"), FString::Printf(TEXT("still on step %d after %.0f s"), Step, TimeoutS));
		return Quit();
	}
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	switch (Step)
	{
	case 0:   // a Ranger to take parts' shapes from, 15 m off
	{
		if (!Me || !Trucks || StepAge < 3.0) return;
		const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
		Truck = Trucks->Spawn(TEXT("ranger"), Me->GetActorLocation() - Fwd * 1500.0 + FVector(0, 0, 60.0), float(Fwd.Rotation().Yaw));
		if (!Truck.IsValid())
		{
			Fail(TEXT("drop"), TEXT("no Ranger to take parts from"));
			return Quit();
		}
		Next();
		return;
	}
	case 1:   // drop: everything from its height beside the player
	{
		if (StepAge < 2.0 || !Me) return;
		const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
		const FVector Ground = Me->GetActorLocation() - FVector(0, 0, Me->GetSimpleCollisionHalfHeight()) + Fwd * 400.0;
		auto At = [&](double Across, double Up) { return Ground + Right * Across + FVector(0, 0, Up); };
		Lamp = Part(TEXT("lampL"), At(-300, 150), 2.f);
		// (Well clear of the door: dropped on its edge it falls over, and its top edge lands 1.4 m off.)
		GentleLamp = Part(TEXT("lampR"), At(-550, 12), 2.f);
		Door = Part(TEXT("doorL"), At(-60, 250), 28.f);
		Engine = Part(TEXT("engine"), At(150, 300), 230.f);
		Batteries = ADIKitItem::SpawnKind(W, TEXT("batteries"), FTransform(At(320, 200)), float(DeadIronFix::PairAmount(100.0)));
		Jerry = ADIKitItem::SpawnKind(W, TEXT("jerry"), FTransform(At(450, 500)), 20.f);
		if (!Lamp.IsValid() || !GentleLamp.IsValid() || !Door.IsValid() || !Engine.IsValid() || !Batteries.IsValid() || !Jerry.IsValid())
		{
			Fail(TEXT("drop"), TEXT("couldn't make every thing to drop"));
			return Quit();
		}
		BatteriesWas = Batteries->Amount();
		JerryWas = Jerry->Amount();
		Pass(TEXT("drop"));
		Next();
		return;
	}
	case 2:   // broken: what each knock did
	{
		if (StepAge < 6.0) return;
		const ADILoosePart* L = Lamp.Get();
		if (!L || !L->IsSmashed()) Fail(TEXT("broken"), TEXT("the lamp dropped 1.5 m isn't smashed"));
		if (const ADILoosePart* G = GentleLamp.Get(); !G || G->IsSmashed()) Fail(TEXT("broken"), TEXT("the lamp put down from 10 cm broke"));
		if (const ADILoosePart* D = Door.Get(); !D || D->Finish().Dents.Num() == 0) Fail(TEXT("broken"), TEXT("the door dropped 2.5 m has no dent"));
		if (const ADILoosePart* E = Engine.Get(); !E || E->FaultOf(TEXT("leak")) <= 0.f) Fail(TEXT("broken"), TEXT("the engine dropped 3 m has no cracked casing (oil leak)"));
		const float Charge = Batteries.IsValid() ? float(DeadIronFix::PairCharge(Batteries->Amount())) : 100.f;
		if (Charge > 90.f) Fail(TEXT("broken"), FString::Printf(TEXT("the batteries dropped 2 m still have %.0f%%"), Charge));
		const float Left = Jerry.IsValid() ? Jerry->Amount() : JerryWas;
		if (Left >= JerryWas - 0.2f) Fail(TEXT("broken"), FString::Printf(TEXT("the jerry can thrown down from 5 m isn't running out (%.1f of %.1f l)"), Left, JerryWas));
		if (bAll)
			Pass(FString::Printf(TEXT("broken (lamp smashed, door dented %d, engine leaks, batteries at %.0f%%, can %.1f l left)"), Door->Finish().Dents.Num(), Charge, Left));
		// (Gone before the ford: the next step's things go in the water, far off.)
		for (TWeakObjectPtr<ADILoosePart> P : {Lamp, GentleLamp, Door, Engine})
			if (P.IsValid()) P->Destroy();
		if (Batteries.IsValid()) Batteries->Destroy();
		if (Jerry.IsValid()) Jerry->Destroy();
		Next();
		return;
	}
	case 3:   // ford: the player to the bank, then four things dropped in
	{
		if (StepAge < 0.5) return;
		if (FordAt.IsZero() && !FindFord())
		{
			Fail(TEXT("ford"), TEXT("no ford on this map"));
			return Quit();
		}
		if (StepAge < 1.0 && Me)
		{
			// (On the bank across the water's way: the tiles round the ford stream in under the player.)
			const FVector Side = Downstream.IsZero() ? FVector(1, 0, 0) : FVector::CrossProduct(FVector::UpVector, Downstream);
			Me->SetActorLocation(FordAt + Side * 900.0 + FVector(0, 0, 300.0), false, nullptr, ETeleportType::TeleportPhysics);
			return;
		}
		if (StepAge < 8.0) return;
		const FVector Up = FVector(0, 0, 100.0);
		const FVector Back = Downstream.IsZero() ? FVector::ZeroVector : -Downstream * 300.0;
		const FVector Across = Downstream.IsZero() ? FVector(0, 1, 0) : FVector::CrossProduct(FVector::UpVector, Downstream);
		PlankIn = FordAt + Back + Across * -120.0 + Up;
		CanIn = FordAt + Back + Across * 120.0 + Up;
		GearboxIn = FordAt + Back * 0.5 + Up;
		Plank = ADIKitItem::SpawnKind(W, TEXT("plank"), FTransform(PlankIn));
		EmptyCan = ADIKitItem::SpawnKind(W, TEXT("jerry"), FTransform(CanIn), 0.f);
		Wheel = Part(TEXT("wheel0"), FordAt + Back + Across * 300.0 + Up, 40.f);
		Gearbox = Part(TEXT("gearbox"), GearboxIn, 60.f);
		if (!Plank.IsValid() || !EmptyCan.IsValid() || !Wheel.IsValid() || !Gearbox.IsValid())
		{
			Fail(TEXT("ford"), TEXT("couldn't make every thing to drop in"));
			return Quit();
		}
		Pass(FString::Printf(TEXT("ford (water running %.2f m/s)"), CurrentMs));
		Next();
		return;
	}
	case 4:   // float: 20 s on
	{
		const UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this);
		if (StepAge < 20.0) return;
		auto Mid = [](const AActor* A) { return A ? A->GetComponentsBoundingBox(false).GetCenter() : FVector::ZeroVector; };
		// (The surface where each thing is now: a burn's water falls as it runs, and they have drifted down it.)
		const DeadIronSim::IWater* Wt = UDIWaterSubsystem::WaterOf(this);
		auto Off = [&](const AActor* A)
		{
			const FVector M = Mid(A);
			const DeadIronSim::V3 P = DITruckFrame::FromUnreal(M);
			DeadIronSim::WaterHere WH;
			return M.Z - (Wt && Wt->At(P.x, P.z, WH) ? WH.Surface * 100.0 : SurfaceZ);
		};
		auto Riding = [&](const AActor* A) { return A && FMath::Abs(Off(A)) < 40.0; };
		if (!Riding(Plank.Get())) Fail(TEXT("float"), FString::Printf(TEXT("the plank isn't at the surface (%.0f cm off it)"), Off(Plank.Get())));
		if (!Riding(EmptyCan.Get())) Fail(TEXT("float"), FString::Printf(TEXT("the empty can isn't at the surface (%.0f cm off it)"), Off(EmptyCan.Get())));
		if (!Riding(Wheel.Get())) Fail(TEXT("float"), FString::Printf(TEXT("the wheel isn't at the surface (%.0f cm off it)"), Off(Wheel.Get())));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] fate: off the surface where each is: plank %.0f cm, can %.0f, wheel %.0f"), Off(Plank.Get()), Off(EmptyCan.Get()), Off(Wheel.Get()));
		const FVector G = Mid(Gearbox.Get());
		if (!Gearbox.IsValid() || G.Z > SurfaceZ - 15.0) Fail(TEXT("float"), FString::Printf(TEXT("the gearbox didn't sink (%.0f cm off the surface)"), G.Z - SurfaceZ));
		else if (FVector::Dist2D(G, GearboxIn) > 150.0) Fail(TEXT("float"), FString::Printf(TEXT("the gearbox was carried %.0f cm"), FVector::Dist2D(G, GearboxIn)));
		if (CurrentMs > 0.15)
		{
			const double PlankGone = FVector::DotProduct(Mid(Plank.Get()) - PlankIn, Downstream) / 100.0;
			const double CanGone = FVector::DotProduct(Mid(EmptyCan.Get()) - CanIn, Downstream) / 100.0;
			if (PlankGone < 2.0 || CanGone < 2.0) Fail(TEXT("float"), FString::Printf(TEXT("in water running %.2f m/s the plank went %.1f m and the can %.1f m downstream"), CurrentMs, PlankGone, CanGone));
			else { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] fate: the plank drifted %.1f m, the can %.1f m"), PlankGone, CanGone); }
		}
		if (Fate && Fate->WetCount() < 3) Fail(TEXT("float"), FString::Printf(TEXT("only %d things seen in the water"), Fate->WetCount()));
		if (bAll) Pass(TEXT("float"));
		return Quit();
	}
	default:
		return;
	}
}

void UDILooseFateTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADILooseFateTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADILooseFateTest>(ADILooseFateTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: fate on %s"), *InWorld.GetMapName());
}

bool UDILooseFateTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
