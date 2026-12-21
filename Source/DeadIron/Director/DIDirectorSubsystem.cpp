#include "Director/DIDirectorSubsystem.h"
#include "Async/Async.h"
#include "Loop/DIWindowSubsystem.h"

#include "Loop/DIEarnSubsystem.h"
#include "Loop/DILoopSubsystem.h"
#include "Map/DIMaps.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Director/DIDirectorTest.h"
#include "Director/EstateDirectorGround.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/CollisionProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Map/DIEstate.h"
#include "Map/DIFoliage.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Radio/DIRadioHands.h"
#include "Radio/DIDespatcher.h"
#include "Radio/DIRadioState.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Loop/Jobs.h"
#include "Sim/Recovery/Recovery.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"
#include "Shop/DIShopSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIDirector, Log, All);

namespace
{
FString Path(const TCHAR* Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel); }
std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
FString Un(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

// How near a truck someone must come for her to be found (the core's "found" goal says the same).
constexpr double FoundWithin = 35.0;
// A finished job's truck is taken away once nobody is this near (m).
constexpr double GoneWhenAway = 150.0;
// A wreck moved this far (m) from where it lay is the team's; one left there goes this long (s) after its contract.
constexpr double WreckMoved = 40.0;
constexpr double WreckKept = 3600.0;
// The tag a deal's truck answers to in the contract's goals, and the offer's seed.
FString TagOf(int32 N) { return FString::Printf(TEXT("dir-%d"), N); }
FString SeedOf(int32 N) { return FString::Printf(TEXT("dir:%d"), N); }

DeadIronContracts::Source ToContracts(DeadIronDirector::Source S)
{
	switch (S)
	{
	case DeadIronDirector::Source::CB: return DeadIronContracts::Source::CB;
	case DeadIronDirector::Source::Chance: return DeadIronContracts::Source::Chance;
	default: return DeadIronContracts::Source::Board;
	}
}

// Heard over the CB: a call-in to the shed's set, or (Source::Chance) Despatch passing a job on to a cab out on
// the estate (the person, 2026-12-15). Both are posted at once, found by their wedge, called back, taken on air.
bool OnAir(DeadIronDirector::Source S) { return S == DeadIronDirector::Source::CB || S == DeadIronDirector::Source::Chance; }

DeadIronContracts::Wedge ToContracts(const DeadIronRadio::Wedge& W)
{
	DeadIronContracts::Wedge O;
	O.FromX = W.FromX;
	O.FromZ = W.FromZ;
	O.BearingMin = W.BearingMin;
	O.BearingMax = W.BearingMax;
	O.DistMin = W.DistMin;
	O.DistMax = W.DistMax;
	return O;
}

// The contract's stage as the contracts' view has it; false if there is no such contract.
bool StageOf(const UDIContractSubsystem* C, int32 Id, DeadIronContracts::Stage& Out)
{
	const FDIContractView* V = C && Id > 0 ? C->Find(Id) : nullptr;
	if (!V) return false;
	Out = DeadIronContracts::Stage(V->Stage);
	return true;
}

bool IsOver(DeadIronContracts::Stage S)
{
	return S == DeadIronContracts::Stage::Done || S == DeadIronContracts::Stage::Lost || S == DeadIronContracts::Stage::Expired ||
		S == DeadIronContracts::Stage::Withdrawn;
}
} // namespace

UDIDirectorSubsystem* UDIDirectorSubsystem::Get(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIDirectorSubsystem>() : nullptr;
}

bool UDIDirectorSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIDirectorSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIDirectorSubsystem, STATGROUP_Tickables); }

void UDIDirectorSubsystem::RegisterSave()
{
	static bool bDone = false;
	if (bDone) return;
	bDone = true;
	UDISaveGames::RegisterSection(TEXT("director"),
		[](UWorld* W, TArray<uint8>& Out) {
			if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(W)) D->SaveTo(Out);
		},
		[](UWorld* W, const TArray<uint8>& In) {
			if (UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(W)) D->LoadFrom(In);
		});
}

// What the pool thread reads and prints (TryReady): nothing in it is touched by the game thread until it's done.
struct FDIPaperMapJob
{
	DeadIronDirector::Features F;
	DeadIronChart::Sheet Ground, Inked;
	DeadIronChart::Layers Layers;
	bool bLoaded = false;
	std::string Err;
	size_t Strokes = 0;
	double Ms = 0;
};

void UDIDirectorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterSave();
	// The print reads the estate's ground: never let the world go while it's running.
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddWeakLambda(this, [this](UWorld* W) {
		if (W == GetWorld()) WaitForMapJob();
	});
}

void UDIDirectorSubsystem::WaitForMapJob()
{
	if (MapJobDone.IsValid()) MapJobDone.Wait();
}

void UDIDirectorSubsystem::Deinitialize()
{
	WaitForMapJob();
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
	if (State.IsValid()) State->OnHeard.Remove(LineHeard);
	Line.Reset();
	GroundView.Reset();
	Super::Deinitialize();
}

double UDIDirectorSubsystem::Now() const
{
	// The contracts' clock: seconds of play, saved with the game.
	if (const UDIContractSubsystem* C = UDIContractSubsystem::Get(this)) return C->Now();
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

FString UDIDirectorSubsystem::TestRole()
{
	FString R;
	FParse::Value(FCommandLine::Get(), TEXT("DIDirectorTest="), R);
	return R.ToLower();
}

void UDIDirectorSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// (The check's guest gives up if the host's check never reaches it.)
	// (And quits if it loses the host after joining, rather than wait in the menu until the script kills it:
	// the 0.9.0 run's guest sat there 20 minutes after the host's check failed and quit.)
	static bool bGuestJoined = false;
	if (const UWorld* GW = GetWorld(); GW && GW->GetNetMode() != NM_Client && bGuestJoined && TestRole() == TEXT("guest"))
	{
		bGuestJoined = false;
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED director:guest-lost-host: the host went before the guest's steps were done (see the host's log)"));
		FPlatformMisc::RequestExit(false);
	}
	if (const UWorld* GW = GetWorld(); GW && GW->GetNetMode() == NM_Client && TestRole() == TEXT("guest"))
	{
		bGuestJoined = true;
		GuestWaited += DeltaTime;
		if (GuestWaited > 420.f && !TActorIterator<ADIDirectorTest>(GW))
		{
			GuestWaited = -1e9f;
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED director:guest-joined: no director check from the host after 7 minutes"));
			FPlatformMisc::RequestExit(false);
		}
	}
	if (!bReady)
	{
		Waited += DeltaTime;
		TryReady();
		return;
	}
	// Every machine: a CB set in each truck's cab as she comes.
	CabSetClock += DeltaTime;
	if (CabSetClock >= 1.f)
	{
		CabSetClock = 0.f;
		HangCabSets();
		ShowCabSets();
	}
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	if (!bHostBegun) HostBegin();
	if (Line) Line->Tick(DeltaTime, State.Get());
	// Every player's paper map and CB: on their controller, so it's with them on foot and in a seat.
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get())
			if (!UDIRadioHands::Of(PC))
			{
				UDIRadioHands* H = NewObject<UDIRadioHands>(PC, TEXT("RadioHands"));
				H->SetIsReplicated(true);
				PC->AddInstanceComponent(H);
				H->RegisterComponent();
			}
	StepClock += DeltaTime;
	if (StepClock >= 2.f)
	{
		StepClock = 0.f;
		HostStep();
	}
	// A truck fitting out in her condition: once her fixing has it, the next may be stood.
	if (Fitting.IsValid())
	{
		if (Fitting->FindComponentByClass<UDIFixComponent>()) Fitting = nullptr;
	}
	else if (!Queue.IsEmpty())
	{
		const FPending P = Queue[0];
		Queue.RemoveAt(0);
		Stand(P.D);
	}
}

