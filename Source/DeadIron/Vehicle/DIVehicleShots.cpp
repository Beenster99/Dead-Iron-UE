#include "Vehicle/DIVehicleShots.h"

#include "DeadIron.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Vehicle/DITruckFrame.h"
#include "Shop/DIShopSubsystem.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Cab.h"
#include "UnrealClient.h"

namespace DIVehicleShotsDetail
{
constexpr double SettleSeconds = 12.0;      // the level streamed in, shaders compiled, the sky settled
constexpr double StandSeconds = 6.0;        // she settled on her springs, her wear put on
constexpr double WriteTimeout = 15.0;
constexpr double SideBySideDelay = 8.0;     // -DISideBySide: after the level's own start
constexpr float ArmLength = 70.f;           // cm, a close-up's camera off her surface

TArray<FString> ListOf(const TCHAR* Switch, const TCHAR* Default)
{
	FString Want;
	// (false: a list's commas don't end the value. 0.11.0's first pictures were New in the shed only.)
	if (!FParse::Value(FCommandLine::Get(), Switch, Want, false)) Want = Default;
	TArray<FString> Out;
	Want.ParseIntoArray(Out, TEXT(","));
	for (FString& S : Out) S = S.TrimStartAndEnd().ToLower();
	return Out;
}

FString TitleOf(FName Kind)
{
	FString T = Kind.ToString();
	if (T.Len() > 0) T[0] = FChar::ToUpper(T[0]);
	return T;
}

FString LookName(FName Look) { return Look.IsNone() ? FString(TEXT("old")) : Look.ToString(); }

// The ground under a place: traced down from 30 m over it to 30 m under. False if there is none.
bool GroundAt(UWorld* W, const FVector& At, FVector& Out, FVector* Normal = nullptr)
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIVehicleShotsGround), false);
	if (!W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000), At - FVector(0, 0, 3000), ECC_Visibility, Q)) return false;
	Out = Hit.ImpactPoint;
	if (Normal) *Normal = Hit.ImpactNormal;
	return true;
}

// Nothing over a place for 50 m (open to the sky: not under the shed's roof or a tree).
bool OpenSky(UWorld* W, const FVector& At)
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIVehicleShotsSky), false);
	return !W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At + FVector(0, 0, 5000), ECC_Visibility, Q);
}

// Her length and width (cm) from her sim's body points and wheels (design frame: x right, z back).
bool Footprint(UWorld* W, FName Kind, float& Length, float& Width)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(W);
	const DeadIronSim::TruckSim* Sim = Trucks ? Trucks->SimOf(Kind) : nullptr;
	if (!Sim) return false;
	const DeadIronSim::VehicleSpec& T = Sim->Spec();
	double X0 = -T.Front.HalfTrack - T.Wheel.Width, X1 = -X0, Z0 = T.Front.Z - T.Wheel.Radius, Z1 = T.Rear.Z + T.Wheel.Radius;
	for (const DeadIronSim::V3& P : T.Body.Points)
	{
		X0 = FMath::Min(X0, P.x), X1 = FMath::Max(X1, P.x);
		Z0 = FMath::Min(Z0, P.z), Z1 = FMath::Max(Z1, P.z);
	}
	Length = float(Z1 - Z0) * 100.f;
	Width = float(X1 - X0) * 100.f;
	return true;
}
} // namespace DIVehicleShotsDetail
using namespace DIVehicleShotsDetail;

// ---- starting it ----

void UDIVehicleShotsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	const TCHAR* Cmd = FCommandLine::Get();
	FString Kinds;
	if (FParse::Value(Cmd, TEXT("DISideBySide="), Kinds, false))
	{
		TArray<FString> List;
		Kinds.ParseIntoArray(List, TEXT(","));
		for (const FString& K : List) SideBySide.Add(FName(*K.TrimStartAndEnd().ToLower()));
		// (Only a level with a truck bay: the shed's. The title screen's level has none.)
		FVector Bay;
		float Yaw = 0.f;
		if (ADIVehicleShots::FindBay(&InWorld, Bay, Yaw)) SideBySideAt = InWorld.GetTimeSeconds() + SideBySideDelay;
		else SideBySide.Reset();
	}
	if (!FParse::Value(Cmd, TEXT("DIVehicleShots="), Kinds, false)) return;
	for (TActorIterator<ADIVehicleShots> It(&InWorld); It; ++It) return;
	FVector Bay;
	float BayYaw = 0.f;
	if (!ADIVehicleShots::FindBay(&InWorld, Bay, BayYaw)) return;   // (not the shed's level: the title's)
	ADIVehicleShots* S = InWorld.SpawnActor<ADIVehicleShots>();
	if (!S) return;
	float Wait = 2.5f;
	if (FParse::Value(Cmd, TEXT("DIShotWait="), Wait)) S->ShotWait = FMath::Clamp(Wait, 0.5f, 20.f);
	const TArray<FString> Places = ListOf(TEXT("DIShotPlaces="), TEXT("shed,outdoors"));
	const TArray<FString> Conditions = ListOf(TEXT("DIShotConditions="), TEXT("new,rough,dead,wreck"));
	TArray<FString> KindList;
	Kinds.ParseIntoArray(KindList, TEXT(","));
	FString LooksAsked;
	const bool bLooksAsked = FParse::Value(Cmd, TEXT("DIShotLooks="), LooksAsked, false);
	for (const FString& KS : KindList)
	{
		const FName Kind(*KS.TrimStartAndEnd().ToLower());
		TArray<FName> Looks;
		if (bLooksAsked)
		{
			for (const FString& L : ListOf(TEXT("DIShotLooks="), TEXT("old")))
				Looks.Add(L == TEXT("old") ? FName(NAME_None) : FName(*L));
		}
		else
		{
			Looks.Add(NAME_None);
			if (ADIVehicleShots::HasRebuild(Kind)) Looks.Add(ADITruck::RebuildLook);
		}
		for (const FName Look : Looks)
			for (const FString& Place : Places)
				for (const FString& Con : Conditions)
				{
					// (The workshop's work over a wreck: the surfaces' blasted, primed and painted looks.)
					const int32 Work = Con == TEXT("blasted") ? 1 : Con == TEXT("primed") ? 2 : Con == TEXT("painted") ? 3 : 0;
					const DeadIronShop::VehicleCondition* In = DeadIronShop::ConditionOf(UDIShopSubsystem::TradeRules(), Work ? "wreck" : TCHAR_TO_UTF8(*Con));
					if (!In)
					{
						UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vehicleshot:%s: no condition \"%s\" (new, rough, dead, wreck, blasted, primed, painted)"), *Kind.ToString(), *Con);
						continue;
					}
					ADIVehicleShots::FSetup Su;
					Su.Kind = Kind;
					Su.Look = Look;
					Su.Place = Place;
					Su.Condition = FName(*Con);
					Su.Age = float(In->Age);
					Su.Work = Work;
					S->Setups.Add(Su);
				}
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: vehicle shots of the %s, looks %s"), *Kind.ToString(),
			Looks.Num() > 1 ? TEXT("old and rebuild") : *LookName(Looks.Num() ? Looks[0] : FName(NAME_None)));
	}
}

void UDIVehicleShotsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (SideBySide.IsEmpty() || SideBySideAt < 0.0) return;
	UWorld* W = GetWorld();
	if (!W || W->GetTimeSeconds() < SideBySideAt) return;
	StandSideBySide();
	SideBySide.Reset();
}

TStatId UDIVehicleShotsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDIVehicleShotsSubsystem, STATGROUP_Tickables);
}

