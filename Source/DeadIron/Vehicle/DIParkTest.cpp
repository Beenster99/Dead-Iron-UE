#include "Vehicle/DIParkTest.h"

#include "Recovery/DIRecoverySubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Sim/Workshop/PartsRegister.h"

bool ADIParkTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIParkTest")); }

ADIParkTest::ADIParkTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;   // (her state is only touched outside the physics step)
	SetTickableWhenPaused(true);                   // (the pause kick unpauses the game itself)
	Kinds = {TEXT("ranger"), TEXT("scout"), TEXT("drover"), TEXT("colossus")};
	FString Only;
	if (FParse::Value(FCommandLine::Get(), TEXT("DIParkKinds="), Only, false))
	{
		TArray<FString> Names;
		Only.ParseIntoArray(Names, TEXT(","));
		Kinds.Reset();
		for (const FString& N : Names) Kinds.Add(FName(*N.TrimStartAndEnd()));
	}
}

void ADIParkTest::TickKick(ADITruck* T, double In, float DeltaSeconds)
{
	const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(T->GetRootComponent());
	const FString Name = FString::Printf(TEXT("park:%s:%s"), *Kinds[KindAt].ToString(), KickStep == 0 ? TEXT("pause") : KickStep == 1 ? TEXT("bolt") : KickStep == 2 ? TEXT("open") : TEXT("winch"));
	auto Controls = [&](bool bHandbrake) {
		FDITruckControls C;
		C.bHandbrake = bHandbrake;
		C.Gear = 0;
		C.Range = 1;
		T->HostSetControls(C);
	};
	if (KickAt < 0)
	{
		// Getting ready: the pause with her awake (handbrake off, on the flat), the bolt with her resting.
		UDITeardownComponent* Jk = KickStep == 1 ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		if (!bKickBusy)
		{
			Controls(KickStep != 0);
			bKickBusy = true;
			StageAt = Age;
			// (The bolt with her front left wheel jacked off the ground, as a player undoes its nuts: 15 Dec, the
			// person's Scout jumped as a nut came off on the jack, the falling nut taken for ground under the wheel.)
			if (Jk)
			{
				const FString Why = Jk->HostJack(0, true);
				UE_LOG(LogDeadIron, Display, TEXT("park test: %s: jack under wheel 0: %s"), *Name, Why.IsEmpty() ? TEXT("set") : *Why);
			}
			return;
		}
		// (Pumped up until the wheel hangs clear of the floor, or 35 cm: the 12 cm first tried left the
		// Scout's tyre on the ground, its springs stretching, and the nut never fell under it.)
		const bool bHangs = T->SimState() && !T->SimState()->Wheels.empty() && !T->SimState()->Wheels[0].Contact;
		const bool bJacked = !Jk || Jk->JackLift(0) < 0.f || Jk->JackLift(0) >= 0.35f || (bHangs && Jk->JackLift(0) >= 0.05f);
		if (Jk && !bJacked) Jk->HostPumpJack(0, 1.f, DeltaSeconds);
		const bool bReady = KickStep == 0 ? (In > 3.0 && !T->bResting) : (T->bResting && bJacked);
		if (!bReady)
		{
			if (In > 20.0)
			{
				Fail(Name, KickStep == 0 ? TEXT("she wouldn't wake with her handbrake off") : FString::Printf(TEXT("she never came to rest with her handbrake on in 20 s")));
				if (++KickStep > LastKick) Next();
				else bKickBusy = false;
			}
			return;
		}
		BaseZ = T->GetActorLocation().Z;
		WorstRise = WorstVz = WorstSpeed = 0;
		PausedFor = 0;
		if (KickStep == 0)
		{
			UGameplayStatics::SetGamePaused(this, true);
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s: paused (her Z %.1f, %s)"), *Name, BaseZ, T->bResting ? TEXT("resting") : TEXT("awake"));
		}
		else if (KickStep == 2)
		{
			// A player stood a metre from her side, by the first part of hers that swings open (a door, a
			// locker lid), and it opened (9 Dec, fix test: a Ranger's battery locker door dropped open beside a
			// player and she was thrown 4 m up).
			UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
			const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
			FName Hinged;
			if (R)
				for (const DeadIronWorkshop::Place& Pl : R->Places)
					if (Pl.bHinged && Td->MeshOf(FName(UTF8_TO_TCHAR(Pl.Id.c_str()))) && !Td->IsGone(FName(UTF8_TO_TCHAR(Pl.Id.c_str()))))
					{
						Hinged = FName(UTF8_TO_TCHAR(Pl.Id.c_str()));
						break;
					}
			if (Hinged.IsNone()) { Pass(Name + TEXT(" (nothing of hers swings open)")); KickAt = -1; bKickBusy = false; KickStep++; return; }
			const UStaticMeshComponent* M = Td->MeshOf(Hinged);
			FVector Out = M->Bounds.Origin - T->GetActorLocation();
			Out.Z = 0;
			Out = Out.GetSafeNormal();
			if (APawn* Me = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr)
			{
				FVector Stand = M->Bounds.Origin + Out * (M->Bounds.BoxExtent.Size2D() + 100.0);
				Stand.Z = GroundZ(Stand) + 95.0;
				Me->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
			}
			const FString Why = Td->HostSetOpen(Hinged, true);
			if (!Why.IsEmpty()) { Fail(Name, FString::Printf(TEXT("the %s wouldn't open: %s"), *Hinged.ToString(), *Why)); KickAt = -1; bKickBusy = false; KickStep++; return; }
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s: her %s opened with someone a metre from it (her Z %.1f, %s)"), *Name, *Hinged.ToString(), BaseZ, T->bResting ? TEXT("resting") : TEXT("awake"));
		}
		else if (KickStep == 3)
		{
			// Her winch hook taken from its rest and carried right round her, the line from her fairlead to the hand
			// crossing her bonnet, cab and body, then dropped (0.15.1 playtest: "sometimes it throws a vehicle in
			// the air" handling the winches). Each of her winches, front then rear.
			UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
			APawn* Me = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
			WinchWhich = -1;
			for (int32 W = 0; W < 2 && Rec && Me; W++)
			{
				FVector Rest;
				if (Rec->WinchSlot(T, W) < 0 || !Rec->HookRest(T, Rest, W)) continue;
				Me->SetActorLocation(Rest + (Rest - T->GetActorLocation()).GetSafeNormal2D() * 80.0 + FVector(0, 0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
				FString Why;
				if (!Rec->HostTakeHook(Me, T, &Why, W)) { Fail(Name, FString::Printf(TEXT("couldn't take her winch %d's hook: %s"), W, *Why)); continue; }
				WinchWhich = W;
				break;
			}
			if (WinchWhich < 0) { Pass(Name + TEXT(" (no winch hook to take)")); KickAt = -1; bKickBusy = false; Next(); return; }
			WinchFrom = T->GetActorLocation();
			FVector Org, Ext;
			T->GetActorBounds(true, Org, Ext);
			WinchRound = Ext.Size2D() + 150.0;
			WinchStart = FMath::Atan2((Me->GetActorLocation() - Org).Y, (Me->GetActorLocation() - Org).X);
			bWinchDropped = false;
			WinchSaid = -1;
			DITruckPhysics::WatchContacts(T);
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s: her winch %d's hook taken; carried round her %.0f cm out (her Z %.1f)"), *Name, WinchWhich, WinchRound, BaseZ);
		}
		else
		{
			UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
			const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
			const DeadIronWorkshop::Place* Wheel = nullptr;
			if (R)
				for (const DeadIronWorkshop::Place& Pl : R->Places)
					if (Pl.Wheel == 0 && !Pl.Bolts.empty()) { Wheel = &Pl; break; }
			// (Pumped up, her wheel must hang: 17 Dec, a jack pumped under a resting truck counted up and lifted nothing,
			// her forces kept off her body while she rested.)
			if (Wheel && T->SimState() && !T->SimState()->Wheels.empty() && T->SimState()->Wheels[0].Contact && Td->JackLift(0) >= 0.3f)
			{
				Fail(Name, FString::Printf(TEXT("the jack pumped up %.0f cm and her wheel never left the ground (%s)"), Td->JackLift(0) * 100.f, T->bResting ? TEXT("resting") : TEXT("awake")));
				Next();
				return;
			}
			// (A tracked machine has no wheel nuts to undo.)
			if (!Wheel) { Pass(Name + TEXT(" (no wheel with nuts in her register: tracks)")); KickAt = -1; bKickBusy = false; KickStep++; return; }
			// (Every nut of the wheel, as the person did: more of them fall under it.)
			FString Why = Td->HostTurnBolt(FName(TEXT("Wheel0")), 0, true, DeadIronWorkshop::ToolFor(*Wheel));
			for (int32 b = 1; Why.IsEmpty() && b < int32(Wheel->Bolts.size()); b++)
				Td->HostTurnBolt(FName(TEXT("Wheel0")), b, true, DeadIronWorkshop::ToolFor(*Wheel));
			if (!Why.IsEmpty())
			{
				Fail(Name, TEXT("the nut wouldn't come undone: ") + Why);
				Next();
				return;
			}
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s: Wheel0 nuts undone (her Z %.1f, %s, jack up %.0f cm, wheel 0 %s)"), *Name, BaseZ, T->bResting ? TEXT("resting") : TEXT("awake"),
				Td->JackLift(0) * 100.f, T->SimState() && !T->SimState()->Wheels.empty() && T->SimState()->Wheels[0].Contact ? TEXT("on the ground") : TEXT("hanging"));
		}
		KickAt = In;
		return;
	}
	if (KickStep == 0 && UGameplayStatics::IsGamePaused(this))
	{
		PausedFor += DeltaSeconds;
		if (PausedFor < 1.5) return;
		UGameplayStatics::SetGamePaused(this, false);
		KickAt = In;
		UE_LOG(LogDeadIron, Display, TEXT("park test: %s: unpaused after %.1f s (her Z now %+.1f cm)"), *Name, PausedFor, T->GetActorLocation().Z - BaseZ);
		return;
	}
	const FVector V = Body ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	WorstRise = FMath::Max(WorstRise, FMath::Abs(T->GetActorLocation().Z - BaseZ));
	WorstVz = FMath::Max(WorstVz, FMath::Abs(V.Z));
	WorstSpeed = FMath::Max(WorstSpeed, V.Size());
	// (The winch: 8 s carrying her hook once round her, then dropped where the hand is, 3 s more.)
	double Judge = 3.0, Drift = 0.0;
	if (KickStep == 3)
	{
		Judge = WinchWalk + 3.0;
		Drift = FVector::Dist2D(T->GetActorLocation(), WinchFrom);
		// (Every half second: where she is, how fast, and what her body touched, as Chaos saw it.)
		if (In - KickAt >= WinchSaid + 0.5)
		{
			WinchSaid = In - KickAt;
			TMap<FString, DITruckPhysics::FContactSeen> Seen;
			DITruckPhysics::TakeContacts(Seen);
			FString Cs;
			for (const TPair<FString, DITruckPhysics::FContactSeen>& P : Seen)
				Cs += FString::Printf(TEXT(" [%s: %d pts (%d off, %d one-way), deepest %.1f cm, normal %s at %s]"), *P.Key, P.Value.Points, P.Value.Disabled, P.Value.OneWay,
					-P.Value.MinSeparationCm, *P.Value.Normal.ToCompactString(), *P.Value.Where.ToCompactString());
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.1f s: drift %.1f cm, height %+.1f cm, speed %.1f cm/s, up %.1f cm/s, resting %d; contacts:%s"), *Name, WinchSaid, Drift,
				T->GetActorLocation().Z - BaseZ, V.Size(), V.Z, T->bResting ? 1 : 0, Cs.IsEmpty() ? TEXT(" none") : *Cs);
		}
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		APawn* Me = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
		if (Rec && Me && In - KickAt < WinchWalk)
		{
			FVector Org, Ext;
			T->GetActorBounds(true, Org, Ext);
			const double A = WinchStart + 2.0 * PI * (In - KickAt) / WinchWalk;
			FVector At = Org + FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * WinchRound;
			At.Z = GroundZ(At) + 95.0;
			Me->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
		}
		else if (Rec && Me && !bWinchDropped)
		{
			bWinchDropped = true;
			Rec->HostDropHook(Me);
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s: carried round her; dropped (drift so far %.1f cm, height %.1f cm)"), *Name, Drift, WorstRise);
		}
	}
	if (In - KickAt < Judge) return;
	const FString Seen = FString::Printf(TEXT("height moved up to %.1f cm, up/down speed up to %.1f cm/s, speed up to %.1f cm/s%s"), WorstRise, WorstVz, WorstSpeed,
		KickStep == 3 ? *FString::Printf(TEXT(", moved %.1f cm"), Drift) : TEXT(""));
	if (WorstRise > 3.0 || WorstVz > 8.0 || Drift > 10.0) Fail(Name, TEXT("she was kicked: ") + Seen);
	else Pass(Name + TEXT(" (") + Seen + TEXT(")"));
	if (KickStep == 3) DITruckPhysics::WatchContacts(nullptr);
	// (The bolt's jack let down and taken away: the next steps stand her on her four wheels.)
	if (KickStep == 1)
		if (UDITeardownComponent* Jk = T->FindComponentByClass<UDITeardownComponent>(); Jk && Jk->JackLift(0) >= 0.f)
		{
			Jk->HostPumpJack(0, -1.f, 1000.f);
			Jk->HostJack(0, false);
		}
	KickAt = -1;
	bKickBusy = false;
	if (++KickStep > LastKick) Next();
}