void UDIDirectorSubsystem::TryReady()
{
	// The print running: finish it here once it's done.
	if (MapJob.IsValid())
	{
		if (MapJobDone.IsValid() && MapJobDone.IsReady()) FinishReady();
		return;
	}
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (!Estate || !Estate->Ground()) return;
	// The trees load a moment after the ground; a map without them goes on without (after 20 s).
	const ADIFoliage* Foliage = ADIFoliage::Find(this);
	const bool bTrees = Foliage && Foliage->Trees() && Foliage->Trees()->IsLoaded();
	if (!bTrees && Waited < 20.f) return;
	GroundView = MakeUnique<DeadIronDirector::FEstateDirectorGround>(*Estate->Ground(), bTrees ? Foliage->Trees() : nullptr);

	// The paper map's tuning.
	DeadIronChart::PrintTuning PT;
	DeadIronSim::Json RJ;
	if (DeadIronSim::Json::ParseFile(Std(Path(TEXT("Data/Radio/radio.json"))), RJ))
	{
		if (const DeadIronSim::Json* M = RJ.Get("map")) PT.Read(*M);
	}
	// Its grid: the pack's origin (estate_ground.json "origin", National Grid metres at sim 0, 0).
	GridFrame = DeadIronChart::Grid();
	{
		DeadIronSim::Json GJ;
		if (DeadIronSim::Json::ParseFile(Std(FDIMaps::DataFile(this, TEXT("estate_ground.json"))), GJ))
			if (const DeadIronSim::Json* O = GJ.Get("origin"); O && O->Num("e") > 0 && O->Num("n") > 0)
			{
				GridFrame.E0 = O->Num("e");
				GridFrame.N0 = O->Num("n");
				GridFrame.bReal = true;
			}
	}

	// On a pool thread (it took 3.3 s of the game thread in 0.21.0, freezing a joining guest): the current map's pack
	// (Docs/Map.md "Map packs": its features, its named landmarks if it has any), the sheet printed from the ground
	// (reads only: FEstateGround's heights, classes and dry softness), its top layers (Sim/Chart/MapLayers: ways,
	// burns, trails, walls, marks, read from the pack beside features.json) and a copy with them inked in for the wall map.
	const FString FeatPath = FDIMaps::DataFile(this, TEXT("features.json"));
	const std::string Feats = Std(FeatPath), Lands = Std(FDIMaps::ExtraFile(this, TEXT("landmarks"))), Pack = Std(FPaths::GetPath(FeatPath) + TEXT("/"));
	MapJob = MakeShared<FDIPaperMapJob>();
	const DeadIronDirector::IGround* G = GroundView.Get();
	MapJobDone = Async(EAsyncExecution::ThreadPool, [Job = MapJob, G, Feats, Lands, Pack, PT]() {
		const double T0 = FPlatformTime::Seconds();
		if (!Job->F.Load(Feats, Lands, &Job->Err)) return;
		Job->bLoaded = true;
		DeadIronDirector::FillHeights(*G, Job->F);
		const double Half = 5000.0;
		DeadIronChart::Print(*G, Job->F, -Half, -Half, 2 * Half, PT, Job->Ground);
		Job->Layers.Build(Job->F, Pack);
		Job->Inked = Job->Ground;
		std::vector<DeadIronChart::Stroke> Strokes;
		Job->Layers.Draw(DeadIronChart::SheetView(Job->Inked), Strokes);
		DeadIronChart::Ink(Strokes, Job->Inked);
		Job->Strokes = Strokes.size();
		Job->Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	});
}

void UDIDirectorSubsystem::FinishReady()
{
	const TSharedPtr<FDIPaperMapJob> Job = MapJob;
	MapJob.Reset();
	MapJobDone = TFuture<void>();
	if (!Job->bLoaded)
	{
		UE_LOG(LogDIDirector, Error, TEXT("The map's features did not load: %s. No director on this map."), *Un(Job->Err));
		bReady = true;
		bHostBegun = true;
		return;
	}
	Feat = std::move(Job->F);
	Printed = std::move(Job->Inked);
	Layered = std::move(Job->Layers);
	auto MakeTex = [](const DeadIronChart::Sheet& S) -> UTexture2D* {
		UTexture2D* T = UTexture2D::CreateTransient(S.Pixels, S.Pixels, PF_R8G8B8A8);
		if (!T) return nullptr;
		T->SRGB = true;
		T->Filter = TF_Trilinear;
		void* Mip = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Mip, S.Rgba.data(), S.Rgba.size());
		T->GetPlatformData()->Mips[0].BulkData.Unlock();
		T->UpdateResource();
		return T;
	};
	// The ground alone for the chart panel (it draws the layers sharp over it); the inked one for the wall map.
	GroundTex = MakeTex(Job->Ground);
	SheetTex = MakeTex(Printed);
	UE_LOG(LogDIDirector, Log, TEXT("The paper map's top layers: %d lines, %d marks, %d strokes on the wall map's sheet (read and printed in the background in %.0f ms)."),
		int32(Layered.Lines().size()), int32(Layered.Marks().size()), int32(Job->Strokes), Job->Ms);

	// The shed's set: on its shelf beside the noticeboard, on the same wall (Data/Radio/radio.json "set").
	DeadIronSim::Json RJ;
	DeadIronSim::Json::ParseFile(Std(Path(TEXT("Data/Radio/radio.json"))), RJ);
	PlaceShedSet(RJ);
	bReady = true;
	UE_LOG(LogDIDirector, Log, TEXT("The paper map is printed (%d px); %d landmarks; the shed's CB set %s."), Printed.Pixels, int32(Feat.Landmarks.size()),
		bHaveSet ? *ShedSet.ToCompactString() : TEXT("not found (no noticeboard yet)"));
	ReadCabSets();
}

bool UDIDirectorSubsystem::SetAt(FVector& Out) const
{
	if (!bHaveSet) return false;
	Out = ShedSet;
	return true;
}

bool UDIDirectorSubsystem::HasCabSets() const
{
	// Every truck comes with a working CB (the person, 2026-12-15: Despatch calls the cabs with jobs near them).
	// It was the "CB set for each truck" shed upgrade until then.
	return true;
}

void UDIDirectorSubsystem::ShowCabSets()
{
	const bool bOn = HasCabSets();
	if (UWorld* W = GetWorld())
		for (TActorIterator<ADITruck> It(W); It; ++It)
			for (UActorComponent* C : It->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("DICBSet")))
				if (UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C))
					if (M->IsVisible() != bOn) M->SetVisibility(bOn);
}

void UDIDirectorSubsystem::ApplyUpgrades()
{
	// The shed's radio and board upgrades (Docs/Upgrades.md), on the host's dealing and the CB's words.
	const UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this);
	const int32 V = U ? U->Version() : -1;
	if (V == UpgradesSeen) return;
	UpgradesSeen = V;
	auto Has = [U](const TCHAR* Id) { return U && U->Owns(Id); };
	DeadIronDirector::DealExtras X;
	// (The job blackboard's two more cards and the telephone's twice as often went with them, 2026-12-07: the
	// person, 2026-12-03, "Remove the blackboard upgrade", "Remove telephone line and bell upgrade".)
	if (Has(TEXT("base_cb"))) X.CBFar = 1.4;
	Dir.SetExtras(X);
	const bool bLoop = Has(TEXT("df_loop"));
	Radio.SetClear(bLoop ? 0.5 : Has(TEXT("base_cb")) ? 0.8 : 1.0, bLoop ? 0.5 : 1.0);
	UE_LOG(LogDIDirector, Log, TEXT("[DeadIron] director: upgrades: board %d at once, cards every %.0f s, CB reach x%.1f, wedges x%.2f"),
		Dir.Tuning().Open[int(DeadIronDirector::Source::Board)], Dir.Tuning().Every[int(DeadIronDirector::Source::Board)], Dir.Tuning().CBFar, Radio.WedgeClear());
}

bool UDIDirectorSubsystem::AtSet(const APawn* Pawn) const
{
	if (!Pawn) return false;
	if (Pawn->IsA<ADITruck>()) return HasCabSets();
	return bHaveSet && FVector::Dist(Pawn->GetActorLocation(), ShedSet) <= SetReach * 2.f;
}