void UDIVehicleShotsSubsystem::StandSideBySide()
{
	UWorld* W = GetWorld();
	const DeadIronShop::TradeTuning& Trade = UDIShopSubsystem::TradeRules();
	for (const FName Kind : SideBySide)
	{
		float Length = 0.f, Width = 0.f;
		if (!Footprint(W, Kind, Length, Width))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] side by side: no kind \"%s\""), *Kind.ToString());
			continue;
		}
		if (!ADIVehicleShots::HasRebuild(Kind))
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] side by side: the %s has no rebuilt meshes in this build: both of each pair are today's"), *Kind.ToString()); }
		// A pair a hand's breadth over a metre apart, the pairs 3 m apart, in a row along their right.
		const float Pair = Width + 120.f, Gap = Width + 300.f;
		const int32 Pairs = int32(Trade.Conditions.size());
		FVector At;
		float Yaw = 0.f;
		const int32 Count = Pairs * 2;
		if (!ADIVehicleShots::FindOpenRow(W, Kind, Count, (Pair + Gap) * 0.5f, At, Yaw))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] side by side: no open ground near the shed for %d of the %s"), Count, *Kind.ToString());
			continue;
		}
		const FVector Right = FRotator(0.f, Yaw, 0.f).RotateVector(FVector(0, 1, 0));
		float Along = 0.f;
		for (int32 i = 0; i < Pairs; ++i)
		{
			const FName Con(UTF8_TO_TCHAR(Trade.Conditions[size_t(i)].Id.c_str()));
			for (int32 k = 0; k < 2; ++k)
			{
				FVector P = At + Right * Along, G;
				if (GroundAt(W, P, G)) P.Z = G.Z;
				ADITruck* T = ADIVehicleShots::Stand(W, Kind, k == 0 ? FName(NAME_None) : ADITruck::RebuildLook, Con, P, Yaw);
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] side by side: the %s %s (%s) %s at %s"), *Kind.ToString(), *Con.ToString(),
					k == 0 ? TEXT("today's") : TEXT("rebuilt"), T ? TEXT("stands") : TEXT("couldn't stand"), *P.ToString());
				Along += k == 0 ? Pair : Gap;
			}
		}
	}
}

// ---- helpers ----

bool ADIVehicleShots::FindBay(UWorld* World, FVector& OutAt, float& OutYaw)
{
	static const FName BayTag(TEXT("DITruckBay"));
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(BayTag))
		{
			OutAt = It->GetActorLocation();
			OutYaw = float(It->GetActorRotation().Yaw);
			return true;
		}
	return false;
}

bool ADIVehicleShots::HasRebuild(FName Kind)
{
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry) return false;
	TArray<FAssetData> List;
	Registry->GetAssetsByPath(FName(*(TEXT("/Game/VehiclesRebuild/") + TitleOf(Kind))), List, true);
	for (const FAssetData& A : List)
		if (A.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName()) return true;
	return false;
}

bool ADIVehicleShots::FindOpenRow(UWorld* World, FName Kind, int32 Count, float Step, FVector& OutAt, float& OutYaw)
{
	FVector Bay;
	float BayYaw = 0.f;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World);
	float Length = 0.f, Width = 0.f;
	if (!Trucks || !FindBay(World, Bay, BayYaw) || !Footprint(World, Kind, Length, Width)) return false;
	if (Step <= 0.f) Step = Width + 300.f;   // (one truck: room to walk round her either side)
	// Rings round the bay, nearest first, 12 bearings each; her nose the bay's way.
	for (float Ring = 1500.f; Ring <= 8000.f; Ring += 500.f)
		for (int32 b = 0; b < 12; ++b)
		{
			const FVector Dir = FRotator(0.f, BayYaw + b * 30.f, 0.f).Vector();
			FVector Start = Bay + Dir * Ring, G, N;
			if (!GroundAt(World, Start, G, &N) || FMath::Abs(G.Z - Bay.Z) > 300.f || N.Z < 0.985f) continue;
			const FVector Right = FRotator(0.f, BayYaw, 0.f).RotateVector(FVector(0, 1, 0));
			const FVector Ahead = FRotator(0.f, BayYaw, 0.f).Vector();
			bool bOk = true;
			// Each truck of the row and a clear truck's width either side of it, and her length ahead and behind.
			for (int32 i = -1; i <= Count && bOk; ++i)
				for (int32 a = -1; a <= 1 && bOk; ++a)
				{
					FVector P = G + Right * (Step * i) + Ahead * ((Length + 200.f) * a), PG, PN;
					if (!GroundAt(World, P, PG, &PN) || FMath::Abs(PG.Z - G.Z) > 60.f || PN.Z < 0.985f) bOk = false;
					else if (!OpenSky(World, PG)) bOk = false;
					else if (!Trucks->ClearFor(Kind, PG, BayYaw)) bOk = false;
				}
			if (!bOk) continue;
			OutAt = G;
			OutYaw = BayYaw;
			return true;
		}
	return false;
}