FString ADIParkTest::Step() const
{
	return FString::Printf(TEXT("park:%s:%s"), Kinds.IsValidIndex(KindAt) ? *Kinds[KindAt].ToString() : TEXT("?"), Spot == 0 ? TEXT("flat") : TEXT("slope"));
}

void ADIParkTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIParkTest::Fail(const FString& S, const FString& Why)
{
	bAllOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *S, *Why);
}

void ADIParkTest::Quit()
{
	DITruckPhysics::WatchContacts(nullptr);
	Stage = EStage::Done;
	if (Truck.IsValid()) Truck->Destroy();
	if (bAllOk) Pass(TEXT("park"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED park: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

double ADIParkTest::GroundZ(const FVector& At) const
{
	const UWorld* W = GetWorld();
	if (!W) return -1e9;
	FCollisionQueryParams P(SCENE_QUERY_STAT(DIParkGround), true);
	P.AddIgnoredActor(Truck.Get());
	FHitResult H;
	if (W->LineTraceSingleByObjectType(H, At + FVector(0, 0, 3000), At - FVector(0, 0, 5000), FCollisionObjectQueryParams(ECC_WorldStatic), P)) return H.ImpactPoint.Z;
	return -1e9;
}

bool ADIParkTest::FindSlope(FVector& At, float& YawDeg, double& Deg) const
{
	// The nearest ground within 150 m of the player that slopes 6 to 12 degrees evenly over her length
	// (the fall the same 4 m either side of her middle, and level enough across her width).
	double Best = 1e18;
	for (double R = 1500.0; R <= 15000.0; R += 1000.0)
		for (int32 A = 0; A < 24; A++)
		{
			const double Ang = A * PI / 12.0;
			const FVector P = From + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0) * R;
			const double Z = GroundZ(P);
			if (Z < -1e8) continue;
			const double Ex = GroundZ(P + FVector(400, 0, 0)), Wx = GroundZ(P - FVector(400, 0, 0));
			const double Ny = GroundZ(P + FVector(0, 400, 0)), Sy = GroundZ(P - FVector(0, 400, 0));
			if (Ex < -1e8 || Wx < -1e8 || Ny < -1e8 || Sy < -1e8) continue;
			const FVector Down = FVector(-(Ex - Wx), -(Ny - Sy), 0);   // downhill, unnormalised (cm per 8 m)
			const double Fall = Down.Size2D() / 800.0;
			const double D = FMath::RadiansToDegrees(FMath::Atan(Fall));
			if (D < 6.0 || D > 12.0) continue;
			// Even along her length: the half-way heights on the fall line agree with the plane within 15 cm.
			const FVector Dn = Down.GetSafeNormal2D();
			const double Za = GroundZ(P + Dn * 400.0), Zb = GroundZ(P - Dn * 400.0);
			if (FMath::Abs((Za + Zb) * 0.5 - Z) > 15.0) continue;
			if (R < Best)
			{
				Best = R;
				At = FVector(P.X, P.Y, Z);
				Deg = D;
				// (Her nose is her -Y: an actor yaw of the fall line's yaw + 90 points it downhill.)
				YawDeg = float(Dn.Rotation().Yaw + 90.0);
			}
		}
	return Best < 1e17;
}

void ADIParkTest::OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	const ADITruck* T = Truck.Get();
	if (!T) return;
	FString OtherTags;
	if (OtherComp)
		for (const FName& Tg : OtherComp->ComponentTags) OtherTags += TEXT(" #") + Tg.ToString();
	const FString Key = FString::Printf(TEXT("%s.%s (%s, %s%s)"), Other ? *Other->GetName() : TEXT("?"), OtherComp ? *OtherComp->GetName() : TEXT("?"),
		OtherComp ? *OtherComp->GetClass()->GetName() : TEXT("?"), OtherComp ? *UEnum::GetValueAsString(OtherComp->GetCollisionObjectType()) : TEXT("?"), *OtherTags);
	FTouch& Tc = Touches.FindOrAdd(Key);
	Tc.N++;
	Tc.Impulse += NormalImpulse.Size();
	Tc.Normal = Hit.ImpactNormal;
	Tc.Local = T->GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
	Tc.Mine = Hit.MyBoneName.IsNone() ? (Hit.MyItem != INDEX_NONE ? FString::Printf(TEXT("item %d"), Hit.MyItem) : FString()) : Hit.MyBoneName.ToString();
}

void ADIParkTest::LogNow(double In)
{
	if (const ADITruck* Tt = Truck.Get())
	{
		for (const TPair<FString, FTouch>& P : Touches)
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: touching %s: %d hits, %.0f N s, normal %s, at %s in her frame (cm) %s"), *Step(), In, *P.Key, P.Value.N, P.Value.Impulse / 100.0,
				*P.Value.Normal.ToCompactString(), *P.Value.Local.ToCompactString(), *P.Value.Mine);
		if (Touches.IsEmpty()) { UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: her body touches nothing"), *Step(), In); }
		Touches.Reset();
		// Chaos's own contact pairs on her body this second (seen in the solver's contact modification).
		TMap<FString, DITruckPhysics::FContactSeen> Seen;
		DITruckPhysics::TakeContacts(Seen);
		for (const TPair<FString, DITruckPhysics::FContactSeen>& P : Seen)
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: Chaos contact with %s: %d points (%d switched off), deepest %.1f cm, normal %s, at %s in her frame (cm)"), *Step(), In, *P.Key,
				P.Value.Points, P.Value.Disabled, P.Value.MinSeparationCm, *P.Value.Normal.ToCompactString(), *P.Value.Where.ToCompactString());
		if (Seen.IsEmpty()) { UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: no Chaos contacts on her body"), *Step(), In); }
		// Everything her body's shapes overlap where she stands (her own dug ground included).
		if (const UPrimitiveComponent* R = Cast<UPrimitiveComponent>(Tt->GetRootComponent()))
		{
			TArray<FOverlapResult> Over;
			FComponentQueryParams Q(SCENE_QUERY_STAT(DIParkOverlap), Tt);
			FCollisionObjectQueryParams Types(FCollisionObjectQueryParams::AllObjects);
			GetWorld()->ComponentOverlapMulti(Over, R, R->GetComponentLocation(), R->GetComponentQuat(), Q, Types);
			FString List;
			for (const FOverlapResult& O : Over)
				if (const UPrimitiveComponent* C = O.GetComponent()) List += FString::Printf(TEXT(" %s.%s(%s)"), C->GetOwner() ? *C->GetOwner()->GetName() : TEXT("?"), *C->GetName(), *UEnum::GetValueAsString(C->GetCollisionObjectType()));
			UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: her shapes overlap%s; her root %s, ground under it %.0f, body COM %s"), *Step(), In, List.IsEmpty() ? TEXT(" nothing") : *List,
				*R->GetComponentLocation().ToCompactString(), GroundZ(R->GetComponentLocation()), *R->GetCenterOfMass().ToCompactString());
		}
	}
	LogState(In);
}