float UDIDirectorSubsystem::WeakAt(const APawn* Pawn) const
{
	if (!Pawn || !Pawn->IsA<ADITruck>()) return 0.f;
	const DeadIronDirector::Point P = ToSim(Pawn->GetActorLocation());
	const double FromYard = DeadIronDirector::DistanceTo(P.X, P.Z, Feat.Yard.X, Feat.Yard.Z);
	return float(FMath::Clamp((FromYard - Radio.Tune().FromYardNear) / 6000.0, 0.0, 1.0));
}

bool UDIDirectorSubsystem::InCabAway(const APawn* Pawn) const
{
	if (!Pawn || !Pawn->IsA<ADITruck>() || !HasCabSets()) return false;
	const DeadIronDirector::Point P = ToSim(Pawn->GetActorLocation());
	return DeadIronDirector::DistanceTo(P.X, P.Z, Feat.Yard.X, Feat.Yard.Z) > Radio.Tune().FromYardNear;
}

// ---- the sets themselves (Docs/Director.md "The sets"): models from Tools/radio, on every machine ----

namespace
{
UStaticMesh* SetMesh(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Radio/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// Where a mesh's "Mount" socket sits in it (the set's origin, X its front, Z up).
FTransform MountOf(const UStaticMesh* M)
{
	const UStaticMeshSocket* S = M ? M->FindSocket(TEXT("Mount")) : nullptr;
	return S ? FTransform(S->RelativeRotation, S->RelativeLocation, S->RelativeScale) : FTransform::Identity;
}
} // namespace

const FName UDIDirectorSubsystem::SetSpotTag(TEXT("DICBSetSpot"));

void UDIDirectorSubsystem::PlaceShedSet(const DeadIronSim::Json& RadioJson)
{
	UWorld* W = GetWorld();
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	if (!W || !Shed) return;
	// The office desk's spot (the person, 2026-12-09: "an office table with a seat at it / On the table should
	// be ... The CB radio"): a marker in Data/Shed/layout.json on the desk's top at the wall, its +y out into
	// the room. The set stands there; with no spot (an old level) it goes by the noticeboard as before.
	auto Spawn = [this, W](const FVector& Mount, const FVector& Front)
	{
		const FVector Up = FVector::UpVector;
		const FTransform MountT(FRotationMatrix::MakeFromXZ(Front, Up).ToQuat(), Mount);
		// Where a player stands to use it: in front of it, about chest high.
		ShedSet = Mount + Front * 90.f - Up * 35.f;
		ShedFront = Front;
		bHaveSet = true;
		UStaticMesh* M = SetMesh(TEXT("SM_CBShed"));
		if (!M)
		{
			UE_LOG(LogDIDirector, Error, TEXT("[DeadIron] radio: /Game/Radio/SM_CBShed is missing (Tools/radio/ue_import_radio.py): no set on the shed's desk."));
			return;
		}
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		AActor* A = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		if (!A) return;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A, TEXT("CBSet"));
		C->SetStaticMesh(M);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		A->SetRootComponent(C);
		A->AddInstanceComponent(C);
		C->RegisterComponent();
		A->SetActorTransform(MountOf(M).Inverse() * MountT);
		A->Tags.Add(TEXT("DICBSet"));
		ShedSetActor = A;
	};
	for (TActorIterator<AActor> It(W); It; ++It)
		if (It->ActorHasTag(SetSpotTag))
		{
			FVector Front = It->GetActorRightVector();
			Front.Z = 0.f;
			if (!Front.Normalize()) continue;
			Spawn(It->GetActorLocation(), Front);
			return;
		}
	double Along = 0.90, Down = 0.70;
	if (const DeadIronSim::Json* S = RadioJson.Get("set"))
	{
		Along = S->Num("along", Along);
		Down = S->Num("down", Down);
	}
	for (const TWeakObjectPtr<AActor>& B : Shed->Boards())
	{
		if (!B.IsValid()) continue;
		const UStaticMeshComponent* Board = B->FindComponentByClass<UStaticMeshComponent>();
		if (!Board || !Board->GetStaticMesh()) continue;
		// The board's thin way (out of the wall), and which side of it the wall is: a short look each way.
		const FBox LB = Board->GetStaticMesh()->GetBoundingBox();
		const FTransform& BT = Board->GetComponentTransform();
		const FVector Ext = LB.GetExtent() * BT.GetScale3D().GetAbs();
		const FVector LocalN = Ext.X < Ext.Y ? (Ext.X < Ext.Z ? FVector::XAxisVector : FVector::ZAxisVector) : (Ext.Y < Ext.Z ? FVector::YAxisVector : FVector::ZAxisVector);
		FVector N = BT.TransformVectorNoScale(LocalN);
		N.Z = 0.f;
		if (!N.Normalize()) continue;
		const FVector Mid = BT.TransformPosition(LB.GetCenter());
		FCollisionQueryParams Q(TEXT("DICBSetWall"), false, B.Get());
		auto WallBehind = [&](const FVector& Dir, FHitResult& Hit) { return W->LineTraceSingleByChannel(Hit, Mid, Mid + Dir * 25.f, ECC_Visibility, Q); };
		FHitResult HitA, HitB;
		const bool bA = WallBehind(N, HitA), bB = WallBehind(-N, HitB);
		FVector Front = N;
		FVector Wall = Mid - N * 2.5f;
		if (bA && (!bB || HitA.Distance < HitB.Distance))
		{
			Front = -N;
			Wall = HitA.ImpactPoint;
		}
		else if (bB)
			Wall = HitB.ImpactPoint;
		const FVector Up = FVector::UpVector;
		const FVector Side = FVector::CrossProduct(Front, Up);
		Spawn(FVector(Wall.X, Wall.Y, Mid.Z) + Side * float(Along * 100.0) - Up * float(Down * 100.0), Front);
		return;
	}
}

void UDIDirectorSubsystem::ReadCabSets()
{
	CabSets.Reset();
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Std(Path(TEXT("Data/Radio/cab_sets.json"))), J)) return;
	if (const DeadIronSim::Json* K = J.Get("kinds"))
		for (const auto& KV : K->O)
		{
			const DeadIronSim::Json* At = KV.second.Get("mount");
			if (!At || At->Size() < 3) continue;
			FCabSet S;
			S.Mount = DeadIronSim::V3(At->At(0), At->At(1), At->At(2));
			S.Yaw = KV.second.Num("yaw", 0.0);
			CabSets.Add(FName(Un(KV.first)), S);
		}
}

void UDIDirectorSubsystem::HangCabSets()
{
	UWorld* W = GetWorld();
	if (!W || CabSets.IsEmpty()) return;
	UStaticMesh* M = nullptr;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		ADITruck* T = *It;
		if (!T || !T->Sim() || !T->Seat() || !T->GetRootComponent()) continue;
		if (T->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("DICBSet")).Num() > 0) continue;
		const FCabSet* S = CabSets.Find(FName(*T->Kind.ToString().ToLower()));
		if (!S) continue;
		if (!M) M = SetMesh(TEXT("SM_CBCab"));
		if (!M)
		{
			if (!bWarnedCabSet) { UE_LOG(LogDIDirector, Error, TEXT("[DeadIron] radio: /Game/Radio/SM_CBCab is missing (Tools/radio/ue_import_radio.py): no sets in the cabs.")); }
			bWarnedCabSet = true;
			return;
		}
		// Her design frame about her centre of mass is her root's (as her driver's eye is: ADITruck::ApplyView).
		const double A = FMath::DegreesToRadians(S->Yaw);
		const FVector Front = DITruckFrame::DirToUnreal(DeadIronSim::V3(-FMath::Sin(A), 0.0, FMath::Cos(A)));
		const FTransform MountT(FRotationMatrix::MakeFromXZ(Front, FVector::UpVector).ToQuat(), DITruckFrame::ToUnreal(S->Mount - T->Sim()->Kit().Com));
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T, TEXT("CBSet"));
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->ComponentTags.Add(TEXT("DICBSet"));
		C->SetupAttachment(T->GetRootComponent());
		C->SetRelativeTransform(MountOf(M).Inverse() * MountT);
		T->AddInstanceComponent(C);
		C->RegisterComponent();
	}
}

