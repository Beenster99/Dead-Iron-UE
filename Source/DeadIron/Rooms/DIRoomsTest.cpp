#include "Rooms/DIRoomsTest.h"
#include "Upgrades/DIUpgradeSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rooms/DIJetFx.h"
#include "Rooms/DIRoomsSubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Workshop/Coverage.h"
#include "Sim/Workshop/PartsRegister.h"
#include "UnrealClient.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

using DeadIronWorkshop::EAct;

namespace DIRoomsTestDetail
{
constexpr double JobTimeout = 420.0;   // s for one job, swept face after face
}
using namespace DIRoomsTestDetail;

ADIRoomsTest::ADIRoomsTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = false;
}

ADIRoomsTest::~ADIRoomsTest() = default;

void ADIRoomsTest::StartIfAsked(UWorld* World)
{
	if (!World || World->IsPlayInEditor() || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIRoomsTest"))) return;
	for (TActorIterator<ADIRoomsTest> It(World); It; ++It) return;
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	if (World->SpawnActor<ADIRoomsTest>(ADIRoomsTest::StaticClass(), FTransform::Identity, SP)) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: rooms")); }
}

void ADIRoomsTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS rooms:%s"), *S); }

void ADIRoomsTest::Fail(const FString& S, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED rooms:%s: %s"), *S, *Why);
	if (Job) Job->End();
	bDone = true;
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

bool ADIRoomsTest::HangIn(int32 Room)
{
	UDIRoomsSubsystem* R = UDIRoomsSubsystem::Get(this);
	const FDIRoomInWorld* In = R ? R->RoomOf(Room) : nullptr;
	if (!In || !Part) return false;
	// The first wire hook that takes it.
	for (int32 H = 0; H < int32(In->Room.Hooks.size()); ++H)
	{
		if (In->Room.Hooks[size_t(H)].Kind != DeadIronRooms::EHook::Wire) continue;
		if (Part->IsHung()) Part->HostDrop();
		FString Why;
		if (R->HostHang(Part, Room, H, Why)) return true;
		UE_LOG(LogDeadIron, Log, TEXT("rooms test: hook %d: %s"), H, *Why);
	}
	return false;
}

bool ADIRoomsTest::StartJob(EAct A)
{
	Act = A;
	DeadIronWorkshop::Job J;
	J.Act = A;
	if (A == EAct::Paint)
	{
		J.Colour = 4;
		J.Finish = "gloss";
	}
	Job = MakeUnique<FDISprayJob>();
	TArray<const AActor*> Ignore;
	Ignore.Add(Part);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (PC->GetPawn()) Ignore.Add(PC->GetPawn());
	Sweep = 0;
	Face = 0;
	bShot = false;
	return Job->Begin(GetWorld(), Part->MeshComponent(), Part->Kind(), Part->Part(), J, Ignore);
}

bool ADIRoomsTest::SweepJob(float Dt, const FString& Name)
{
	UDIRoomsSubsystem* R = UDIRoomsSubsystem::Get(this);
	FVector HookAt, Out;
	if (!R || !Part || !Job || !Job->Live() || !R->HookWorld(Part->HungRoom(), Part->HungHook(), HookAt, Out))
	{
		Fail(Name, TEXT("the job or the part went"));
		return false;
	}
	// Sweep across its face (the side towards the door) at the sweet spot, a pass a line, row by row.
	const bool bBlast = Act == EAct::Blast;
	const DeadIronWorkshop::Tool T = bBlast ? DeadIronWorkshop::Tool::Blaster() : DeadIronWorkshop::Tool::Gun();
	const double Near = DeadIronWorkshop::Spray::Near * T.NearScale / T.Band, Far = DeadIronWorkshop::Spray::Far * T.FarScale * T.Band;
	const double Dist = (Near + Far) * 0.5;
	const FBox B = Part->GetComponentsBoundingBox(true);
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
	const double HalfW = FMath::Abs(FVector::DotProduct(B.GetExtent(), FVector(FMath::Abs(Across.X), FMath::Abs(Across.Y), 0.0))) + 12.0;
	const double Lo = B.Min.Z - 8.0, Hi = B.Max.Z + 8.0;
	const double Row = bBlast ? 4.0 : 8.0, Speed = 120.0;
	const int32 Rows = FMath::Max(1, FMath::CeilToInt((Hi - Lo) / Row));
	const double LineTime = 2.0 * HalfW / Speed;
	Sweep += Dt;
	int32 Line = int32(Sweep / LineTime);
	if (Line >= Rows)
	{
		// That face done: turn it a quarter on its hook and go again.
		++Face;
		Sweep = 0;
		Line = 0;
		R->HostTurn(Part, 2);
	}
	const double U = FMath::Fmod(Sweep, LineTime) / LineTime;
	const double X = (Line % 2 == 0 ? -HalfW + 2.0 * HalfW * U : HalfW - 2.0 * HalfW * U);
	const FVector Mid(B.GetCenter().X, B.GetCenter().Y, 0.0);
	const FVector Target = Mid + Across * X + FVector(0, 0, Hi - Line * Row);
	const FVector Eye = Target + Out * Dist;
	const FVector Dir = -Out;
	Job->Step(Dt, Eye, Dir, true);
	R->NoteFiring(Eye, bBlast ? 2 : 1);
	// Its jet, drawn as everyone sees it.
	if (Fx)
	{
		FDIJetAim A;
		A.Nozzle = Eye;
		A.Dir = Dir;
		A.bFiring = true;
		A.bGrit = bBlast;
		A.Colour = Act == EAct::Paint ? FColor(30, 80, 160) : (bBlast ? FColor(200, 180, 140) : FColor(110, 112, 114));
		FVector At;
		A.bHit = Job->Hit(At);
		A.At = At;
		A.Normal = Out;
		Fx->Feed(A, Dt);
		MostStreaks = FMath::Max(MostStreaks, Fx->StreaksShown());
		MostPuffs = FMath::Max(MostPuffs, Fx->PuffsShown());
	}
	// Stand the player there, looking along the jet (the screenshots, and the frame rate as played).
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* P = PC->GetPawn()) P->SetActorLocation(Eye - Dir * 30.0 - FVector(0, 0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Dir.Rotation());
	}
	FrameSum += Dt;
	FrameWorst = FMath::Max(FrameWorst, double(Dt));
	++Frames;
	DustMost = FMath::Max(DustMost, R->DustAt(Eye));
	if (!bShot && Job->Covered() > 0.45f)
	{
		bShot = true;
		FScreenshotRequest::RequestScreenshot(bBlast ? TEXT("rooms_blast.png") : (Act == EAct::Prime ? TEXT("rooms_prime.png") : TEXT("rooms_paint.png")), false, false);
	}
	if (InStep > JobTimeout)
	{
		Fail(Name, FString::Printf(TEXT("%.0f%% covered after %.0f s and %d faces (needs %.0f%%)"), Job->Covered() * 100.f, InStep, Face, DeadIronWorkshop::Spray::Done * 100.f));
		return false;
	}
	if (!Job->Ready() || Face < 4) return false;
	// Done: the job's score through the host's rules, as the hands send it.
	DeadIronWorkshop::Job Result = Job->Result();
	Job->End();
	FString Why, Note, Text;
	if (!R->HostAdjustJob(Part->MeshComponent()->Bounds.Origin, Result, Why, Note))
	{
		Fail(Name, TEXT("the room refused it: ") + Why);
		return false;
	}
	if (!Result.bBooth)
	{
		Fail(Name, TEXT("not done as a booth's job: ") + Note);
		return false;
	}
	if (!Part->HostApplyJob(Result, Text))
	{
		Fail(Name, TEXT("it didn't go on: ") + Text);
		return false;
	}
	Pass(FString::Printf(TEXT("%s %.0f%% covered, quality %.2f, runs %.2f, %d faces, %.0f s: %s (%s)"), *Name, Job->Covered() * 100.f, Result.Quality, Result.Runs, Face, InStep, *Text, *Note));
	return true;
}

void ADIRoomsTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	InStep += DeltaSeconds;
	UDIRoomsSubsystem* R = UDIRoomsSubsystem::Get(this);
	switch (Step)
	{
	case 0:   // the level settled
		if (Age <= 12.0) return;
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
			for (const TCHAR* Id : {TEXT("blasting_room"), TEXT("paint_room")})
			{
				FString Say;
				U->HostGrant(Id, Say);   // (a shed upgrade: bought first, as a team would)
			}
		Next();
		return;
	case 1:   // both rooms
	{
		if (R)
			for (int32 I = 0; I < R->Num(); ++I)
			{
				const DeadIronRooms::ERoom K = R->RoomOf(I)->Room.Kind;
				if (K == DeadIronRooms::ERoom::Blast) BlastRoom = I;
				if (K == DeadIronRooms::ERoom::Paint) PaintRoom = I;
			}
		if (BlastRoom >= 0 && PaintRoom >= 0)
		{
			Pass(FString::Printf(TEXT("found the blast room and the paint room, %d and %d hooks"),
				int32(R->RoomOf(BlastRoom)->Room.Hooks.size()), int32(R->RoomOf(PaintRoom)->Room.Hooks.size())));
			Next();
		}
		else if (InStep > 20.0) Fail(TEXT("found"), TEXT("no DIRoomBlast / DIRoomPaint markers in the level (run Tools/shed/ue_shed.py) or no Data/Rooms/rooms.json"));
		return;
	}
	case 2:   // a rusty panel off the truck
	{
		const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this);
		UDITeardownComponent* T = nullptr;
		if (W)
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
				if (WT.IsValid() && WT->Reg()) T = WT.Get();
		if (!T && !bOrdered && UDIShedSubsystem::HasBoard(GetWorld()))
		{
			// A lonely shed: no truck stands in it, so order one at the noticeboard as a player does.
			bOrdered = true;
			FString Why;
			if (!UDIShedSubsystem::HostOrder(this, TEXT("ranger"), nullptr, &Why))
				{ UE_LOG(LogDeadIron, Warning, TEXT("rooms test: the noticeboard couldn't order the Ranger: %s"), *Why); }
			return;
		}
		if (!T)
		{
			if (InStep > 30.0) Fail(TEXT("part"), TEXT("no truck with a teardown in the level (and none ordered at the noticeboard)"));
			return;
		}
		const DeadIronWorkshop::Place* Best = nullptr;
		for (const DeadIronWorkshop::Place& Pl : T->Reg()->Places)
		{
			UStaticMeshComponent* C = T->MeshOf(FName(UTF8_TO_TCHAR(Pl.Id.c_str())));
			// (A panel: not her running gear, which is under her and hangs on her axles, nor a fitting under her bonnet.)
			if (Pl.bOpen || Pl.Id.rfind("shaft", 0) == 0 || Pl.Id.rfind("spring", 0) == 0 || Pl.Id.rfind("axle", 0) == 0) continue;
			if (!Pl.Paintable() || Pl.Mass > 30 || Pl.Mass < 4 || Pl.Wheel >= 0 || !C || !C->GetStaticMesh()) continue;
			if (!Best || Pl.Mass > Best->Mass) Best = &Pl;
		}
		if (!Best)
		{
			Fail(TEXT("part"), TEXT("no paintable panel of 4 to 30 kg on her"));
			return;
		}
		const FName Id(UTF8_TO_TCHAR(Best->Id.c_str()));
		UStaticMeshComponent* C = T->MeshOf(Id);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Part = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(C->GetComponentQuat(), C->GetComponentLocation() + FVector(0, 0, 50)), SP);
		if (!Part)
		{
			Fail(TEXT("part"), TEXT("couldn't spawn a loose part"));
			return;
		}
		DeadIronWorkshop::PartFinish F;
		F.Rust = 0.6;
		F.Grime = 0.4;
		Part->HostInit(T->Kind(), Id, C->GetStaticMesh(), float(Best->Mass), FDIPartFinish::FromSim(NAME_None, F));
		Pass(FString::Printf(TEXT("part: took the %s (%.0f kg, rust 0.6) off her"), *Part->Label(), Best->Mass));
		Next();
		return;
	}
	case 3:   // on the blast room's wire
		if (!HangIn(BlastRoom))
		{
			Fail(TEXT("hung"), TEXT("no hook on the blast room's wire took it"));
			return;
		}
		Pass(FString::Printf(TEXT("hung the %s on the blast room's wire (hook %d)"), *Part->Label(), Part->HungHook()));
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			Fx = GetWorld()->SpawnActor<ADIJetFx>(ADIJetFx::StaticClass(), FTransform::Identity, SP);
		}
		if (!StartJob(EAct::Blast))
		{
			Fail(TEXT("blasted"), TEXT("the spray job wouldn't start on it"));
			return;
		}
		FrameSum = FrameWorst = 0;
		Frames = 0;
		Next();
		return;
	case 4:   // blasted to bare metal
		if (!SweepJob(DeadIronSim::Clamp(DeltaSeconds, 1e-3, 0.05), TEXT("blasted"))) return;
		if (!Part->Finish().bBlasted || Part->Finish().Rust > 0.1f)
		{
			Fail(TEXT("blasted"), FString::Printf(TEXT("not bare metal after: rust %.2f"), Part->Finish().Rust));
			return;
		}
		if (MostStreaks < 50 || MostPuffs < 20) Fail(TEXT("jet"), FString::Printf(TEXT("the jet barely showed: %d streaks, %d puffs at most"), MostStreaks, MostPuffs));
		else Pass(FString::Printf(TEXT("jet drawn, up to %d grit streaks and %d dust puffs"), MostStreaks, MostPuffs));
		if (DustMost < 0.25) Fail(TEXT("dust"), FString::Printf(TEXT("the blast room's air stayed clear (%.2f)"), DustMost));
		else Pass(FString::Printf(TEXT("dust filled the blast room to %.2f"), DustMost));
		{
			const double Fps = Frames > 0 ? Frames / FMath::Max(FrameSum, 1e-3) : 0.0;
			if (Fps < 55.0) Fail(TEXT("fps"), FString::Printf(TEXT("%.1f fps while blasting (worst frame %.1f ms)"), Fps, FrameWorst * 1000.0));
			else Pass(FString::Printf(TEXT("fps %.1f while blasting, worst frame %.1f ms"), Fps, FrameWorst * 1000.0));
		}
		if (bDone) return;
		Next();
		return;
	case 5:   // to the paint room; no grit there
	{
		if (!HangIn(PaintRoom))
		{
			Fail(TEXT("moved"), TEXT("no hook on the paint room's wire took it"));
			return;
		}
		DeadIronWorkshop::Job G;
		G.Act = EAct::Blast;
		G.Quality = 0.9;
		FString Why, Note;
		if (R->HostAdjustJob(Part->MeshComponent()->Bounds.Origin, G, Why, Note))
		{
			Fail(TEXT("no-grit"), TEXT("the paint room let a blast job through"));
			return;
		}
		Pass(TEXT("moved it to the paint room; blasting there refused: ") + Why);
		if (!StartJob(EAct::Prime))
		{
			Fail(TEXT("primed"), TEXT("the primer job wouldn't start"));
			return;
		}
		Next();
		return;
	}
	case 6:   // primed
		if (!SweepJob(DeadIronSim::Clamp(DeltaSeconds, 1e-3, 0.05), TEXT("primed"))) return;
		if (!Part->Finish().bPrimerTop || Part->Finish().Primer <= 0.f)
		{
			Fail(TEXT("primed"), TEXT("no primer on it after"));
			return;
		}
		if (!StartJob(EAct::Paint))
		{
			Fail(TEXT("painted"), TEXT("the paint job wouldn't start"));
			return;
		}
		Next();
		return;
	case 7:   // painted
		if (!SweepJob(DeadIronSim::Clamp(DeltaSeconds, 1e-3, 0.05), TEXT("painted"))) return;
		if (Part->Finish().Colour != 4 || Part->Finish().PaintQ <= 0.f)
		{
			Fail(TEXT("painted"), FString::Printf(TEXT("colour %d, quality %.2f after"), Part->Finish().Colour, Part->Finish().PaintQ));
			return;
		}
		Pass(FString::Printf(TEXT("done: the %s blasted, primed and painted in the rooms, paint quality %.2f"), *Part->Label(), Part->Finish().PaintQ));
		bDone = true;
		UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
		return;
	default:
		return;
	}
}