void ADIParkTest::LogState(double In) const
{
	const ADITruck* T = Truck.Get();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	const UPrimitiveComponent* Body = T ? Cast<UPrimitiveComponent>(T->GetRootComponent()) : nullptr;
	if (!S || !Body) return;
	const FQuat Q = T->GetActorQuat();
	const double Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Q.RotateVector(FVector(0, -1, 0)).Z, -1.0, 1.0)));
	const double Roll = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Q.RotateVector(FVector(1, 0, 0)).Z, -1.0, 1.0)));
	const FVector V = Body->GetPhysicsLinearVelocity();
	FString Wh;
	for (int32 i = 0; i < int32(S->Wheels.size()); i++)
	{
		const auto& W = S->Wheels[size_t(i)];
		// (A made thing her wheel's probe stands it on, and that face's normal: Unreal's axes.)
		FString Made;
		if (T->WheelHits.IsValidIndex(i) && T->WheelHits[i].IsSet())
		{
			const DeadIronSim::WheelHit& H = T->WheelHits[i].GetValue();
			Made = FString::Printf(TEXT(" made %.2fm n%s"), H.Dist, *DITruckFrame::DirToUnreal(H.Normal).ToCompactString());
		}
		Wh += FString::Printf(TEXT(" [%s %.1fkN w%.2f s%.2f bx%.3f by%.3f sink%.2f soft%.2f wet%.2f%s]"), W.Contact ? TEXT("on") : TEXT("off"), W.Load / 1000.0, W.Omega, W.Slip, W.Bx, W.By, W.Sink, W.Soft, W.WaterDepth, *Made);
	}
	// What her sim hands Chaos (gravity is Chaos's own): in her frame, along her nose, to her right, up.
	const FVector Fu = DITruckFrame::DirToUnreal(T->LastForce);
	const FVector Nose = Q.RotateVector(FVector(0, -1, 0)), Right = Q.RotateVector(FVector(1, 0, 0)), Upv = Q.GetUpVector();
	UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: her sim's force on her body %.0f N along, %.0f N right, %.0f N up (her weight %.0f N); torque %s N m; %d pulls"), *Step(), In,
		FVector::DotProduct(Fu, Nose), FVector::DotProduct(Fu, Right), FVector::DotProduct(Fu, Upv), Body->GetMass() * 9.81, *DITruckFrame::DirToUnreal(T->LastTorque).ToCompactString(), int32(S->Pulls.size()));
	UE_LOG(LogDeadIron, Display, TEXT("park test: %s %.0f s: %.1f cm/s (along her %.1f), turning %.2f deg/s, %.0f cm from where she was put, pitch %.1f roll %.1f, %s, gear %d, handbrake %s, sim speed %.2f m/s;%s"),
		*Step(), In, V.Size(), FVector::DotProduct(V, Q.RotateVector(FVector(0, -1, 0))), Body->GetPhysicsAngularVelocityInDegrees().Size(),
		FVector::Dist2D(T->GetActorLocation(), StillPos), Pitch, Roll, T->bResting ? TEXT("resting") : TEXT("awake"), S->Gear, S->Handbrake ? TEXT("on") : TEXT("off"), S->Vel.Length(), *Wh);
}