bool UDIDirectorSubsystem::HasSets(const ADITruck* T, FString& Why) const
{
	const AActor* A = ShedSetActor.Get();
	const UStaticMeshComponent* C = A ? A->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!C || !C->GetStaticMesh())
	{
		Why = TEXT("no CB set on the shed's wall (is /Game/Radio/SM_CBShed imported?)");
		return false;
	}
	if (T)
	{
		TArray<UActorComponent*> In = T->GetComponentsByTag(UStaticMeshComponent::StaticClass(), TEXT("DICBSet"));
		const UStaticMeshComponent* CC = In.Num() ? Cast<UStaticMeshComponent>(In[0]) : nullptr;
		if (!CC || !CC->GetStaticMesh())
		{
			// Which of HangCabSets' needs is missing, so a failed check says what to fix.
			const FName Kind(*T->Kind.ToString().ToLower());
			const TCHAR* Because = CabSets.IsEmpty() ? TEXT("Data/Radio/cab_sets.json wasn't read")
				: !CabSets.Contains(Kind) ? TEXT("her kind isn't in Data/Radio/cab_sets.json")
				: !T->Sim() || !T->Seat() || !T->GetRootComponent() ? TEXT("she has no sim or cab seat yet")
				: !SetMesh(TEXT("SM_CBCab")) ? TEXT("/Game/Radio/SM_CBCab didn't load (imported and cooked?)")
				: CC ? TEXT("her set has no mesh")
				: TEXT("not hung yet");
			Why = FString::Printf(TEXT("no CB set under the %s's dash: %s"), *T->Kind.ToString(), Because);
			return false;
		}
	}
	return true;
}

void UDIDirectorSubsystem::Players(std::vector<DeadIronDirector::Point>& Out) const
{
	Out.clear();
	UWorld* W = GetWorld();
	if (!W) return;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (const APlayerController* PC = It->Get())
			if (const APawn* P = PC->GetPawn()) Out.push_back(ToSim(P->GetActorLocation()));
}

void UDIDirectorSubsystem::CabsAway(std::vector<DeadIronDirector::Point>& Out) const
{
	Out.clear();
	UWorld* W = GetWorld();
	if (!W) return;
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (const APlayerController* PC = It->Get())
			if (const APawn* P = PC->GetPawn(); P && InCabAway(P)) Out.push_back(ToSim(P->GetActorLocation()));
}

void UDIDirectorSubsystem::HostBegin()
{
	bHostBegun = true;
	std::string Err;
	if (!Dir.Load(Std(Path(TEXT("Data/Director/director.json"))), &Err) || !Radio.Load(Std(Path(TEXT("Data/Radio/radio.json"))), Std(Path(TEXT("Data/Radio/lines.json"))), &Err))
	{
		UE_LOG(LogDIDirector, Error, TEXT("The director's data did not load: %s"), *Un(Err));
		return;
	}
	if (!Despatch.Load(Std(Path(TEXT("Data/Radio/despatcher.json"))), &Err))
	{
		UE_LOG(LogDIDirector, Warning, TEXT("The despatcher's words did not load: %s. The CB's talk key says nothing back."), *Un(Err));
	}
	std::vector<DeadIronDirector::Site> Pool = DeadIronDirector::FindSites(*GroundView, Feat, Dir.PlaceTuning());
	// The game's seed: the save's, else -DISeed= (a run replayed), else new.
	uint32 Seed = 0;
	DeadIronSim::Json Saved;
	const bool bSaved = bLoaded && DeadIronSim::Json::Parse(Std(SavedText), Saved) && Saved.IsObject();
	if (bSaved) Seed = uint32(Saved.Num("seed"));
	else
	{
		int32 S = 0;
		Seed = FParse::Value(FCommandLine::Get(), TEXT("DISeed="), S) ? uint32(S) : uint32(FDateTime::Now().GetTicks() & 0x7fffffff);
	}
	const size_t NPool = Pool.size();
	Dir.Begin(Seed, std::move(Pool), Feat.Yard);
	if (UWorld* W = GetWorld())
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		State = W->SpawnActor<ADIRadioState>(ADIRadioState::StaticClass(), FTransform::Identity, P);
		// The team's line to Despatch, on this host (its keys): every call heard is spoken to every set.
		Line = MakeUnique<FDIDespatcher>(this);
		if (TestRole() == TEXT("host")) W->SpawnActor<ADIDirectorTest>(ADIDirectorTest::StaticClass(), FTransform::Identity, P);
	}
	if (bSaved && Dir.Restore(Std(SavedText)))
	{
		// A loaded game: its calls back on the radio, its live jobs' trucks stood again where they were dealt.
		for (const FDIRadioCall& C : SavedCalls)
			if (State.IsValid()) State->HostHear(C);
		for (const DeadIronDirector::Deal& D : Dir.All())
			if (!D.bEnded)
			{
				FLive& L = Lives.FindOrAdd(D.N);
				for (const FDIRadioCall& C : SavedCalls)
					if (C.Deal == D.N)
					{
						if (C.Clue > 0) L.CallBacks = FMath::Max(L.CallBacks, C.Clue);
						if (C.Clue < 0) L.Bearings.Add({C.W.FromX, C.W.FromZ});
					}
				Queue.Add({D});
			}
	}
	SavedCalls.Reset();
	// (After a loaded game's calls are back on the radio: those aren't news.)
	if (State.IsValid()) LineHeard = State->OnHeard.AddLambda([this](const FDIRadioCall& C) { if (Line) Line->Call(C); });
	UE_LOG(LogDIDirector, Log, TEXT("The director begins: seed %u, %d places, %d deals%s."), Seed, int32(NPool), int32(Dir.All().size()), bSaved ? TEXT(" (a loaded game)") : TEXT(""));
}