ADITruck* ADIVehicleShots::Stand(UWorld* World, FName Kind, FName Look, FName Condition, const FVector& At, float Yaw)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World);
	if (!Trucks) return nullptr;
	ADITruck* T = Trucks->Spawn(Kind, At, Yaw, Look);
	if (!T) return nullptr;
	// Her body at the condition's age (rust, wear, a wreck's dents), as the board stands her.
	const DeadIronShop::VehicleCondition* In = DeadIronShop::ConditionOf(UDIShopSubsystem::TradeRules(), TCHAR_TO_UTF8(*Condition.ToString()));
	if (UDIWorkshopSubsystem* Work = UDIWorkshopSubsystem::Get(World)) Work->HostFitOutAged(T, In ? float(In->Age) : 0.f);
	T->bRightIfPlacedOver = true;
	return T;
}

int32 ADIVehicleShots::DoWork(ADITruck* T, int32 Work)
{
	UDITeardownComponent* C = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!C) return 0;
	int32 Done = 0;
	for (const FName& Part : C->HostFinishedParts())
	{
		bool bAll = true;
		for (int32 Step = 1; Step <= Work; ++Step)
		{
			DeadIronWorkshop::Job J;
			J.Act = Step == 1 ? DeadIronWorkshop::EAct::Blast : Step == 2 ? DeadIronWorkshop::EAct::Prime : DeadIronWorkshop::EAct::Paint;
			J.Quality = 1.0;
			if (Step == 3)
			{
				J.Colour = 3;   // green (Sim/Workshop Palette)
				J.Finish = "gloss";
			}
			FString Why;
			bAll = C->HostApplyJob(Part, J, Why) && bAll;
		}
		Done += bAll ? 1 : 0;
	}
	C->HostFinishChanged();
	return Done;
}

// ---- taking them ----

ADIVehicleShots::ADIVehicleShots()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIVehicleShots::Quit()
{
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST vehicle shots done: %d taken, %d failed"), Passed, Failed);
	Phase = EPhase::Done;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
	SetActorTickEnabled(false);
}

void ADIVehicleShots::ClearTrucks()
{
	TArray<ADITruck*> All;
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It) All.Add(*It);
	for (ADITruck* T : All) T->Destroy();
	Truck = nullptr;
}

void ADIVehicleShots::Light(const FString& Place)
{
	// The same light every run (and again before each truck, so the clock hasn't moved on).
	FString Clock = TEXT("13"), Weather = TEXT("dry");
	FParse::Value(FCommandLine::Get(), TEXT("DIShotClock="), Clock);
	FParse::Value(FCommandLine::Get(), TEXT("DIShotWeather="), Weather);
	GEngine->Exec(GetWorld(), *(TEXT("di.Weather ") + Weather));
	GEngine->Exec(GetWorld(), *(TEXT("di.Clock ") + Clock));
}