void ADIParkTest::Next()
{
	if (Truck.IsValid()) Truck->Destroy();
	Truck.Reset();
	if (++Spot > 1)
	{
		Spot = 0;
		KindAt++;
	}
	if (!Kinds.IsValidIndex(KindAt))
	{
		Quit();
		return;
	}
	Stage = EStage::Stand;
	StageAt = Age;
}

void ADIParkTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Stage == EStage::Done) return;
	if (Age > Timeout)
	{
		Fail(TEXT("park"), FString::Printf(TEXT("timed out after %.0f s"), Timeout));
		Quit();
		return;
	}
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double In = Age - StageAt;

	switch (Stage)
	{
	case EStage::Wait:
		if (!Me || !Trucks || Me->IsA<ADITruck>() || In < 3.0) return;
		From = Me->GetActorLocation();
		Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
		Stage = EStage::Stand;
		StageAt = Age;
		return;

	case EStage::Stand:
	{
		FVector At = From + Fwd * 900.0;
		float Yaw = float(Fwd.Rotation().Yaw);   // (as the cargo test stands her)
		SlopeDeg = 0;
		if (Spot == 1 && !FindSlope(At, Yaw, SlopeDeg))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("park test: %s: no ground sloping 6 to 12 degrees within 150 m; skipped"), *Step());
			Next();
			return;
		}
		Truck = Trucks->Spawn(Kinds[KindAt], At + FVector(0, 0, 60.0), Yaw);
		if (!Truck.IsValid())
		{
			Fail(Step(), TEXT("couldn't be stood there"));
			Next();
			return;
		}
		// Nobody in her: handbrake on, out of gear, engine off (as a truck is made).
		FDITruckControls C;
		C.bHandbrake = true;
		C.Gear = 0;
		C.Range = 1;
		Truck->HostSetControls(C);
		if (PC) PC->SetViewTargetWithBlend(Truck.Get());
		Touches.Reset();
		DITruckPhysics::WatchContacts(Truck.Get());
		if (UPrimitiveComponent* R = Cast<UPrimitiveComponent>(Truck->GetRootComponent()))
		{
			R->SetNotifyRigidBodyCollision(true);
			R->OnComponentHit.AddUniqueDynamic(this, &ADIParkTest::OnHit);
		}
		{
			FHitResult Over;
			FCollisionQueryParams Op(SCENE_QUERY_STAT(DIParkOver), true, Truck.Get());
			if (W->LineTraceSingleByObjectType(Over, At + FVector(0, 0, 3000), At - FVector(0, 0, 5000), FCollisionObjectQueryParams(ECC_WorldStatic), Op))
			{
				UE_LOG(LogDeadIron, Display, TEXT("park test: %s: the first static thing down from 30 m over her: %s.%s at Z %.0f"), *Step(), Over.GetActor() ? *Over.GetActor()->GetName() : TEXT("?"), Over.GetComponent() ? *Over.GetComponent()->GetName() : TEXT("?"), Over.ImpactPoint.Z);
			}
		}
		UE_LOG(LogDeadIron, Display, TEXT("park test: %s stood at %s, yaw %.0f, ground slope %.1f deg"), *Step(), *At.ToString(), Yaw, SlopeDeg);
		StillPos = Truck->GetActorLocation();
		StillFor = 0;
		StillAt = -1;
		NextLog = 0;
		bJudged = false;
		Stage = EStage::Watch;
		StageAt = Age;
		return;
	}

	case EStage::Watch:
	{
		ADITruck* T = Truck.Get();
		const UPrimitiveComponent* Body = T ? Cast<UPrimitiveComponent>(T->GetRootComponent()) : nullptr;
		if (!T || !Body)
		{
			Fail(Step(), TEXT("she went"));
			Next();
			return;
		}
		if (In >= NextLog)
		{
			LogNow(In);
			NextLog += 1.0;
		}
		// (-DITrucksNoChaos: her sim moves her, her body is not simulating: judged by her sim's own speeds.)
		const DeadIronSim::TruckState* S = T->SimState();
		const bool bChaos = T->UsesPhysicsBody();
		const double Speed = bChaos ? Body->GetPhysicsLinearVelocity().Size() : (S ? S->Vel.Length() * 100.0 : 0.0);
		const double Turn = bChaos ? Body->GetPhysicsAngularVelocityInDegrees().Size() : (S ? FMath::RadiansToDegrees(S->AngVel.Length()) : 0.0);
		const bool bStill = Speed < 5.0 && Turn < 1.0;
		if (StillAt < 0)
		{
			StillFor = bStill ? StillFor + DeltaSeconds : 0.0;
			if (StillFor >= 1.0)
			{
				StillAt = In;
				StillPos = T->GetActorLocation();
			}
			else if (In > 15.0)
			{
				LogNow(In);
				Fail(Step(), FString::Printf(TEXT("never came to rest in 15 s: %.0f cm/s, %.0f cm from where she was put (slope %.1f deg)"), Speed, FVector::Dist2D(T->GetActorLocation(), StillPos), SlopeDeg));
				Next();
			}
			return;
		}
		const double Crept = FVector::Dist(T->GetActorLocation(), StillPos);
		if (Crept > 30.0)
		{
			LogNow(In);
			Fail(Step(), FString::Printf(TEXT("came to rest at %.1f s, then moved %.0f cm (now %.0f cm/s; slope %.1f deg)"), StillAt, Crept, Speed, SlopeDeg));
			Next();
			return;
		}
		if (In - StillAt < 10.0) return;
		LogNow(In);
		Pass(Step() + FString::Printf(TEXT(" (still at %.1f s, crept %.1f cm in 10 s, slope %.1f deg)"), StillAt, Crept, SlopeDeg));
		if (Spot == 0 && T->UsesPhysicsBody())
		{
			Stage = EStage::Kick;
			StageAt = Age;
			KickStep = 0;
			KickAt = -1;
			bKickBusy = false;
			return;
		}
		Next();
		return;
	}

	case EStage::Kick:
	{
		ADITruck* T = Truck.Get();
		if (!T || !T->GetRootComponent())
		{
			Fail(Step(), TEXT("she went"));
			if (UGameplayStatics::IsGamePaused(this)) UGameplayStatics::SetGamePaused(this, false);
			Next();
			return;
		}
		TickKick(T, In, DeltaSeconds);
		return;
	}

	default:
		return;
	}
}

void UDIParkTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIParkTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIParkTest>(ADIParkTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: park on %s"), *InWorld.GetMapName());
}

bool UDIParkTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