DeadIronRadio::Call UDIDirectorSubsystem::FirstCall(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const
{
	const DeadIronDirector::Point From = Dir.FromOf(D);
	DeadIronRadio::Call C = Radio.First(D, S, Feat, From, GroundView ? GroundView->Height(From.X, From.Z) : 0.0, D.bHeardAway);
	// (A wreck's weather window, in the caller's words: Docs/Loop.md "Weather windows".)
	if (const UDIWindowSubsystem* Win = UDIWindowSubsystem::Get(this))
	{
		const FString CallerText = Win->CallerLine(D, S);
		if (!CallerText.IsEmpty()) C.Text += " " + Std(CallerText);
	}
	return C;
}

double UDIDirectorSubsystem::FoundFor(const DeadIronDirector::Deal& D) const
{
	if (D.Lie.empty()) return FoundWithin;
	const UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
	return Wr ? Wr->FoundWithin(Un(D.Lie)) : FoundWithin;
}

void UDIDirectorSubsystem::WayOut(const DeadIronDirector::Site& S, double& OutX, double& OutZ) const
{
	// From her to the nearest point of the way she is by.
	OutX = 0;
	OutZ = -1;
	if (S.Way < 0 || S.Way >= int32(Feat.Ways.size())) return;
	const std::vector<DeadIronDirector::Point>& Pts = Feat.Ways[size_t(S.Way)].Pts;
	double Best = 1e18, Bx = S.X, Bz = S.Z;
	for (size_t I = 1; I < Pts.size(); ++I)
	{
		const double Ax = Pts[I - 1].X, Az = Pts[I - 1].Z, Dx = Pts[I].X - Ax, Dz = Pts[I].Z - Az;
		const double L2 = Dx * Dx + Dz * Dz;
		const double F = L2 > 0 ? FMath::Clamp(((S.X - Ax) * Dx + (S.Z - Az) * Dz) / L2, 0.0, 1.0) : 0.0;
		const double Px = Ax + Dx * F, Pz = Az + Dz * F;
		const double Dd = (Px - S.X) * (Px - S.X) + (Pz - S.Z) * (Pz - S.Z);
		if (Dd < Best)
		{
			Best = Dd;
			Bx = Px;
			Bz = Pz;
		}
	}
	const double Len = FMath::Sqrt((Bx - S.X) * (Bx - S.X) + (Bz - S.Z) * (Bz - S.Z));
	if (Len < 0.5) return;
	OutX = (Bx - S.X) / Len;
	OutZ = (Bz - S.Z) / Len;
}

bool UDIDirectorSubsystem::NearestWay(double X, double Z, double& OutX, double& OutZ) const
{
	double Best = 1e18;
	for (const auto& W : Feat.Ways)
		for (size_t I = 1; I < W.Pts.size(); ++I)
		{
			const double Ax = W.Pts[I - 1].X, Az = W.Pts[I - 1].Z, Dx = W.Pts[I].X - Ax, Dz = W.Pts[I].Z - Az;
			const double L2 = Dx * Dx + Dz * Dz;
			const double F = L2 > 0 ? FMath::Clamp(((X - Ax) * Dx + (Z - Az) * Dz) / L2, 0.0, 1.0) : 0.0;
			const double Px = Ax + Dx * F, Pz = Az + Dz * F;
			const double Dd = (Px - X) * (Px - X) + (Pz - Z) * (Pz - Z);
			if (Dd < Best)
			{
				Best = Dd;
				OutX = Px;
				OutZ = Pz;
			}
		}
	return Best < 1e17;
}

FString UDIDirectorSubsystem::PlaceName(const DeadIronDirector::Site& S) const
{
	// The nearest named thing, and which way she is from it: "south-west of the quarry".
	const DeadIronDirector::Landmark* Best = nullptr;
	double BestD = 1e18;
	for (const DeadIronDirector::Landmark& L : Feat.Landmarks)
	{
		if (L.Kind == "road" || L.Name.empty()) continue;
		const double D = DeadIronDirector::DistanceTo(L.X, L.Z, S.X, S.Z);
		if (D < BestD)
		{
			BestD = D;
			Best = &L;
		}
	}
	if (!Best) return TEXT("out on the estate");
	if (BestD < 120) return FString::Printf(TEXT("by %s"), *Un(Best->Name));
	return FString::Printf(TEXT("%s, %s of %s"), *Un(DeadIronRadio::Roughly(BestD)), *Un(DeadIronRadio::Compass(DeadIronDirector::BearingTo(Best->X, Best->Z, S.X, S.Z))),
		*Un(Best->Name));
}

FDIRadioCall UDIDirectorSubsystem::ToRep(const DeadIronDirector::Deal& D, const DeadIronRadio::Call& C, int32 Contract) const
{
	FDIRadioCall R;
	R.Deal = D.N;
	R.Contract = Contract;
	R.Caller = Un(C.Caller);
	R.Text = Un(C.Text);
	R.Title = Un(C.Title);
	R.W.FromX = float(C.W.FromX);
	R.W.FromZ = float(C.W.FromZ);
	R.W.BearingMin = float(C.W.BearingMin);
	R.W.BearingMax = float(C.W.BearingMax);
	R.W.DistMin = float(C.W.DistMin);
	R.W.DistMax = float(C.W.DistMax);
	R.Clue = C.Clue;
	R.bDespatch = C.bDespatch;
	R.Heard = float(Now() / 3600.0);
	return R;
}

void UDIDirectorSubsystem::Stand(const DeadIronDirector::Deal& D)
{
	const DeadIronDirector::Site* S = Dir.SiteOf(D);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIFixSubsystem* Fix = UDIFixSubsystem::Get(this);
	if (!S || !Trucks || !GroundView) return;
	auto OnGround = [this](double X, double Z) { return DITruckFrame::ToUnreal(DeadIronSim::V3(X, GroundView->Height(X, Z), Z)); };
	// A wreck in a barn faces out of it, toward the track (its way out: Docs/Wreck.md).
	double OutX = 0, OutZ = -1;
	WayOut(*S, OutX, OutZ);
	const float Yaw = D.Lie == "barn" ? float(FMath::RadiansToDegrees(FMath::Atan2(OutZ, OutX))) : UDIRecoverySubsystem::UnrealYaw(S->Yaw);
	ADITruck* T = Trucks->Spawn(FName(Un(D.Kind)), OnGround(S->X, S->Z), Yaw);
	if (!T)
	{
		UE_LOG(LogDIDirector, Warning, TEXT("Deal %d (%s): her truck could not be stood at %.0f, %.0f."), D.N, *Un(D.Type), S->X, S->Z);
		Dir.Ended(D.N, Now());
		return;
	}
	// Her condition is dealt now, on her alone. (It used to be set as the fixing's NextCondition until she
	// was fitted out a tick later: a truck ordered from the noticeboard in that tick came with this deal's
	// faults, the 0.6.0 start check's "waterInFilter" on a new game's Ranger.)
	if (Fix) Fix->HostFitOutAs(T, D.Condition.empty() ? FString(TEXT("healthy")) : Un(D.Condition));
	// (V3 M9) A rumoured wreck's lie and luck, before her first tick deals her: the Surveyor III gets a wreck story's faults.
	if (!D.Lie.empty())
		if (UDIFixComponent* FC = T->FindComponentByClass<UDIFixComponent>())
		{
			FC->WreckLie = Un(D.Lie);
			FC->WreckLuck = D.Luck;
		}
	Fitting = T;
	// A rumoured wreck: old, and lying as dealt (a barn over it, in sections, burnt, flooded, buried).
	if (!D.Lie.empty())
		if (UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this)) Wr->HostMake(T, D.N, Un(D.Lie), D.Luck, OutX, OutZ);
	// Her CB set at once, not on the next second's round (the director check looks for it as soon as she's heard).
	HangCabSets();
	if (!D.Job.empty())
		if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
		{
			const DeadIronSim::EJob Job = D.Job == "edge" ? DeadIronSim::EJob::OverTheEdge : D.Job == "hill" ? DeadIronSim::EJob::DeadOnHill : DeadIronSim::EJob::Bogged;
			R->MakeJob(T, Job, OnGround(S->GoalX, S->GoalZ), float(S->GoalR * 100.0), Un(Radio.CallerOf(D)));
		}
	if (UDIContractSubsystem* C = UDIContractSubsystem::Get(this)) C->HostTagTruck(T, TagOf(D.N));
	FLive& L = Lives.FindOrAdd(D.N);
	L.Truck = T;
	UE_LOG(LogDIDirector, Log, TEXT("Deal %d: %s (%s) %s %s at %.0f, %.0f (%s), %.0f m from the yard."), D.N, *Un(D.Type), *Un(DeadIronDirector::SourceName(D.From)),
		*Un(D.Kind), *Un(D.Condition.empty() ? D.Job : D.Condition), S->X, S->Z, *Un(DeadIronDirector::SpotName(S->Kind)), S->FromYard);
	// Posted now (a loaded game's are posted already).
	if (D.Contract == 0) Post(D, T);
}