bool ADIVehicleShots::MakeViews(ADITruck* T, const FString& Place)
{
	Views.Reset();
	const FTransform D = T->DesignFrame();
	// Her box in her design frame (cm: x right, y back, z up), from every part drawn.
	FBox B(ForceInit);
	for (UActorComponent* AC : T->GetComponents())
	{
		const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(AC);
		if (!C || !C->IsRegistered() || !ADITruck::PartShown(C) || !C->GetStaticMesh()) continue;
		const FBoxSphereBounds Local = C->CalcBounds(C->GetComponentTransform().GetRelativeTransform(D));
		if (Local.BoxExtent.GetMax() > 1500.0) continue;
		// (A part drawn far from her, a stray mesh or one left where it was put away, stretched her box over
		// the estate: 0.11.0's whole-truck pictures were taken from hundreds of metres up. Named, and left out.)
		if (Local.Origin.Size() > 1500.0)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("vehicleshot: %s's %s (%s) is %.0f m from her, left out of her box"),
				*T->Kind.ToString(), *C->GetName(), *C->GetStaticMesh()->GetName(), Local.Origin.Size() / 100.0);
			continue;
		}
		B += Local.GetBox();
	}
	if (!B.IsValid) return false;
	const FVector Mid = B.GetCenter(), Ext = B.GetSize();
	const double Floor = B.Min.Z;
	const double Aspect = 16.0 / 9.0;
	// The distance that fits a width and height (cm) in a view Fov wide, with a margin.
	auto Fit = [Aspect](double W, double H, float Fov) {
		const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
		return FMath::Max(W * 0.5 / TanHalf, H * 0.5 * Aspect / TanHalf) * 1.15;
	};
	auto Add = [this](const TCHAR* Id, const FVector& From, const FVector& To, float Fov) {
		FView V;
		V.Id = Id;
		V.From = From;
		V.To = To;
		V.Fov = Fov;
		Views.Add(V);
	};
	const FVector Aim(Mid.X, Mid.Y, Floor + Ext.Z * 0.45);
	// Whole: both sides, front and back, at a man's eye.
	const double Side = Fit(Ext.Y, Ext.Z, 45.f) + Ext.X * 0.5, End = Fit(Ext.X, Ext.Z, 45.f) + Ext.Y * 0.5;
	Add(TEXT("left"), FVector(B.Min.X - Side + Ext.X * 0.5, Mid.Y, Floor + 160.0), Aim, 45.f);
	Add(TEXT("right"), FVector(B.Max.X + Side - Ext.X * 0.5, Mid.Y, Floor + 160.0), Aim, 45.f);
	Add(TEXT("front"), FVector(Mid.X, B.Min.Y - End + Ext.Y * 0.5, Floor + 160.0), Aim, 45.f);
	Add(TEXT("back"), FVector(Mid.X, B.Max.Y + End - Ext.Y * 0.5, Floor + 160.0), Aim, 45.f);
	// Three-quarters, a little above her, and one as you walk up to her.
	const double Diag = FMath::Sqrt(Ext.X * Ext.X + Ext.Y * Ext.Y);
	const double Q = Fit(Diag, Ext.Z, 45.f);
	const struct { const TCHAR* Id; double X, Y; } Quarters[] = {
		{TEXT("front-left"), -1, -1}, {TEXT("front-right"), 1, -1}, {TEXT("rear-left"), -1, 1}, {TEXT("rear-right"), 1, 1}};
	for (const auto& Qu : Quarters)
	{
		const FVector QDir = FVector(Qu.X, Qu.Y, 0.0).GetSafeNormal();
		Add(Qu.Id, Mid + QDir * Q + FVector(0, 0, Q * 0.35), Aim, 45.f);
	}
	Add(TEXT("walk-up"), FVector(Mid.X, Mid.Y, Floor) + FVector(-1.0, -1.6, 0.0).GetSafeNormal() * (Diag * 0.5 + 300.0) + FVector(0, 0, 165.0), Aim + FVector(0, 0, 20.0), 60.f);
	// Top: straight down, her length across the picture; under the roof in the shed.
	{
		double Up = Fit(Ext.Y, Ext.X, 50.f);
		float Fov = 50.f;
		const FVector TopW = D.TransformPosition(FVector(Mid.X, Mid.Y, B.Max.Z + 20.0));
		FHitResult Hit;
		FCollisionQueryParams Qp(SCENE_QUERY_STAT(DIVehicleShotsRoof), false, T);
		if (GetWorld()->LineTraceSingleByChannel(Hit, TopW, TopW + FVector(0, 0, Up + 100.0), ECC_Visibility, Qp))
		{
			Up = FMath::Max(0.0, Hit.Distance - 40.0);
			const double Half = FMath::Max(Ext.Y * 0.5, Ext.X * 0.5 * Aspect) * 1.1;
			Fov = Up > 1.0 ? float(FMath::RadiansToDegrees(2.0 * FMath::Atan(Half / (Up + 20.0)))) : 180.f;
		}
		if (Fov <= 120.f)
		{
			FView V;
			V.Id = TEXT("top");
			V.From = FVector(Mid.X, Mid.Y, B.Max.Z + 20.0 + Up);
			V.To = FVector(Mid.X, Mid.Y, Floor);   // (turned by hand below: her length across)
			V.Fov = Fov;
			Views.Add(V);
		}
		else { UE_LOG(LogDeadIron, Warning, TEXT("vehicleshot: no room over the %s in the %s for a view from the top"), *T->Kind.ToString(), *Place); }
	}
	// Her seats (design frame, m), or a guess at her cab.
	const DeadIronSim::CabSeat* S = T->Seat();
	const FVector Eye = S ? DITruckFrame::ToUnreal(S->Eye) : FVector(Mid.X - Ext.X * 0.2, B.Min.Y + Ext.Y * 0.35, Floor + Ext.Z * 0.75);
	const FVector Mate = S ? DITruckFrame::ToUnreal(S->PassengerEye) : FVector(-Eye.X, Eye.Y, Eye.Z);
	const double Out = Eye.X >= 0.0 ? 1.0 : -1.0;   // (her driver's side)
	// Close-ups at arm's length: a point of her box, found on her surface along the way in.
	auto Close = [&](const TCHAR* Id, const FVector& P, const FVector& Normal) {
		const FVector N = Normal.GetSafeNormal();
		FVector Hit = P;
		FHitResult H;
		FCollisionQueryParams Qp(SCENE_QUERY_STAT(DIVehicleShotsClose), true);
		const FVector A = D.TransformPosition(P + N * 300.0), Bw = D.TransformPosition(P - N * 300.0);
		if (T->ActorLineTraceSingle(H, A, Bw, ECC_Visibility, Qp)) Hit = D.InverseTransformPosition(H.ImpactPoint);
		Add(Id, Hit + N * ArmLength + FVector(0, 0, 12.0), Hit, 60.f);
	};
	Close(TEXT("close-left-cab"), FVector(B.Min.X, Eye.Y + 30.0, Eye.Z - 40.0), FVector(-1, 0.15, 0));
	Close(TEXT("close-left-front"), FVector(B.Min.X, B.Min.Y + Ext.Y * 0.15, Floor + Ext.Z * 0.45), FVector(-1, -0.2, 0));
	Close(TEXT("close-left-rear"), FVector(B.Min.X, B.Max.Y - Ext.Y * 0.15, Floor + Ext.Z * 0.5), FVector(-1, 0.2, 0));
	Close(TEXT("close-right-cab"), FVector(B.Max.X, Eye.Y + 30.0, Eye.Z - 40.0), FVector(1, 0.15, 0));
	Close(TEXT("close-right-front"), FVector(B.Max.X, B.Min.Y + Ext.Y * 0.15, Floor + Ext.Z * 0.45), FVector(1, -0.2, 0));
	Close(TEXT("close-right-rear"), FVector(B.Max.X, B.Max.Y - Ext.Y * 0.15, Floor + Ext.Z * 0.5), FVector(1, 0.2, 0));
	Close(TEXT("close-front"), FVector(Mid.X, B.Min.Y, Floor + Ext.Z * 0.5), FVector(0, -1, 0.1));
	Close(TEXT("close-front-corner"), FVector(B.Min.X + Ext.X * 0.15, B.Min.Y, Floor + Ext.Z * 0.35), FVector(-0.5, -1, 0.1));
	Close(TEXT("close-back"), FVector(Mid.X, B.Max.Y, Floor + Ext.Z * 0.5), FVector(0, 1, 0.1));
	Close(TEXT("close-back-corner"), FVector(B.Max.X - Ext.X * 0.15, B.Max.Y, Floor + Ext.Z * 0.4), FVector(0.5, 1, 0.1));
	Close(TEXT("close-roof"), FVector(Mid.X, Eye.Y, B.Max.Z), FVector(-0.3, 0.3, 1));
	Close(TEXT("close-bonnet"), FVector(Mid.X, B.Min.Y + Ext.Y * 0.12, B.Max.Z), FVector(0, -0.5, 1));
	// Under her, from the ground at her side and her nose.
	Add(TEXT("under-side"), FVector(B.Min.X - 80.0, Mid.Y, Floor + 30.0), FVector(Mid.X, Mid.Y, Floor + 50.0), 75.f);
	Add(TEXT("under-front"), FVector(Mid.X, B.Min.Y - 80.0, Floor + 30.0), FVector(Mid.X, Mid.Y - Ext.Y * 0.2, Floor + 50.0), 75.f);
	// Her cab: the dash from her seat, across to her mate's side, her own door from his, and in at her window.
	Add(TEXT("cab-dash"), Eye, Eye + FVector(0, -100.0, -15.0), 80.f);
	Add(TEXT("cab-across"), Eye, Mate + FVector(0, -20.0, -25.0), 80.f);
	Add(TEXT("cab-door"), Mate, Eye + FVector(Out * 60.0, 0, -20.0), 80.f);
	Add(TEXT("cab-window"), Eye + FVector(Out * 150.0, -40.0, 10.0), Eye - FVector(0, 0, 25.0), 60.f);
	// (Into the world: the design frame's points where she stands now.)
	for (FView& V : Views)
	{
		V.From = D.TransformPosition(V.From);
		V.To = D.TransformPosition(V.To);
	}
	return true;
}