void UDIDirectorSubsystem::Post(const DeadIronDirector::Deal& D, ADITruck* T)
{
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	const DeadIronDirector::Site* S = Dir.SiteOf(D);
	const DeadIronDirector::TypeRule* R = Dir.Rule(D.Type);
	if (!C || !S || !R) return;
	DeadIronContracts::Offer O;
	if (const DeadIronContracts::TypeDef* TD = DeadIronContracts::FindType(C->Types(), D.Type))
	{
		O = DeadIronContracts::FromType(*TD, ToContracts(D.From));
		// (Parts the customer pays for at book price, from the parts book's list prices: Docs/Contracts.md.)
		if (!TD->PartsPlaces.empty()) O.Parts = UDIShopSubsystem::Catalogue().ListTotal(TD->PartsKind, TD->PartsPlaces);
	}
	else
	{
		O.Type = D.Type;
		O.From = ToContracts(D.From);
		O.Tier = R->Tier;
	}
	O.Caller = Radio.CallerOf(D);
	O.X = S->X;
	O.Z = S->Z;
	O.Seed = Std(SeedOf(D.N));
	const std::string Who = Std(TagOf(D.N));
	if (OnAir(D.From)) O.Goals.push_back({"found", Who, 0, 0, FoundFor(D), ""});
	for (const std::string& G : R->Goals)
	{
		DeadIronContracts::Goal Gl;
		Gl.Kind = G;
		Gl.Who = Who;
		// ("custom:<key>": a goal another system answers, UDIContractSubsystem::SetCustomFacts; the Scout's
		// diesel conversion's "custom:dieselConverted", Docs/DieselConversion.md.)
		if (G.rfind("custom:", 0) == 0)
		{
			Gl.Kind = "custom";
			Gl.Arg = G.substr(7);
		}
		if (G == "at")
		{
			Gl.X = S->GoalX;
			Gl.Z = S->GoalZ;
			Gl.R = S->GoalR;
		}
		O.Goals.push_back(Gl);
	}
	const DeadIronContracts::Offer Base = O;
	if (OnAir(D.From))
	{
		const DeadIronRadio::Call Call = FirstCall(D, *S);
		O.bHasWedge = true;
		O.Where = ToContracts(Call.W);
		O.Brief = Call.Text;
		O.Title = (O.Title.empty() ? D.Type : O.Title) + ": " + Call.Title;
		O.PlaceName.clear();
	}
	else
	{
		O.PlaceName = Std(PlaceName(*S));
		O.Brief = "\"" + Radio.Clues(D, *S, Feat).front() + "\" " + O.Caller + ", " + O.PlaceName + ".";
	}
	// (Closing the game loop L1, Docs/Loop.md) What it asks of the truck that does it: the type's own needs
	// (a low loader's deck) and its harder form's (a deep pull out's big winch), with more pay for the harder
	// form and the card's words for each. A run of standing work takes its arrangement's title and pay.
	DeadIronLoop::ApplyVariant(O, R->Needs, 1.0, R->Words);
	if (const DeadIronDirector::Variant* V = Dir.VariantOf(D)) DeadIronLoop::ApplyVariant(O, V->Needs, V->PayBy, V->Words);
	if (!D.For.empty())
		if (const UDIEarnSubsystem* E = UDIEarnSubsystem::Get(this)) E->HostShapeRun(Un(D.For), O);
	// (The hands-off check deals what it needs whatever the team's reputation has opened; standing work is agreed.)
	const int32 Id = C->HostPost(O, !TestRole().IsEmpty() || !D.For.empty());
	if (Id <= 0)
	{
		UE_LOG(LogDIDirector, Warning, TEXT("Deal %d (%s) was refused by the contracts (its tier is shut?)."), D.N, *Un(D.Type));
		Dir.Ended(D.N, Now());
		return;
	}
	Dir.Posted(D.N, Id);
	FLive& L = Lives.FindOrAdd(D.N);
	L.BasePay = O.Pay;
	if (OnAir(D.From)) HearFirst(D);
	(void)T;
	(void)Base;
}

void UDIDirectorSubsystem::HearFirst(const DeadIronDirector::Deal& D)
{
	const DeadIronDirector::Site* S = Dir.SiteOf(D);
	if (!S || !State.IsValid()) return;
	const DeadIronDirector::Deal* Now_ = Dir.Find(D.N);
	const DeadIronRadio::Call C = FirstCall(Now_ ? *Now_ : D, *S);
	State->HostHear(ToRep(D, C, Now_ ? Now_->Contract : 0));
}

void UDIDirectorSubsystem::HostStep()
{
	if (!GroundView || Dir.Pool().empty()) return;
	const double T = Now();
	std::vector<DeadIronDirector::Point> Ps;
	Players(Ps);
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	const int32 Tier = C ? C->TierOpen() : 1;
	ApplyUpgrades();
	// (L1) What the team's trucks can do, so the dealing leans to work they can take, and whether snow lies.
	Dir.SetFleetCan([this](const std::vector<std::string>& Needs) {
		const UDIEarnSubsystem* E = UDIEarnSubsystem::Get(this);
		return E && E->FleetCan(Needs);
	});
	Dir.SetSnowLying(UDIEarnSubsystem::SnowLies(this));

	// (The director's check deals its own, one at a time.) A cab's call-in only for someone driving out on the estate.
	std::vector<DeadIronDirector::Point> Cabs;
	CabsAway(Cabs);
	if (TestRole().IsEmpty())
		for (const DeadIronDirector::Deal& D : Dir.Step(T, Ps, Tier, &Cabs)) Queue.Add({D});

	for (TPair<int32, FLive>& KV : Lives)
	{
		const DeadIronDirector::Deal* D = Dir.Find(KV.Key);
		FLive& L = KV.Value;
		if (!D) continue;
		const FVector At = L.Truck.IsValid() ? L.Truck->GetActorLocation() : FVector::ZeroVector;
		// Found: someone has come to her.
		if (L.Truck.IsValid() && !L.bFound)
			for (const DeadIronDirector::Point& P : Ps)
				if (DeadIronDirector::DistanceTo(P.X, P.Z, At.X / 100.0, At.Y / 100.0) < FoundFor(*D)) L.bFound = true;
		DeadIronContracts::Stage St;
		// Over: tell the director; her truck goes once nobody is near (her owner drives her off).
		if (!L.bEnded && D->Contract > 0 && StageOf(C, D->Contract, St) && IsOver(St))
		{
			L.bEnded = true;
			Dir.Ended(D->N, T);
			UE_LOG(LogDIDirector, Log, TEXT("Deal %d's contract %d is over (%s)."), D->N, D->Contract, *Un(DeadIronContracts::Name(St)));
		}
	}
	// Trucks of ended deals, once nobody is near and nobody is in her.
	TArray<int32> Gone;
	for (TPair<int32, FLive>& KV : Lives)
	{
		FLive& L = KV.Value;
		if (!L.bEnded) continue;
		if (!L.Truck.IsValid())
		{
			Gone.Add(KV.Key);
			continue;
		}
		const DeadIronDirector::Point Her = ToSim(L.Truck->GetActorLocation());
		bool bNear = L.Truck->GetController() != nullptr;
		// A wreck is the team's salvage once its contract is over: it stays while they fetch the kit to take
		// it home or strip it. Moved off its place it is theirs for good (no longer the director's); left where
		// it lay it goes only an hour of play after, once nobody is near.
		if (const DeadIronDirector::Deal* WD = Dir.Find(KV.Key); WD && !WD->Lie.empty())
		{
			const DeadIronDirector::Site* WS = Dir.SiteOf(*WD);
			if (WS && DeadIronDirector::DistanceTo(WS->X, WS->Z, Her.X, Her.Z) > WreckMoved)
			{
				// (Game loop L0: theirs for good is the team's own truck, kept in saves and sold from the F2
				// sheet like any other, its history saying it was recovered as a wreck and how it lay.)
				if (UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this)) Shed->HostAdopt(L.Truck.Get());
				else L.Truck->Tags.AddUnique(ADITruck::OwnedTag);
				UDILoopSubsystem::HostBecame(L.Truck.Get(), DeadIronLoop::EOrigin::Wreck, TEXT("wreck"), UTF8_TO_TCHAR(WD->Lie.c_str()));
				Gone.Add(KV.Key);
				continue;
			}
			if (T - WD->EndedAt < WreckKept) bNear = true;
		}
		for (const DeadIronDirector::Point& P : Ps)
			if (DeadIronDirector::DistanceTo(P.X, P.Z, Her.X, Her.Z) < GoneWhenAway) bNear = true;
		if (bNear) continue;
		L.Truck->Destroy();
		Gone.Add(KV.Key);
	}
	for (const int32 N : Gone)
	{
		if (UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this)) Wr->HostForget(N);
		Lives.Remove(N);
		if (State.IsValid()) State->HostForget(N);
	}
	Publish();
}

void UDIDirectorSubsystem::Publish()
{
	if (!State.IsValid()) return;
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	TArray<FDIRadioJob> Jobs;
	for (const DeadIronDirector::Deal& D : Dir.All())
	{
		if (D.bEnded || D.Contract == 0) continue;
		const DeadIronDirector::Site* S = Dir.SiteOf(D);
		const FLive* L = Lives.Find(D.N);
		if (!S) continue;
		FDIRadioJob J;
		J.Deal = D.N;
		J.Contract = D.Contract;
		J.Source = uint8(D.From);
		J.Type = Un(D.Type);
		J.Title = Un(Radio.CallerOf(D));
		J.Place = OnAir(D.From) ? FString() : PlaceName(*S);
		J.bPlaceKnown = !OnAir(D.From) || (L && L->bFound);
		if (J.bPlaceKnown)
		{
			J.X = float(S->X);
			J.Z = float(S->Z);
		}
		DeadIronContracts::Stage St;
		J.bTaken = StageOf(C, D.Contract, St) && St != DeadIronContracts::Stage::Offered;
		J.CallBacks = L ? L->CallBacks : 0;
		J.Bearings = L ? L->Bearings.Num() : 0;
		J.Pay = L ? Radio.PayAfter(L->BasePay, L->CallBacks) : 0;
		if (!D.Lie.empty() && L && L->Truck.IsValid())
			if (UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this)) J.Survey = Wr->HostShortLine(L->Truck.Get());
		Jobs.Add(J);
	}
	State->HostSetJobs(Jobs);
}

bool UDIDirectorSubsystem::HostDespatch(APawn* By, const FString& Question, bool bCaller, FString& System, FString& Turn, FString& SheetText, FString& Scripted, FString& Caller, float& Weak)
{
	System.Reset();
	Caller.Reset();
	Turn.Reset();
	SheetText.Reset();
	Weak = 0.f;
	if (!AtSet(By) || !By)
	{
		Scripted = TEXT("The CB is in the shed, and in every cab.");
		return false;
	}
	const std::string Q = Despatch.Tidy(Std(Question));
	// Their newest taken job, else the newest call-in still live.
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	const DeadIronDirector::Deal* Pick = nullptr;
	for (int32 Pass = 0; Pass < 2 && !Pick; ++Pass)
		for (auto It = Dir.All().rbegin(); It != Dir.All().rend(); ++It)
		{
			if (It->bEnded || It->Contract == 0 || !Dir.SiteOf(*It)) continue;
			DeadIronContracts::Stage St;
			const bool bTaken = StageOf(C, It->Contract, St) && St != DeadIronContracts::Stage::Offered;
			if (Pass == 0 ? bTaken : OnAir(It->From))
			{
				Pick = &*It;
				break;
			}
		}
	const DeadIronDirector::Point At = ToSim(By->GetActorLocation());
	Weak = WeakAt(By);
	DeadIronRadio::Position P;
	if (!Pick)
	{
		Scripted = Un(Despatch.Scripted(nullptr, P, Q));
		return true;
	}
	const DeadIronDirector::Site& S = *Dir.SiteOf(*Pick);
	FLive* L = Lives.Find(Pick->N);
	const int32 CallBacks = L ? L->CallBacks : 0;
	const DeadIronDirector::Point From = Dir.FromOf(*Pick);
	DeadIronRadio::Sheet Sh = Despatch.SheetFor(Radio, *Pick, S, Feat, From, GroundView ? GroundView->Height(From.X, From.Z) : 0.0, CallBacks,
		L ? Radio.PayAfter(L->BasePay, CallBacks) : 0);
	// (Closing the game loop L1) What the job needs of a truck, and the trucks the yard brought back itself,
	// so she can ask for "that Ranger you pulled out of a barn".
	if (const UDIEarnSubsystem* E = UDIEarnSubsystem::Get(this))
	{
		UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
		const DeadIronContracts::Book* Bk = Con ? Con->HostBook() : nullptr;
		const DeadIronContracts::Contract* Ct = Bk ? Bk->Find(Pick->Contract) : nullptr;
		if (Ct && !Ct->What.Needs.empty()) Sh.Facts.push_back({"what the job needs", DeadIronLoop::NeedsLine(Ct->What.Needs)});
		std::string Own;
		for (const DeadIronLoop::FleetTruck& T : E->Fleet())
			if (T.bOwnRestoration) Own += (Own.empty() ? "" : "; ") + DeadIronLoop::TruckWords(T);
		if (!Own.empty()) Sh.Facts.push_back({"the yard's own restorations", Own});
	}
	// (A wreck's weather window: Docs/Loop.md "Weather windows".)
	if (const UDIWindowSubsystem* Win = UDIWindowSubsystem::Get(this))
	{
		const FString CardText = Win->CardLine(*Pick, S);
		if (!CardText.IsEmpty()) Sh.Facts.push_back({"getting in", Std(CardText)});
	}
	P = Despatch.Fix(*Pick, S, Feat, At, Radio.Tune().FromYardNear, CallBacks, L ? L->LastAskDist : -1.0);
	// (The plan, 7 Dec 2026: "am I close?" gets a true answer from where they are, rounded less with each
	// call back as the call-ins' wedges narrow.)
	if (L) L->LastAskDist = DeadIronDirector::DistanceTo(At.X, At.Z, S.X, S.Z);
	System = Un(bCaller ? Despatch.CallerSystem(Sh) : Despatch.System());
	Turn = Un(Despatch.Turn(Sh, P, Q, bCaller));
	SheetText = Un(Sh.Text());
	Scripted = Un(Despatch.Scripted(&Sh, P, Q, bCaller));
	Caller = Un(Sh.Caller);
	return true;
}

bool UDIDirectorSubsystem::HostCallBack(APawn* By, int32 N, FString& Said)
{
	const DeadIronDirector::Deal* D = Dir.Find(N);
	FLive* L = Lives.Find(N);
	const DeadIronDirector::Site* S = D ? Dir.SiteOf(*D) : nullptr;
	if (!D || !L || !S || D->bEnded || !OnAir(D->From))
	{
		Said = TEXT("Nobody answers. They must have gone.");
		return false;
	}
	if (!AtSet(By))
	{
		Said = TEXT("The CB is in the shed, and in every cab.");
		return false;
	}
	if (L->CallBacks >= Radio.Tune().MostCallBacks)
	{
		Said = TEXT("They've told you all they can.");
		return false;
	}
	const double T = Now();
	if (T - L->LastCallBack < Radio.Tune().CallBackWait)
	{
		Said = TEXT("Give them a minute, they've only just told you.");
		return false;
	}
	L->CallBacks++;
	L->LastCallBack = T;
	const DeadIronRadio::Call C = Radio.Back(*D, *S, Feat, Dir.FromOf(*D), L->CallBacks, D->bHeardAway);
	if (UDIContractSubsystem* Cs = UDIContractSubsystem::Get(this)) Cs->HostAmend(D->Contract, ToContracts(C.W), Radio.PayAfter(L->BasePay, L->CallBacks));
	if (State.IsValid()) State->HostHear(ToRep(*D, C, D->Contract));
	Publish();
	Said = FString::Printf(TEXT("%s answers. The pay's down to %d pounds."), *Un(C.Caller), Radio.PayAfter(L->BasePay, L->CallBacks));
	return true;
}

bool UDIDirectorSubsystem::HostBearing(APawn* By, int32 N, FString& Said)
{
	const DeadIronDirector::Deal* D = Dir.Find(N);
	FLive* L = Lives.Find(N);
	const DeadIronDirector::Site* S = D ? Dir.SiteOf(*D) : nullptr;
	if (!D || !L || !S || D->bEnded || !OnAir(D->From))
	{
		Said = TEXT("Nothing on that channel now.");
		return false;
	}
	if (!InCabAway(By))
	{
		Said = TEXT("Take a bearing from a cab's set, out away from the yard.");
		return false;
	}
	const DeadIronDirector::Point At = ToSim(By->GetActorLocation());
	for (const DeadIronDirector::Point& P : L->Bearings)
		if (DeadIronDirector::DistanceTo(P.X, P.Z, At.X, At.Z) < Radio.Tune().BearingApart)
		{
			Said = TEXT("You've a bearing from here already. Drive on a bit and take another.");
			return false;
		}
	// (A wireless set on her cab narrows the wedge: Docs/VehicleUpgrades.md "V4".)
	const ADITruck* Cab = Cast<ADITruck>(By);
	const double Sharp = Cab && Cab->Sim() ? Cab->Sim()->Spec().RadioBearing : 1.0;
	const double Range = Cab && Cab->Sim() ? Cab->Sim()->Spec().RadioRange : 0.0;   // (a long-range wireless: Vehicle upgrades V5)
	const DeadIronRadio::Call C = Radio.Bearing(*D, *S, At, L->Bearings.Num(), Sharp, Range);
	L->Bearings.Add(At);
	if (State.IsValid()) State->HostHear(ToRep(*D, C, D->Contract));
	Publish();
	Said = Un(C.Text);
	return true;
}