void ADIVehicleShots::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	switch (Phase)
	{
	case EPhase::Settle:
	{
		if (Age < SettleSeconds) return;
		// Her alone in the pictures: the level's own trucks gone, the player hidden and out of the way.
		ClearTrucks();
		if (PC && PC->GetPawn())
		{
			PC->GetPawn()->SetActorHiddenInGame(true);
			PC->GetPawn()->SetActorEnableCollision(false);
		}
		if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
		Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VehicleShots"));
		IFileManager::Get().MakeDirectory(*Dir, true);
		Phase = EPhase::Stand;
		return;
	}
	case EPhase::Stand:
	{
		if (NextSetup >= Setups.Num()) return Quit();
		ClearTrucks();
		const FSetup& Su = Setups[NextSetup];
		Light(Su.Place);
		FVector At;
		float Yaw = 0.f;
		const bool bPlace = Su.Place == TEXT("shed") ? FindBay(W, At, Yaw) : FindOpenRow(W, Su.Kind, 1, 0.f, At, Yaw);
		const FString Name = FString::Printf(TEXT("%s/%s/%s-%s"), *Su.Kind.ToString(), *LookName(Su.Look), *Su.Place, *Su.Condition.ToString());
		if (bPlace) Truck = Stand(W, Su.Kind, Su.Look, Su.Work ? FName(TEXT("wreck")) : Su.Condition, At, Yaw);
		bWorked = Su.Work == 0;
		if (!Truck)
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vehicleshot:%s: %s"), *Name, bPlace ? TEXT("she couldn't be stood there") : TEXT("no such place (the truck bay, or open ground within 80 m of it)"));
			++Failed;
			++NextSetup;
			return;
		}
		UE_LOG(LogDeadIron, Display, TEXT("vehicleshot: %s stands at %s, yaw %.0f"), *Name, *At.ToString(), Yaw);
		Phase = EPhase::Standing;
		PhaseAt = Age;
		return;
	}
	case EPhase::Standing:
	{
		if (Age - PhaseAt < StandSeconds) return;
		const FSetup& Su = Setups[NextSetup];
		if (!bWorked)
		{
			// The work on her once she has settled (her parts' finishes are made as she starts), then she
			// settles again so the new look is drawn.
			bWorked = true;
			const int32 N = IsValid(Truck) ? DoWork(Truck, Su.Work) : 0;
			UE_LOG(LogDeadIron, Display, TEXT("vehicleshot: %s/%s %s on %d parts"), *Su.Kind.ToString(), *LookName(Su.Look), *Su.Condition.ToString(), N);
			if (N == 0)
			{
				UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vehicleshot:%s/%s/%s-%s: no part of hers took the work"), *Su.Kind.ToString(), *LookName(Su.Look), *Su.Place, *Su.Condition.ToString());
				++Failed;
				++NextSetup;
				Phase = EPhase::Stand;
				return;
			}
			PhaseAt = Age;
			return;
		}
		if (!IsValid(Truck) || !MakeViews(Truck, Su.Place))
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vehicleshot:%s/%s: she has no parts drawn"), *Su.Kind.ToString(), *LookName(Su.Look));
			++Failed;
			++NextSetup;
			Phase = EPhase::Stand;
			return;
		}
		if (Su.Look == ADITruck::RebuildLook)
		{
			UE_LOG(LogDeadIron, Display, TEXT("vehicleshot: the rebuilt %s, %d parts rebuilt, %d today's standing in%s%s"), *Su.Kind.ToString(), Truck->RebuiltParts(), Truck->StandInParts().Num(),
				Truck->StandInParts().Num() ? TEXT(": ") : TEXT(""), *FString::Join(Truck->StandInParts(), TEXT(", ")));
		}
		NextView = 0;
		Phase = EPhase::Shoot;
		PhaseAt = -1.0;
		return;
	}
	case EPhase::Shoot:
	{
		const FSetup& Su = Setups[NextSetup];
		if (PhaseAt < 0.0)
		{
			if (NextView >= Views.Num())
			{
				++NextSetup;
				Phase = EPhase::Stand;
				return;
			}
			const FView& V = Views[NextView];
			if (!Camera) Camera = W->SpawnActor<ACameraActor>();
			if (!Camera) return Quit();
			FRotator R = (V.To - V.From).Rotation();
			if (V.Id == TEXT("top"))
			{
				// Straight down, her right at the top of the picture (her length across it).
				const FVector RightW = Truck->DesignFrame().GetRotation().RotateVector(FVector(1, 0, 0));
				R = FRotator(-89.9f, float(RightW.Rotation().Yaw), 0.f);
			}
			Camera->SetActorLocationAndRotation(V.From, R);
			Camera->GetCameraComponent()->SetFieldOfView(V.Fov);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			if (PC) PC->SetViewTarget(Camera);
			const FString Sub = Dir / Su.Kind.ToString() / LookName(Su.Look);
			IFileManager::Get().MakeDirectory(*Sub, true);
			Pending = Sub / FString::Printf(TEXT("%s-%s-%s.png"), *Su.Place, *Su.Condition.ToString(), *V.Id);
			IFileManager::Get().Delete(*Pending, false, true, true);
			PhaseAt = Age;
			return;
		}
		if (Age - PhaseAt < ShotWait) return;
		FScreenshotRequest::RequestScreenshot(Pending, false, false);
		Phase = EPhase::Waiting;
		PhaseAt = Age;
		return;
	}
	case EPhase::Waiting:
	{
		const FSetup& Su = Setups[NextSetup];
		const FString Id = FString::Printf(TEXT("%s/%s/%s-%s-%s"), *Su.Kind.ToString(), *LookName(Su.Look), *Su.Place, *Su.Condition.ToString(), *Views[NextView].Id);
		if (IFileManager::Get().FileSize(*Pending) > 0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS vehicleshot:%s -> %s"), *Id, *Pending);
			++Passed;
		}
		else if (Age - PhaseAt < WriteTimeout) return;
		else
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vehicleshot:%s: nothing written to %s"), *Id, *Pending);
			++Failed;
		}
		++NextView;
		Phase = EPhase::Shoot;
		PhaseAt = -1.0;
		return;
	}
	default:
		return;
	}
}