bool UDIDirectorSubsystem::HostTake(APawn* By, int32 N, FString& Said)
{
	const DeadIronDirector::Deal* D = Dir.Find(N);
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	if (!D || !C || D->Contract <= 0 || D->bEnded)
	{
		Said = TEXT("That job's gone.");
		return false;
	}
	if (OnAir(D->From) && !AtSet(By))
	{
		Said = TEXT("Answer them on a CB: in the shed, or in any cab.");
		return false;
	}
	FString Why;
	if (!C->HostTake(D->Contract, By, &Why))
	{
		Said = Why.IsEmpty() ? FString(TEXT("You can't take that one now.")) : Why;
		return false;
	}
	Said = OnAir(D->From) ? FString::Printf(TEXT("\"We're on our way.\" %s is waiting."), *Un(Radio.CallerOf(*D))) : FString(TEXT("Taken."));
	// Taken in a cab out on the estate: the caller gives it again from where you are (a bearing and distance
	// from the cab, not the yard), and any call back after is from there too.
	if (D->From == DeadIronDirector::Source::CB && !D->bHeardAway && InCabAway(By))
	{
		FLive* L = Lives.Find(N);
		const DeadIronDirector::Site* S = Dir.SiteOf(*D);
		if (L && S && !L->bFound)
		{
			Dir.HeardFrom(N, ToSim(By->GetActorLocation()));
			const DeadIronDirector::Deal* Now_ = Dir.Find(N);
			const DeadIronRadio::Call Again = FirstCall(*Now_, *S);
			C->HostAmend(Now_->Contract, ToContracts(Again.W), Radio.PayAfter(L->BasePay, L->CallBacks));
			if (State.IsValid()) State->HostHear(ToRep(*Now_, Again, Now_->Contract));
			Said += TEXT(" ") + Un(Again.Title) + TEXT(".");
		}
	}
	Publish();
	return true;
}

void UDIDirectorSubsystem::HostPencil(APawn* By, float X, float Z)
{
	if (State.IsValid() && By) State->HostPencil(X, Z, 60.f);
}

int32 UDIDirectorSubsystem::HostDealNow(DeadIronDirector::Source From, const FString& Type, const FString& Variant, const FString& For)
{
	// (Not while another truck is fitting out: her condition is read a tick after she's stood.)
	if (Fitting.IsValid() || !GroundView) return 0;
	std::vector<DeadIronDirector::Point> Ps;
	Players(Ps);
	// (A cab's call-in is for someone in a cab away from the yard, else anyone: the hands-off check's host is on foot.)
	if (From == DeadIronDirector::Source::Chance)
	{
		std::vector<DeadIronDirector::Point> Cabs;
		CabsAway(Cabs);
		if (!Cabs.empty()) Ps = Cabs;
	}
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	DeadIronDirector::Deal D;
	const int32 Tier = !For.IsEmpty() ? 5 : C ? FMath::Max(C->TierOpen(), 2) : 2;
	if (!Dir.DealNow(From, Now(), Ps, Tier, Std(Type), D, Std(Variant), Std(For))) return 0;
	Stand(D);
	return D.N;
}

FVector UDIDirectorSubsystem::GroundAt(double X, double Z) const
{
	return DITruckFrame::ToUnreal(DeadIronSim::V3(X, GroundView ? GroundView->Height(X, Z) : 0.0, Z));
}

bool UDIDirectorSubsystem::HostSaveRoundTrip(FString& Why) const
{
	const std::string Text = Dir.Save();
	DeadIronDirector::Director Copy = Dir;
	if (!Copy.Restore(Text))
	{
		Why = TEXT("the saved director would not load");
		return false;
	}
	if (Copy.Save() != Text)
	{
		Why = TEXT("the loaded director saves differently");
		return false;
	}
	if (Copy.All().size() != Dir.All().size())
	{
		Why = FString::Printf(TEXT("%d deals came back of %d"), int32(Copy.All().size()), int32(Dir.All().size()));
		return false;
	}
	return true;
}

ADITruck* UDIDirectorSubsystem::TruckOf(int32 N) const
{
	const FLive* L = Lives.Find(N);
	return L ? L->Truck.Get() : nullptr;
}

int32 UDIDirectorSubsystem::ContractOf(int32 N) const
{
	const DeadIronDirector::Deal* D = Dir.Find(N);
	return D ? D->Contract : 0;
}

// ---- the save ----
// Bytes: the director's JSON, then each call heard about a live job ("calls": [...]) in the same object.

void UDIDirectorSubsystem::SaveTo(TArray<uint8>& Out) const
{
	if (!bHostBegun || Dir.Pool().empty()) return;
	FString Text = Un(Dir.Save());
	// (The calls go in as a second line: one JSON object each, tab-separated fields would break on words.)
	FString Calls;
	if (State.IsValid())
		for (const FDIRadioCall& C : State->Calls())
		{
			const DeadIronDirector::Deal* D = Dir.Find(C.Deal);
			if (!D || D->bEnded) continue;
			Calls += FString::Printf(TEXT("%d\x1f%d\x1f%s\x1f%s\x1f%s\x1f%f\x1f%f\x1f%f\x1f%f\x1f%f\x1f%f\x1f%d\x1f%f\x1e"), C.Deal, C.Contract, *C.Caller, *C.Text, *C.Title, C.W.FromX,
				C.W.FromZ, C.W.BearingMin, C.W.BearingMax, C.W.DistMin, C.W.DistMax, C.Clue, C.Heard);
		}
	Text += TEXT("\n") + Calls;
	FTCHARToUTF8 U(*Text);
	Out.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
}

void UDIDirectorSubsystem::LoadFrom(const TArray<uint8>& In)
{
	const FString All = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(In.GetData()), In.Num()));
	FString Head, Rest;
	if (!All.Split(TEXT("\n"), &Head, &Rest)) Head = All;
	SavedText = Head;
	SavedCalls.Reset();
	TArray<FString> Rows;
	Rest.ParseIntoArray(Rows, TEXT("\x1e"), true);
	for (const FString& Row : Rows)
	{
		TArray<FString> F;
		Row.ParseIntoArray(F, TEXT("\x1f"), false);
		if (F.Num() < 13) continue;
		FDIRadioCall C;
		C.Deal = FCString::Atoi(*F[0]);
		C.Contract = FCString::Atoi(*F[1]);
		C.Caller = F[2];
		C.Text = F[3];
		C.Title = F[4];
		C.W.FromX = FCString::Atof(*F[5]);
		C.W.FromZ = FCString::Atof(*F[6]);
		C.W.BearingMin = FCString::Atof(*F[7]);
		C.W.BearingMax = FCString::Atof(*F[8]);
		C.W.DistMin = FCString::Atof(*F[9]);
		C.W.DistMax = FCString::Atof(*F[10]);
		C.Clue = FCString::Atoi(*F[11]);
		C.Heard = FCString::Atof(*F[12]);
		SavedCalls.Add(C);
	}
	bLoaded = true;
	// (Loaded after the host began: begin again from the save. Trucks already stood for new deals go.)
	if (bHostBegun && bReady)
	{
		for (TPair<int32, FLive>& KV : Lives)
			if (KV.Value.Truck.IsValid() && !KV.Value.Truck->GetController()) KV.Value.Truck->Destroy();
		Lives.Reset();
		Queue.Reset();
		if (State.IsValid()) State->Destroy();
		bHostBegun = false;
	}
}

UDIDirectorSubsystem::~UDIDirectorSubsystem() = default;
