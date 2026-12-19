#include "Workshop/DITeardownComponent.h"
#include "Misc/CommandLine.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Misc/Parse.h"
#include "Haul/DIHaulSubsystem.h"
#include "Haul/DITruckRamps.h"
#include "Sim/Haul/Deck.h"

#include "Loop/DILoopSubsystem.h"
#include "Loop/DITruckLoop.h"

#include "Sound/SoundBase.h"
#include "Bench/DITyreChanger.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Vehicle/DIPartIds.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMeshSocket.h"
#include "Kit/DIKitItem.h"
#include "Kit/DIKitComponent.h"
#include "GameFramework/Pawn.h"
#include "Sim/Vehicle/OilLeaks.h"
#include "Sim/Workshop/DoorSounds.h"

#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Condition/DIConditionSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "EngineUtils.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Front/TruckSave.h"
#include "Sim/V3/Pilot.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Look/DIFittings.h"
#include "DeadIron.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIFallenBolt.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkshopLook.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include <algorithm>

namespace DITeardownDetail
{
using DeadIronSim::V3;
using DeadIronWorkshop::ERefusal;

std::string Std(FName N) { return DIPartIds::Std(N); }
FName Un(const std::string& S) { return FName(UTF8_TO_TCHAR(S.c_str())); }

// The model's own turn into her frame (ADITruck::BuildModel: every part mesh yawed half round).
const FQuat HalfRound(FVector::UpVector, UE_PI);

// How fast a hinged panel swings (share of its way a second).
constexpr float HingeRate = 1.6f;
// A tilt cab is pumped over on its ram, slowly (share of its way a second: about 5 s).
constexpr float CabTiltRate = 0.2f;
// How often the host lets the weather at her finishes (s).
constexpr double WeatherEvery = 10.0;

FString Why(ERefusal R, const std::vector<std::string>& Blocking, FName Kind, const DeadIronWorkshop::Teardown& Rules)
{
	// What to do first, by name, when it is a part: "Remove the left and right headlamps first
	// (screwdriver)", "Fit the grille panel first" (Teardown::FirstStep).
	FString First = UTF8_TO_TCHAR(Rules.FirstStep(R, Blocking).c_str());
	if (!First.IsEmpty())
	{
		First[0] = FChar::ToUpper(First[0]);
		return First;
	}
	FString S = UTF8_TO_TCHAR(DeadIronWorkshop::RefusalText(R));
	if (!Blocking.empty())
	{
		TArray<FString> Names;
		for (const std::string& B : Blocking) Names.Add(DIPartShapes::Label(Kind, Un(B)));
		S += TEXT(": ") + FString::Join(Names, TEXT(", "));
	}
	return S;
}

V3 Rotate(const V3& P, const V3& Axis, double Rad)
{
	// Rodrigues, in the part's glTF frame.
	const V3 K = Axis.Normalized();
	const double C = std::cos(Rad), S = std::sin(Rad);
	const V3 KxP(K.y * P.z - K.z * P.y, K.z * P.x - K.x * P.z, K.x * P.y - K.y * P.x);
	const double KdP = K.x * P.x + K.y * P.y + K.z * P.z;
	return P * C + KxP * S + K * (KdP * (1.0 - C));
}

// A hinged part's swing, Deg about its axis in glTF's frame, as a turn in its mesh's frame. Worked out
// by carrying two points across, so it holds whatever handedness the import's axis swap has.
FQuat SwingInMesh(FName Kind, const DeadIronWorkshop::Place& P, double Deg)
{
	const V3 A = P.HingeAxis.Normalized();
	// Two directions square to the axis.
	V3 U = std::fabs(A.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0);
	const double D = U.x * A.x + U.y * A.y + U.z * A.z;
	U = (U - A * D).Normalized();
	const FVector Axis = DIPartShapes::DirToMesh(Kind, A);
	const FVector From = DIPartShapes::DirToMesh(Kind, U);
	const FVector To = DIPartShapes::DirToMesh(Kind, Rotate(U, A, FMath::DegreesToRadians(Deg)));
	// The signed angle from From to To about Axis.
	const double Ang = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), Axis), FVector::DotProduct(From, To));
	return FQuat(Axis, Ang);
}

// A loose road wheel's tyre air gone (1 - its pressure), kept in its record while it is off her.
const FName AirLostFault(TEXT("airLost"));

// The wheel a sim slot is (wheel0..wheel5), or -1.
int32 WheelOfSlot(const std::string& Slot)
{
	if (Slot.size() != 6 || Slot.compare(0, 5, "wheel") != 0 || Slot[5] < '0' || Slot[5] > '5') return -1;
	return Slot[5] - '0';
}
} // namespace DITeardownDetail
using namespace DITeardownDetail;

UDITeardownComponent::UDITeardownComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
	SetIsReplicatedByDefault(true);
}

void UDITeardownComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDITeardownComponent, Age);
	DOREPLIFETIME(UDITeardownComponent, Gone);
	DOREPLIFETIME(UDITeardownComponent, Bolts);
	DOREPLIFETIME(UDITeardownComponent, Opened);
	DOREPLIFETIME(UDITeardownComponent, bCabUp);
	DOREPLIFETIME(UDITeardownComponent, Jacks);
	DOREPLIFETIME(UDITeardownComponent, Finishes);
	DOREPLIFETIME(UDITeardownComponent, Work);
	DOREPLIFETIME(UDITeardownComponent, WorkPaint);
	DOREPLIFETIME(UDITeardownComponent, FreeWheels);
}

ADITruck* UDITeardownComponent::Truck() const { return Cast<ADITruck>(GetOwner()); }
FName UDITeardownComponent::Kind() const
{
	const ADITruck* T = Truck();
	return T ? T->Kind : NAME_None;
}
const DeadIronWorkshop::Register* UDITeardownComponent::Reg() const { return DIPartShapes::RegisterOf(Kind()); }

void UDITeardownComponent::BeginPlay()
{
	Super::BeginPlay();
	BornAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this)) W->Register(this);
}

void UDITeardownComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this)) W->Unregister(this);
	// (The bolts that fell from her lie where they are: a truck sold or gone leaves them on the floor.)
	Fallen.Reset();
	Super::EndPlay(Reason);
}

// ---- every machine ----

int32 UDITeardownComponent::BoltsOut(FName Part) const
{
	for (const FDIBoltsOut& B : Bolts)
		if (B.Part == Part) return B.Mask;
	return 0;
}

int32 UDITeardownComponent::SlackOf(FName Part) const
{
	for (const FDIBoltsOut& B : Bolts)
		if (B.Part == Part) return B.Slack;
	return 0;
}

double UDITeardownComponent::SpecTorque(FName Part) const
{
	const DeadIronWorkshop::Register* R = Reg();
	const DeadIronWorkshop::Place* P = R ? R->Find(Std(Part)) : nullptr;
	return P ? DeadIronWorkshop::SpecTorque(*P) : 0.0;
}

float UDITeardownComponent::JackLift(int32 Wheel) const
{
	for (const FDIJackAt& J : Jacks)
		if (J.Wheel == Wheel) return J.Lift;
	return -1.f;
}

bool UDITeardownComponent::HasJack(int32 Wheel) const { return JackLift(Wheel) >= 0.f; }

const std::vector<DeadIronSim::JackPlace>& UDITeardownComponent::JackPlaces() const
{
	const ADITruck* T = Truck();
	if (Places.empty() && T && T->Sim()) Places = DeadIronSim::JackPlaces(T->Sim()->Spec(), T->Sim()->Kit());
	return Places;
}

int32 UDITeardownComponent::JackPlaceCount() const { return int32(JackPlaces().size()); }

const UStaticMeshComponent* UDITeardownComponent::JackMeshAt(int32 Place) const
{
	for (int32 i = 0; i < Jacks.Num() && i < JackMeshes.Num(); i++)
		if (Jacks[i].Wheel == Place) return JackMeshes[i];
	return nullptr;
}

UDITeardownComponent* UDITeardownComponent::PlaceNear(const UWorld* W, const FVector& At, float MaxCm, int32& OutPlace, FVector& OutPoint)
{
	UDITeardownComponent* Best = nullptr;
	OutPlace = -1;
	double BestD = FMath::Square(double(MaxCm));
	if (!W) return nullptr;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		if (FVector::DistSquared2D(It->GetActorLocation(), At) > FMath::Square(1200.0)) continue;
		UDITeardownComponent* TD = It->FindComponentByClass<UDITeardownComponent>();
		for (int32 p = 0; TD && p < TD->JackPlaceCount(); p++)
		{
			FVector Pt, Along;
			if (!TD->JackPlaceAt(p, Pt, Along)) continue;
			const double D = FVector::DistSquared2D(Pt, At);
			if (D >= BestD) continue;
			BestD = D;
			Best = TD;
			OutPlace = p;
			OutPoint = Pt;
		}
	}
	return Best;
}

int32 UDITeardownComponent::JackPlaceWheel(int32 Place) const
{
	const auto& P = JackPlaces();
	return Place >= 0 && Place < int32(P.size()) ? P[size_t(Place)].Wheel : -1;
}

bool UDITeardownComponent::HasStand(int32 Place, float* OutHeadZ) const
{
	for (const TPair<int32, float>& S : Stands)
		if (S.Key == Place)
		{
			if (OutHeadZ) *OutHeadZ = S.Value;
			return true;
		}
	return false;
}

void UDITeardownComponent::FindStands()
{
	// The stands on the floor under her points: each holds her at the point it stands under.
	Stands.Reset();
	uint32 Mask = 0;
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (G)
		for (const UDIGearSubsystem::FStandAt& S : G->StandsDown())
		{
			if (FVector::DistSquared2D(S.Head, GetOwner()->GetActorLocation()) > FMath::Square(1000.0)) continue;
			int32 Best = -1;
			double BestD = FMath::Square(DeadIronGear::StandHoldsCm);
			for (int32 p = 0; p < JackPlaceCount(); p++)
			{
				FVector Pt, Along;
				if (!JackPlaceAt(p, Pt, Along)) continue;
				const double D = FVector::DistSquared2D(Pt, S.Head);
				// (Under the point: its head below it, not standing beside her higher than she is.)
				if (D < BestD && S.Head.Z < Pt.Z + 10.0)
				{
					BestD = D;
					Best = p;
				}
			}
			if (Best < 0 || HasStand(Best)) continue;
			Stands.Add(TPair<int32, float>(Best, float(S.Head.Z)));
			if (Best < 32) Mask |= 1u << uint32(Best);
		}
	if (Mask != StandMask)
	{
		StandMask = Mask;
		MirrorRules();
	}
}

FString UDITeardownComponent::JackPlaceName(int32 Place) const
{
	const auto& P = JackPlaces();
	return Place >= 0 && Place < int32(P.size()) ? FString(UTF8_TO_TCHAR(P[size_t(Place)].Name.c_str())) : FString();
}

float UDITeardownComponent::JackLoadTonnes(int32 Place) const
{
	const ADITruck* T = Truck();
	const auto& P = JackPlaces();
	if (!T || !T->Sim() || Place < 0 || Place >= int32(P.size())) return 0.f;
	return float(DeadIronSim::JackLoadTonnes(T->Sim()->Spec().Mass, P[size_t(Place)].Lifts, int32(T->Sim()->Kit().Mounts.size())));
}

float UDITeardownComponent::JackRatedHere() const
{
	// (The heavy lift trolley jack's boost is its rating, 20 t, within its reach; 1 with none: the hand jack's.)
	const AActor* O = GetOwner();
	const float Heavy = UDIUpgradeSubsystem::Boost(this, TEXT("jackTonnes"), O ? O->GetActorLocation() : FVector::ZeroVector);
	return FMath::Max(float(DeadIronSim::HandJackTonnes), Heavy);
}

FString UDITeardownComponent::JackTooHeavy(int32 Place) const
{
	const float Load = JackLoadTonnes(Place), Rated = JackRatedHere();
	if (DeadIronSim::JackTakes(Rated, Load)) return FString();
	if (Rated <= float(DeadIronSim::HandJackTonnes) + 0.01f)
		return FString::Printf(TEXT("Too heavy for the hand jack here: %.1f t on this point, it lifts %.0f t. Jack an axle end, or use the heavy lift trolley jack in the shed (the order book's Upgrades page)"), Load, Rated);
	return FString::Printf(TEXT("Too heavy even for the heavy lift jack: %.1f t on this point, it lifts %.0f t. Jack an axle end"), Load, Rated);
}

bool UDITeardownComponent::JackPlaceAt(int32 Place, FVector& OutAt, FVector& OutAlong) const
{
	const ADITruck* T = Truck();
	const auto& P = JackPlaces();
	if (!T || Place < 0 || Place >= int32(P.size())) return false;
	const DeadIronSim::JackPlace& J = P[size_t(Place)];
	const FTransform& X = T->GetActorTransform();
	OutAt = X.TransformPosition(DITruckFrame::ToUnreal(J.P));
	OutAlong = X.TransformVectorNoScale(DITruckFrame::ToUnreal(J.Along)).GetSafeNormal2D();
	return true;
}

const FDIPartFinish* UDITeardownComponent::FinishOf(FName Part) const
{
	for (const FDIPartFinish& F : Finishes)
		if (F.Part == Part) return &F;
	return nullptr;
}

UStaticMeshComponent* UDITeardownComponent::MeshOf(FName Part) const
{
	const ADITruck* T = Truck();
	return T ? T->PartMesh(Part) : nullptr;
}

float UDITeardownComponent::BoltTime() const { return float(Rules.BoltTime()); }

void UDITeardownComponent::MirrorRules()
{
	if (!Rules.Reg)
	{
		Rules.Reg = Reg();
		if (!Rules.Reg) return;
	}
	Rules.Age = Age;
	Rules.Gone.clear();
	for (FName G : Gone) Rules.Gone.push_back(Std(G));
	Rules.Unbolted.clear();
	Rules.Slack.clear();
	for (const FDIBoltsOut& B : Bolts)
	{
		if (B.Mask) Rules.Unbolted[Std(B.Part)] = uint32(B.Mask);
		if (B.Slack) Rules.Slack[Std(B.Part)] = uint32(B.Slack);
	}
	Rules.Opened.clear();
	for (FName O : Opened) Rules.Opened.insert(Std(O));
	Rules.bCabUp = bCabUp;
	// (A jack at an axle's middle or a sill lifts more than one wheel: each counts as jacked.)
	Rules.Jacked.clear();
	const auto& P = JackPlaces();
	for (const FDIJackAt& J : Jacks)
		if (J.Wheel >= 0 && J.Wheel < int32(P.size()))
			for (int32 i = 0; i < 32; i++)
				if (P[size_t(J.Wheel)].Lifts & (1u << unsigned(i))) Rules.Jacked.insert(i);
	// (And on an axle stand there: held up as well as on a jack.)
	for (const TPair<int32, float>& S : Stands)
		if (S.Key >= 0 && S.Key < int32(P.size()))
			for (int32 i = 0; i < 32; i++)
				if (P[size_t(S.Key)].Lifts & (1u << unsigned(i))) Rules.Jacked.insert(i);
	Rules.WheelLoad.assign(32, 1e9);
	for (int32 i = 0; i < 32; i++)
		if (FreeWheels & (1 << i)) Rules.WheelLoad[size_t(i)] = 0;
}

FString UDITeardownComponent::WhyBlocked(FName Part) const { return UTF8_TO_TCHAR(Rules.WhyBlocked(Std(Part)).c_str()); }

FString UDITeardownComponent::TakeOffRefusal(FName Part, bool bCrane) const
{
	if (!Rules.Reg) return TEXT("No parts register for her");
	std::vector<std::string> Blocking;
	const ERefusal R = Rules.CanTakeOff(Std(Part), bCrane, &Blocking);
	// (Jacked, but not yet high enough that her wheel is off the floor: say so, not "jack it up".)
	if (R == ERefusal::NotJacked)
		if (const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part)))
			if (P->Wheel >= 0 && Rules.Jacked.count(P->Wheel)) return TEXT("Pump the jack higher: her wheel still takes her weight");
	return R == ERefusal::None ? FString() : Why(R, Blocking, Kind(), Rules);
}

FName UDITeardownComponent::HandFirst(FName Part) const
{
	if (!Rules.Reg) return NAME_None;
	std::vector<std::string> Blocking;
	if (Rules.CanTakeOff(Std(Part), false, &Blocking) == ERefusal::None) return NAME_None;
	for (const std::string& B : Blocking)
	{
		const DeadIronWorkshop::Place* Q = Rules.Reg->Find(B);
		if (!Q || !Q->Bolts.empty() || Q->bHinged || IsGone(Un(B))) continue;
		if (Rules.CanTakeOff(B, false) == ERefusal::None) return Un(B);
	}
	return NAME_None;
}

FString UDITeardownComponent::FitRefusal(FName FromKind, FName Part) const
{
	if (!Rules.Reg) return TEXT("No parts register for her");
	std::vector<std::string> Blocking;
	const ERefusal R = Rules.CanFit(Std(FromKind), Std(Part), &Blocking);
	if (R != ERefusal::None) return Why(R, Blocking, Kind(), Rules);
	// (Tyre upgrades go on with the shed's tyre changer: the person, 7 Dec 2026. Sim/Bench/Tyres.h.)
	if (const DeadIronVehicleUpgrades::Upgrade* U = UDIVehicleUpgradeSubsystem::Upgrades().OfPlace(Std(Part)))
		if (U->Slot == "tyres" && !ADITyreChanger::Owned(this))
			return TEXT("New tyres go on with a tyre changer: buy one for the shed (Upgrades) first");
	return FString();
}

FTransform UDITeardownComponent::PlaceTransform(FName Part) const
{
	const UStaticMeshComponent* C = MeshOf(Part);
	if (!C || !C->GetAttachParent()) return Truck() ? Truck()->GetActorTransform() : FTransform::Identity;
	// Where it sits shut (a hinged panel's swing left out).
	return FTransform(HalfRound, C->GetRelativeLocation()) * C->GetAttachParent()->GetComponentTransform();
}

FName UDITeardownComponent::PartAt(const FVector& Start, const FVector& Dir, double MaxDist, double& OutDist, FVector* OutNormal) const
{
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	FName Best = NAME_None;
	OutDist = MaxDist;
	if (!R) return Best;
	auto Try = [&](const std::string& Id)
	{
		const FName N = Un(Id);
		if (IsGone(N)) return;
		const UStaticMeshComponent* C = MeshOf(N);
		if (!ADITruck::PartShown(C)) return;
		// (Its bounds first: most parts are nowhere near the line.)
		const FBoxSphereBounds B = C->Bounds;
		const FVector ToMid = B.Origin - Start;
		const double Along = FVector::DotProduct(ToMid, Dir);
		if (Along < -B.SphereRadius || Along > OutDist + B.SphereRadius) return;
		if ((ToMid - Dir * Along).SizeSquared() > FMath::Square(B.SphereRadius)) return;
		const FDIPartShape* S = DIPartShapes::ShapeOf(Kind(), N, C->GetStaticMesh());
		if (!S) return;
		double D = 0;
		FVector Nrm;
		if (DIPartShapes::Trace(*S, C, Start, Dir, OutDist, D, &Nrm) && D < OutDist)
		{
			OutDist = D;
			Best = N;
			if (OutNormal) *OutNormal = Nrm;
		}
	};
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (!P.bLeftOff) Try(P.Id);
	for (const DeadIronWorkshop::Fixed& F : R->Shells)
		if (!F.bFrame) Try(F.Id);
	// (Her frame, cab floor and bed only when no part or panel is in the way: it runs under everything.)
	if (Best.IsNone())
		for (const DeadIronWorkshop::Fixed& F : R->Shells)
			if (F.bFrame) Try(F.Id);
	return Best;
}

// (cm) How far behind the front ring another still counts as at the front: a wheel's nuts sit in its dish, a fitted
// tyre's fixings stand a few cm proud of them.
static constexpr double RingDepth = 7.0;

FName UDITeardownComponent::RingAt(const FVector& Start, const FVector& Dir, double MaxDist, double Within, DeadIronWorkshop::ETool Tool, double& OutDist) const
{
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	FName Best = NAME_None;
	OutDist = MaxDist;
	if (!R) return Best;
	// Every ring near the line, then the one aimed at: of those at the front (the nearest along the line, and any
	// within a hand's depth behind it), the one the line passes closest to. Taken by nearness along the line
	// alone, a wheel's nuts (five on a 15 cm circle, all within 8 cm of the line) and a fitted tyre's own fixings
	// in front of them won the aim over the nut looked at (the person, 0.13.0: "some bolts dont highlight on the
	// wheel of lochaber scout").
	struct FCand { FName Part; double Along, Off; };
	TArray<FCand, TInlineAllocator<16>> Cands;
	const double Search = MaxDist;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.bLeftOff || P.Bolts.empty() || P.Fixing == DeadIronWorkshop::EFixing::Hand || DeadIronWorkshop::ToolFor(P) != Tool) continue;
		const FName N = Un(P.Id);
		if (IsGone(N)) continue;
		const UStaticMeshComponent* C = MeshOf(N);
		if (!ADITruck::PartShown(C)) continue;
		// (Its bounds first: most parts are nowhere near the line.)
		const FBoxSphereBounds B = C->Bounds;
		const FVector ToMid = B.Origin - Start;
		const double Mid = FVector::DotProduct(ToMid, Dir);
		if (Mid < -B.SphereRadius - Within || Mid > Search + B.SphereRadius + Within) continue;
		if ((ToMid - Dir * Mid).SizeSquared() > FMath::Square(B.SphereRadius + Within)) continue;
		for (int32 i = 0; i < int32(P.Bolts.size()); i++)
		{
			const FVector At = BoltAt(N, i);
			const double Along = FVector::DotProduct(At - Start, Dir);
			if (Along <= 0.0 || Along >= Search) continue;
			const double Off = FVector::Dist(At, Start + Dir * Along);
			if (Off > Within) continue;
			Cands.Add({N, Along, Off});
		}
	}
	double Front = Search;
	for (const FCand& C : Cands) Front = FMath::Min(Front, C.Along);
	double BestOff = TNumericLimits<double>::Max();
	for (const FCand& C : Cands)
	{
		if (C.Along > Front + RingDepth || C.Off >= BestOff) continue;
		BestOff = C.Off;
		Best = C.Part;
		OutDist = C.Along;
	}
	return Best;
}

int32 UDITeardownComponent::BoltNear(FName Part, const FVector& Start, const FVector& Dir, double Within) const
{
	const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind(), Part);
	const UStaticMeshComponent* C = MeshOf(Part);
	if (!P || !C) return -1;
	int32 Best = -1;
	double BestD = Within;
	for (int32 i = 0; i < int32(P->Bolts.size()); i++)
	{
		const FVector At = BoltAt(Part, i);
		const double Along = FVector::DotProduct(At - Start, Dir);
		if (Along < 0) continue;
		const double D = FVector::Dist(At, Start + Dir * Along);
		if (D < BestD)
		{
			BestD = D;
			Best = i;
		}
	}
	return Best;
}

// ---- host ----

void UDITeardownComponent::HostStart()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_HostStart);
	ADITruck* T = Truck();
	const DeadIronWorkshop::Register* R = Reg();
	if (!T || !R || !T->SimState() || !T->Sim()) return;
	bStarted = true;
	Rules.Start(*R, Age);
	Rules.WheelLoad.assign(T->SimState()->Wheels.size(), 1e9);
	// Her parts as she comes, old paint, rust and dirt on them: each paintable place and her shell.
	HostFinish.Reset();
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (P.Paintable() && !Rules.IsGone(P.Id)) HostFinish.Add(Un(P.Id), DIWorkshopLook::Starting(Un(P.Id), Age).ToSim());
	for (const DeadIronWorkshop::Fixed& F : R->Shells) HostFinish.Add(Un(F.Id), DIWorkshopLook::Starting(Un(F.Id), Age).ToSim());
	// (V3 M7b, Docs/V3.md) The Surveyor III comes with its air brake kit on: compressor, reservoir and line.
	if (const DeadIronV3::Variant* V = T->Pilot(); V && V->bMech)
		for (const TCHAR* Air : {TEXT("airCompressor"), TEXT("airTank"), TEXT("airLine")}) OnAtStart.AddUnique(FName(Air));
	// What was asked on before she started (a vehicle upgrade she arrives with): on her as she comes.
	for (FName On : OnAtStart)
		if (const DeadIronWorkshop::Place* P = R->Find(Std(On)))
		{
			Rules.Gone.erase(std::remove(Rules.Gone.begin(), Rules.Gone.end(), P->Id), Rules.Gone.end());
			if (P->Paintable()) HostFinish.Add(On, DIWorkshopLook::Starting(On, Age).ToSim());
		}
	OnAtStart.Reset();
	// (A converted engine asked for before she started.)
	if (!PendingEngine.IsNone() && Rules.SetEngine(Std(PendingEngine)))
		for (const DeadIronWorkshop::Place& P : R->Places)
		{
			const FName Id = Un(P.Id);
			if (Rules.IsGone(P.Id)) HostFinish.Remove(Id);
			else if (P.Paintable() && !HostFinish.Contains(Id)) HostFinish.Add(Id, DIWorkshopLook::Starting(Id, Age).ToSim());
		}
	PendingEngine = NAME_None;
	// (Each part its own rust and rust-through, and an old wreck's dents: Docs/Condition.md.)
	// (Tests: -DIConditionSeed=<n> deals every truck from the same seed, so a check sees the same look each launch:
	// the shed's frame rate hung on whether the workfx check's Ranger came out glossy or rusty, 14 Dec.)
	int32 Seed = int32(GetTypeHash(T->GetFName()) & 0x7fffffff);
	FParse::Value(FCommandLine::Get(), TEXT("-DIConditionSeed="), Seed);
	UDIConditionSubsystem::DealStart(Kind(), Age, Seed, HostFinish);
	// (After the deal, which reads the dentable parts' condition shapes side by side: every part's shape read ahead, off the game thread: the bolts, the hands' pointing and the condition look
	// all want them, and read on the game thread a kind's first spawn held it ~1 s. Docs/Performance.md.)
	{
		TArray<TPair<FName, const UStaticMesh*>> Parts;
		for (const DeadIronWorkshop::Place& P : R->Places)
			if (const UStaticMeshComponent* PM = T->PartMesh(Un(P.Id)); PM && PM->GetStaticMesh())
				Parts.Add(TPair<FName, const UStaticMesh*>(Un(P.Id), PM->GetStaticMesh()));
		DIPartShapes::Warm(Kind(), Parts);
	}
	HostPublish(true);
	HostToSim();
}

FString UDITeardownComponent::HostSaveText() const
{
	return UTF8_TO_TCHAR(DeadIronSave::SaveTeardown(Rules).c_str());
}

TMap<FName, FString> UDITeardownComponent::HostSaveFinishes() const
{
	TMap<FName, FString> Out;
	for (const auto& KV : HostFinish) Out.Add(KV.Key, UTF8_TO_TCHAR(DeadIronSave::SaveFinish(KV.Value).c_str()));
	return Out;
}

bool UDITeardownComponent::HostLoad(const FString& Text, const TMap<FName, FString>& FinishTexts)
{
	if (!bStarted || !Rules.Reg) return false;
	if (!DeadIronSave::LoadTeardown(std::string(TCHAR_TO_UTF8(*Text)), Rules)) return false;
	Age = float(Rules.Age);
	// (Every finish she had: the saved one over her starting one. A part that's off her now has none on her:
	// its finish went with it.)
	for (const TPair<FName, FString>& KV : FinishTexts)
	{
		DeadIronWorkshop::PartFinish& F = HostFinish.FindOrAdd(KV.Key);
		DeadIronSave::LoadFinish(std::string(TCHAR_TO_UTF8(*KV.Value)), F);
	}
	TArray<FName> Drop;
	for (const auto& KV : HostFinish)
		if (!FinishTexts.Contains(KV.Key) && Rules.IsGone(Std(KV.Key))) Drop.Add(KV.Key);
	for (const FName D : Drop) HostFinish.Remove(D);
	HostPublish(true);
	HostToSim();
	return true;
}

void UDITeardownComponent::HostPublish(bool bFinishes)
{
	Gone.Reset();
	for (const std::string& G : Rules.Gone) Gone.Add(Un(G));
	Bolts.Reset();
	// (One row a place with bolts out or slack.)
	std::set<std::string> PlaceIds;
	for (const auto& KV : Rules.Unbolted)
		if (KV.second) PlaceIds.insert(KV.first);
	for (const auto& KV : Rules.Slack)
		if (KV.second) PlaceIds.insert(KV.first);
	for (const std::string& Id : PlaceIds)
	{
		FDIBoltsOut B;
		B.Part = Un(Id);
		B.Mask = int32(Rules.BoltsOut(Id));
		B.Slack = int32(Rules.SlackOf(Id));
		Bolts.Add(B);
	}
	Opened.Reset();
	for (const std::string& O : Rules.Opened) Opened.Add(Un(O));
	bCabUp = Rules.bCabUp;
	if (bFinishes)
	{
		Finishes.Reset();
		for (const auto& KV : HostFinish) Finishes.Add(FDIPartFinish::FromSim(KV.Key, KV.Value));
	}
	ShowAll();
}

void UDITeardownComponent::HostToSim()
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S || !Rules.Reg) return;
	// Her places gone from her (the sim's other slots, if it keeps any, left as they are). What the sim is
	// told is gone follows the engine in her: the diesel engine is her "engine" to it, and a part for the other
	// fuel isn't hers to miss (Docs/DieselConversion.md).
	std::vector<std::string> Kept;
	for (const std::string& G : S->Gone)
		if (!Rules.Reg->Find(G)) Kept.push_back(G);
	for (const std::string& G : Rules.Reg->SimGone(Rules.Gone)) Kept.push_back(G);
	S->Gone = Kept;
	S->MassOff = Rules.MassOff();
	// Her places with a fixing out (the sim reads it for her spark and glow plugs: one screwed out is open).
	S->Loosened.clear();
	for (const auto& KV : Rules.Unbolted)
		if (KV.second && !Rules.IsGone(KV.first)) S->Loosened.push_back(KV.first);
}

FString UDITeardownComponent::HostTurnBolt(FName Part, int32 Bolt, bool bOut, DeadIronWorkshop::ETool Tool, double Nm)
{
	if (!bStarted) return TEXT("Not ready");
	const ERefusal R = Rules.TurnBolt(Std(Part), Bolt, bOut, Tool, Nm);
	if (R != ERefusal::None)
	{
		// (Something to do first: say what, by name, as the grey ring's label does.)
		FString First = WhyBlocked(Part);
		if (!First.IsEmpty())
		{
			First[0] = FChar::ToUpper(First[0]);
			return First;
		}
		return Why(R, {}, Kind(), Rules);
	}
	HostPublish(false);
	// (The sim reads a fixing out as open: her sump plug undone runs her oil out, Docs/OilChange.md.)
	HostToSim();
	return FString();
}

bool UDITeardownComponent::HostCrackedFree(FName Part, int32 Bolt)
{
	bool bAgain = false;
	HostUndoneOnce.Add(FString::Printf(TEXT("%s#%d"), *Part.ToString(), Bolt), &bAgain);
	if (bAgain) return false;
	// (Rust 0.2 and under: they come undone quietly; most of a badly rusted part's crack.)
	const DeadIronWorkshop::PartFinish* F = HostFinish.Find(Part);
	const double Chance = FMath::Clamp(((F ? F->Rust : 0.0) - 0.2) / 0.5, 0.0, 0.85);
	return FMath::FRand() < Chance;
}

FString UDITeardownComponent::HostTighten(FName Part, int32 Bolt, double Nm)
{
	if (!bStarted) return TEXT("Not ready");
	const ERefusal R = Rules.Tighten(Std(Part), Bolt, Nm);
	if (R != ERefusal::None)
	{
		// (Something to do first: say what, by name, as the grey ring's label does.)
		FString First = WhyBlocked(Part);
		if (!First.IsEmpty())
		{
			First[0] = FChar::ToUpper(First[0]);
			return First;
		}
		return Why(R, {}, Kind(), Rules);
	}
	HostPublish(false);
	return FString();
}

FString UDITeardownComponent::HostTakeOff(FName Part, bool bCrane, ADILoosePart*& OutLoose)
{
	OutLoose = nullptr;
	ADITruck* T = Truck();
	if (!bStarted || !T) return TEXT("Not ready");
	std::vector<std::string> Blocking;
	const ERefusal Can = Rules.CanTakeOff(Std(Part), bCrane, &Blocking);
	if (Can != ERefusal::None) return Why(Can, Blocking, Kind(), Rules);
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	UStaticMeshComponent* C = MeshOf(Part);
	if (!P || !C || !C->GetStaticMesh()) return TEXT("Her model for that part isn't imported");
	// Off her, a thing of its own where it was on her.
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform At(C->GetComponentQuat(), C->GetComponentLocation());
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), At, SP);
	if (!L) return TEXT("Couldn't lift it");
	Rules.TakeOff(Std(Part), bCrane);
	DeadIronWorkshop::PartFinish F;
	if (const DeadIronWorkshop::PartFinish* Had = HostFinish.Find(Part)) F = *Had;
	HostFinish.Remove(Part);
	L->HostInit(Kind(), Part, C->GetStaticMesh(), float(P->Mass), FDIPartFinish::FromSim(NAME_None, F));
	// What the sim knew of it (its wear, its faults: a fouled plug, a seized starter) goes with it.
	if (DeadIronSim::TruckState* S = T->SimState())
	{
		const std::string Slot = Rules.Reg->SimSlot(Std(Part));
		const DeadIronSim::FittedPart Rec = S->TakePart(Slot.c_str());
		TArray<FDIPartFault> Faults;
		for (const auto& Fa : Rec.Faults)
			if (Fa.Amount > 0) Faults.Add({FName(UTF8_TO_TCHAR(Fa.Name.c_str())), float(Fa.Amount)});
		// (A road wheel takes its tyre's air with it: a punctured one stays flat wherever it goes, the spare
		// off the back door comes up full. The person, 7 Dec 2026.)
		const int32 W = WheelOfSlot(Slot);
		if (W >= 0 && size_t(W) < S->Wheels.size() && S->Wheels[size_t(W)].Pressure < 1)
			Faults.Add({AirLostFault, float(1 - S->Wheels[size_t(W)].Pressure)});
		L->HostSetRecord(float(Rec.Wear), Faults);
	}
	// (Game loop L0) Who it is goes with it, and her history notes the place empty.
	UDILoopSubsystem::HostPartOff(T, Part, L);
	// Its work map goes with it.
	L->HostTakeWork(Part, Work, WorkPaint);
	Maps.Remove(Part);
	if (!bCrane) L->HostDrop();
	OutLoose = L;
	HostPublish(true);
	HostToSim();
	return FString();
}

FString UDITeardownComponent::HostStrip(FName Part, bool bLoose, ADILoosePart*& OutLoose)
{
	OutLoose = nullptr;
	ADITruck* T = Truck();
	if (!bStarted || !T || !Rules.Reg) return TEXT("Not ready");
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	if (!P || Rules.IsGone(P->Id)) return TEXT("Not on her");
	UStaticMeshComponent* C = MeshOf(Part);
	DeadIronWorkshop::PartFinish F;
	if (const DeadIronWorkshop::PartFinish* Had = HostFinish.Find(Part)) F = *Had;
	ADILoosePart* L = nullptr;
	if (bLoose && C && C->GetStaticMesh())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(C->GetComponentQuat(), C->GetComponentLocation()), SP);
		if (L) L->HostInit(Kind(), Part, C->GetStaticMesh(), float(P->Mass), FDIPartFinish::FromSim(NAME_None, F));
	}
	Rules.Strip(P->Id);
	HostFinish.Remove(Part);
	if (DeadIronSim::TruckState* S = T->SimState())
	{
		const DeadIronSim::FittedPart Rec = S->TakePart(Rules.Reg->SimSlot(P->Id).c_str());
		if (L)
		{
			TArray<FDIPartFault> Faults;
			for (const auto& Fa : Rec.Faults)
				if (Fa.Amount > 0) Faults.Add({FName(UTF8_TO_TCHAR(Fa.Name.c_str())), float(Fa.Amount)});
			L->HostSetRecord(float(Rec.Wear), Faults);
		}
	}
	UDILoopSubsystem::HostPartOff(T, Part, L);
	Maps.Remove(Part);
	if (L) L->HostDrop();
	OutLoose = L;
	HostPublish(true);
	HostToSim();
	return FString();
}

FString UDITeardownComponent::HostFit(ADILoosePart* Loose, FName Into)
{
	if (!bStarted || !Loose) return TEXT("Not ready");
	// (A spark or glow plug goes into whichever of her holes for one it was offered to: Docs/SparkPlugs.md.)
	const FName Part = Into.IsNone() ? FitPlace(Loose->Kind(), Loose->Part(), nullptr) : Into;
	if (Part.IsNone()) return TEXT("Every hole of hers for one has one in");
	// (Smashed glass doesn't go back on: Docs/Physics.md "Breakage".)
	if (Loose->IsSmashed()) return TEXT("It's smashed. Order a new one from the parts book");
	if (Into != NAME_None && Into != Loose->Part())
	{
		const DeadIronWorkshop::Place* Own = DIPartShapes::PlaceOf(Loose->Kind(), Loose->Part());
		const DeadIronWorkshop::Place* There = Rules.Reg ? Rules.Reg->Find(Std(Into)) : nullptr;
		if (!Own || !There || Own->Swap.empty() || Own->Swap != There->Swap) return TEXT("That doesn't go there");
	}
	std::vector<std::string> Blocking;
	const ERefusal Can = Rules.CanFit(Std(Loose->Kind()), Std(Part), &Blocking);
	if (Can != ERefusal::None) return Why(Can, Blocking, Kind(), Rules);
	Rules.Fit(Std(Loose->Kind()), Std(Part));
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	if (P && P->Paintable()) HostFinish.Add(Part, Loose->Finish().ToSim());
	// Its work map back on her (another kind's points wouldn't match hers).
	Maps.Remove(Part);
	if (Loose->Kind() == Kind() && P && P->Paintable())
	{
		Loose->HostGiveWork(Work, WorkPaint);
		Maps.FromRep(Kind(), Work, WorkPaint);   // (the host lays her arrays into its maps like anyone)
	}
	else
	{
		Work.RemoveAll([&](const FDIWorkChunk& W) { return W.Part == Part; });
		WorkPaint.RemoveAll([&](const FDIWorkPaint& W) { return W.Part == Part; });
	}
	// Its own record into her slot: a new plug in place of a fouled one mends it.
	if (ADITruck* Tk = Truck())
		if (DeadIronSim::TruckState* S = Tk->SimState())
		{
			DeadIronSim::FittedPart Rec;
			Rec.Slot = Rules.Reg->SimSlot(Std(Part));
			Rec.Wear = Loose->Wear();
			double AirLost = 0;
			for (const FDIPartFault& Fa : Loose->Faults())
			{
				if (Fa.Name == AirLostFault)
				{
					AirLost = Fa.Amount;
					continue;
				}
				// (A knock's "cracked" is the label's word; what it does to her is the fault beside it, an oil leak.)
				if (Fa.Name == FName(TEXT("cracked"))) continue;
				Rec.Faults.push_back({Std(Fa.Name), double(Fa.Amount)});
			}
			S->PutPart(Rec);
			// (Its tyre as it came: the spare full, a flat one flat.)
			const int32 W = WheelOfSlot(Rec.Slot);
			if (W >= 0 && size_t(W) < S->Wheels.size()) S->Wheels[size_t(W)].Pressure = FMath::Clamp(1.0 - AirLost, 0.0, 1.0);
			// (Docs/OilLeaks.md: a loose plug or filter is done up by putting it back; a leaking seal is
			// mended as it goes back: a copper washer or a rocker or sump gasket always (endless, 16 Dec 2026),
			// a head gasket set when the fitter has one in their pack or hands.)
			const char* KitId = DeadIronSim::OilLeaks::SealKitFor(Rec.Slot.c_str());
			const bool bEndless = DeadIronSim::OilLeaks::SealKitEndless(KitId);
			UDIKitComponent* Kit = FitterKit(Loose);
			const FName KitKind = *KitId ? FName(UTF8_TO_TCHAR(KitId)) : FName();
			if (DeadIronSim::OilLeaks::Refitted(*S, Rec.Slot.c_str(), bEndless || (Kit && Kit->HasPackedOrCarried(KitKind))) && Kit && !bEndless)
				Kit->HostUsePacked(KitKind);
		}
	// (Game loop L0) Into her history: her own part back, a new one, or one off another truck.
	UDILoopSubsystem::HostPartOn(Truck(), Part, Loose);
	Loose->Destroy();
	HostPublish(true);
	HostToSim();
	return FString();
}

UDIKitComponent* UDITeardownComponent::FitterKit(const ADILoosePart* Loose) const
{
	// Whoever holds it, else the player nearest it (a part laid on its fit spot from the hoist).
	if (APawn* H = Loose ? Loose->Holder() : nullptr)
		if (UDIKitComponent* K = H->FindComponentByClass<UDIKitComponent>()) return K;
	UDIKitComponent* Best = nullptr;
	double BestD = 400.0 * 400.0;
	if (!Loose || !GetWorld()) return nullptr;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		UDIKitComponent* K = It->FindComponentByClass<UDIKitComponent>();
		const double D = FVector::DistSquared(It->GetActorLocation(), Loose->GetActorLocation());
		if (K && D < BestD) BestD = D, Best = K;
	}
	return Best;
}

FName UDITeardownComponent::FitPlace(FName FromKind, FName Part, const FVector* Near) const
{
	if (!Rules.Reg) return Part;
	const DeadIronWorkshop::Place* Own = DIPartShapes::PlaceOf(FromKind, Part);
	if (!Own || Own->Swap.empty()) return Part;
	// Her holes for one of these that are empty, the nearest to Near (or the first).
	FName Best;
	double BestD = 1e30;
	for (const DeadIronWorkshop::Place& Q : Rules.Reg->Places)
	{
		if (Q.Swap != Own->Swap || !Rules.IsGone(Q.Id)) continue;
		const FName Id = Un(Q.Id);
		const double D = Near ? FVector::DistSquared(PlaceTransform(Id).GetLocation(), *Near) : double(&Q - &Rules.Reg->Places[0]);
		if (D < BestD)
		{
			BestD = D;
			Best = Id;
		}
	}
	return Best;
}

FString UDITeardownComponent::HostPutOn(FName Part)
{
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	const DeadIronWorkshop::Place* P = R ? R->Find(Std(Part)) : nullptr;
	if (!P) return Why(ERefusal::NoSuchPart, {}, Kind(), Rules);
	if (!bStarted)
	{
		OnAtStart.AddUnique(Part);
		return FString();
	}
	if (!Rules.IsGone(P->Id)) return FString();
	Rules.Gone.erase(std::remove(Rules.Gone.begin(), Rules.Gone.end(), P->Id), Rules.Gone.end());
	Rules.Unbolted.erase(P->Id);
	if (P->Paintable()) HostFinish.Add(Part, DIWorkshopLook::Starting(Part, Age).ToSim());
	HostPublish(true);
	HostToSim();
	return FString();
}

FName UDITeardownComponent::EngineOn() const
{
	const DeadIronWorkshop::Register* R = Reg();
	if (!R) return NAME_None;
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (R->IsEngine(P) && !IsGone(Un(P.Id))) return P.Id == "engine" ? NAME_None : Un(P.Id);
	return NAME_None;
}

bool UDITeardownComponent::NoEngine() const
{
	const DeadIronWorkshop::Register* R = Reg();
	if (!R) return IsGone(TEXT("engine"));
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (R->IsEngine(P) && !IsGone(Un(P.Id))) return false;
	return R->Find("engine") != nullptr;
}

bool UDITeardownComponent::FuelPartsOn() const
{
	const DeadIronWorkshop::Register* R = Reg();
	if (!R) return false;
	const DeadIronWorkshop::Place* E = nullptr;
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (R->IsEngine(P) && !IsGone(Un(P.Id))) E = &P;
	if (!E) return false;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Fuel.empty() || !P.Upgrade.empty()) continue;
		const FName Id = Un(P.Id);
		const bool bHers = P.Fuel == E->Fuel;
		if (bHers && (IsGone(Id) || BoltsOut(Id) != 0)) return false;
		if (!bHers && !IsGone(Id)) return false;
	}
	return true;
}

FString UDITeardownComponent::HostSetEngine(FName Engine)
{
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	const DeadIronWorkshop::Place* E = R ? R->Find(Std(Engine)) : nullptr;
	if (!E || !R->IsEngine(*E)) return TEXT("That isn't an engine she takes");
	if (!bStarted)
	{
		PendingEngine = Engine;
		return FString();
	}
	if (!Rules.SetEngine(E->Id)) return TEXT("That isn't an engine she takes");
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		const FName Id = Un(P.Id);
		if (Rules.IsGone(P.Id)) HostFinish.Remove(Id);
		else if (P.Paintable() && !HostFinish.Contains(Id)) HostFinish.Add(Id, DIWorkshopLook::Starting(Id, Age).ToSim());
	}
	HostPublish(true);
	HostToSim();
	return FString();
}

FString UDITeardownComponent::HostSetOpen(FName Part, bool bOpen)
{
	if (!bStarted) return TEXT("Not ready");
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	if (!P || !P->bHinged) return TEXT("That doesn't open");
	if (Rules.IsGone(P->Id)) return TEXT("It's off");
	if (P->bCab && Rules.bCabUp) return Why(ERefusal::CabTipped, {}, Kind(), Rules);
	const bool bWas = Rules.IsOpen(Std(Part));
	Rules.SetOpen(Std(Part), bOpen);
	HostPublish(false);
	if (bWas != bOpen) MulticastSwung(Part, bOpen);
	return FString();
}

void UDITeardownComponent::MulticastSwung_Implementation(FName Part, bool bOpen)
{
	// (The person, 15 Dec 2026: "a creak (when pressed) and a slam when closed": the click creaks it whichever way
	// it goes; ShowHinges slams it when it gets there.)
	PlayDoorSound(Part, false);
}

void UDITeardownComponent::PlayDoorSound(FName Part, bool bSlam)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	const DeadIronWorkshop::Place* P = R ? R->Find(Std(Part)) : nullptr;
	const UStaticMeshComponent* C = MeshOf(Part);
	if (!P || !C) return;
	const ADITruck* T = Truck();
	const DeadIronWorkshop::EDoorVoice V = DeadIronWorkshop::DoorVoiceOf(*P, T && T->IsTrailer());
	int32& Last = bSlam ? LastSlam : LastCreak;
	Last = DeadIronWorkshop::NextDoorTake(Last, FMath::RandRange(0, DeadIronWorkshop::DoorTakes - 2));
	const FString Name = UTF8_TO_TCHAR(DeadIronWorkshop::DoorSoundName(bSlam, V, Last).c_str());
	// (A sound of the player's own hand: never the one Unreal drops when its voices run short. 0.13.0: "no sounds
	// when i interact with doors, bonnet or boot". A slam carries as far as a tool's knock; a creak is a hand's.)
	if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name))
	{
		S->Priority = FMath::Max(S->Priority, 3.f);
		DISoundReach::PlayAt(this, S, C->Bounds.Origin, bSlam ? DeadIronSim::EReach::Tool : DeadIronSim::EReach::Hand, bSlam ? 0.85f : 0.7f,
							 FMath::FRandRange(0.96f, 1.04f));
	}
}

FString UDITeardownComponent::HostSetCabUp(bool bUp)
{
	if (!bStarted) return TEXT("Not ready");
	// (Only a kind with no bonnet tips her cab to get at the engine.)
	bool bHasBonnet = false;
	for (const DeadIronWorkshop::Place& P : Rules.Reg->Places)
		if (P.Drawn == DeadIronWorkshop::EDrawn::Bonnet || P.Drawn == DeadIronWorkshop::EDrawn::Lid) bHasBonnet = true;
	if (bHasBonnet) return TEXT("The cab doesn't tip");
	if (ADITruck* T = Truck(); T && bUp && (T->GetController() || T->HasRiders())) return TEXT("Everyone out of the cab before it tips");
	Rules.bCabUp = bUp;
	HostPublish(false);
	return FString();
}

FString UDITeardownComponent::HostJack(int32 Wheel, bool bOn)
{
	ADITruck* T = Truck();
	if (!bStarted || !T || !T->SimState()) return TEXT("Not ready");
	if (Wheel < 0 || Wheel >= JackPlaceCount()) return TEXT("No jacking point there");
	if (bOn)
	{
		if (HasJack(Wheel)) return TEXT("There's a jack under it already");
		// (Each jack has its rating: the person, 2026-12-03, "based on a weight capacity".)
		if (const FString Heavy = JackTooHeavy(Wheel); !Heavy.IsEmpty()) return Heavy;
		// Held up at two places at once, or four with the shed's extra axle stands near (Upgrades/,
		// Docs/Upgrades.md: the "stands" boost).
		const int32 Most = StandsHere();
		if (Jacks.Num() >= Most)
		{
			const UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this);
			if (Most > 2 || (U && U->Owns(TEXT("axle_stands"))))
				return FString::Printf(TEXT("She's held up at %d places already: let one down first%s"), Most, Most > 2 ? TEXT("") : TEXT(" (the axle stands are in the shed)"));
			return TEXT("She's held up at two places already: let one down first. Axle stands and engine stand (the order book's Upgrades page) hold her at four");
		}
		FDIJackAt J;
		J.Wheel = int8(Wheel);
		J.Lift = 0.f;
		Jacks.Add(J);
	}
	else
	{
		const float Lift = JackLift(Wheel);
		if (Lift < 0.f) return TEXT("No jack there");
		if (Lift > 0.01f) return TEXT("Let it down first");
		Jacks.RemoveAll([Wheel](const FDIJackAt& J) { return J.Wheel == Wheel; });
		if (Wheel < int32(T->SimState()->Wheels.size())) T->SimState()->Wheels[size_t(Wheel)].Jack = -1;
	}
	MirrorRules();
	ShowJacks();
	return FString();
}

int32 UDITeardownComponent::StandsHere() const
{
	const AActor* T = GetOwner();
	return FMath::RoundToInt(2.f * UDIUpgradeSubsystem::Boost(this, TEXT("stands"), T ? T->GetActorLocation() : FVector::ZeroVector));
}

void UDITeardownComponent::HostPumpJack(int32 Wheel, float Rate, float Dt)
{
	ADITruck* T = Truck();
	if (!T || !T->Sim()) return;
	const auto& J = T->Sim()->Spec().Running.Jack;
	for (FDIJackAt& A : Jacks)
		if (A.Wheel == Wheel)
		{
			// (Too heavy for the jacks here now, say the heavy one taken out of reach: it comes down, never up.)
			if (Rate > 0 && !JackTooHeavy(Wheel).IsEmpty()) continue;
			const double Speed = Rate > 0 ? J.Lift : J.Lower;
			A.Lift = float(FMath::Clamp(A.Lift + Rate * Speed * Dt, 0.0, J.Most));
		}
}

bool UDITeardownComponent::HostApplyJob(FName Part, const DeadIronWorkshop::Job& J, FString& OutText)
{
	DeadIronWorkshop::PartFinish* F = HostFinish.Find(Part);
	if (!F)
	{
		OutText = TEXT("Nothing on it takes paint");
		return false;
	}
	const std::string Bad = DeadIronWorkshop::Check(*F, J);
	if (!Bad.empty())
	{
		OutText = UTF8_TO_TCHAR(Bad.c_str());
		return false;
	}
	OutText = UTF8_TO_TCHAR(DeadIronWorkshop::Apply(*F, J, std::string(TCHAR_TO_UTF8(*DIPartShapes::Label(Kind(), Part)))).c_str());
	HostPublish(true);
	if (UDITruckLoop* Loop = UDITruckLoop::Of(Truck())) Loop->HostWorked(Part);
	return true;
}

bool UDITeardownComponent::HostWork(FName Part, const DeadIronWorkshop::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt, FString& OutText)
{
	const DeadIronWorkshop::PartFinish* F = HostFinish.Find(Part);
	if (!F)
	{
		OutText = TEXT("Nothing on it takes paint");
		return false;
	}
	const std::string Bad = DeadIronWorkshop::Check(*F, J);
	// (A part already clean steel can still be gone over: it changes nothing.)
	if (!Bad.empty() && J.Act != DeadIronWorkshop::EAct::Blast)
	{
		OutText = UTF8_TO_TCHAR(Bad.c_str());
		return false;
	}
	Maps.HostLay(Kind(), Part, J, Idx, Amt, Work, WorkPaint);
	if (UDITruckLoop* Loop = UDITruckLoop::Of(Truck())) Loop->HostWorked(Part);
	return true;
}

void UDITeardownComponent::OnRep_Work()
{
	// (Her kind can come after her work: laid in once it's known.)
	bWorkWaiting = Kind().IsNone();
	if (!bWorkWaiting) Maps.FromRep(Kind(), Work, WorkPaint);
}

void UDITeardownComponent::ShowWork(float Dt)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_ShowWork);
	TArray<FName> Parts;
	ADITruck* T = Truck();
	if (!T || !Maps.TakeChanged(Dt, Parts)) return;
	for (const FName& P : Parts)
	{
		UStaticMeshComponent* C = T->PartMesh(P);
		const FDIPartFinish* F = FinishOf(P);
		if (!C || !F) continue;
		if (DIWorkshopLook::Apply(C, Kind(), P, *F, Maps.Draw(P))) LookShown.Add(P, *F);
		else
		{
			LookShown.Remove(P);
			bLooksPending = true;
		}
	}
}

void UDITeardownComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ADITruck* T = Truck();
	if (!T) return;
	if (bBoltsWaiting && BoltsMade != DIPartShapes::Made()) ShowBolts();
	if (GetOwnerRole() == ROLE_Authority)
	{
		if (!bStarted) HostStart();
		if (bStarted)
		{
			DeadIronSim::TruckState* S = T->SimState();
			// What each wheel carries, from the sim's last step (a jacked one clear comes off), and the jacks into it.
			int32 Free = 0;
			Rules.WheelLoad.resize(S->Wheels.size());
			for (size_t i = 0; i < S->Wheels.size(); i++)
			{
				Rules.WheelLoad[i] = S->Wheels[i].Load;
				if (S->Wheels[i].Load < Rules.Tune.WheelFree && i < 32) Free |= 1 << int32(i);
				S->Wheels[i].Jack = JackLift(int32(i));
			}
			// The jacks under her frame (an axle's middle, a sill) into the sim, by place.
			const auto& P = JackPlaces();
			S->FrameJacks.resize(P.size());
			for (size_t p = 0; p < P.size(); p++)
			{
				DeadIronSim::FrameJack& F = S->FrameJacks[p];
				F.P = P[p].P;
				F.Lift = P[p].Wheel >= 0 ? -1.0 : double(JackLift(int32(p)));
				if (F.Lift < 0) F.Base = -1;
				F.Head = DeadIronSim::FrameJack::NoHead;
			}
			// The axle stands under her: each a fixed head at its point (she rests on it let down).
			FindStands();
			for (const TPair<int32, float>& St : Stands)
			{
				DeadIronSim::FrameJack F;
				F.P = P[size_t(St.Key)].P;
				F.Head = double(St.Value) / 100.0;
				S->FrameJacks.push_back(F);
			}
			if (Free != FreeWheels) FreeWheels = Free;
			// Old paint and fresh blasted steel in the weather.
			WeatherWait += DeltaTime;
			if (WeatherWait >= WeatherEvery)
			{
				bool bChanged = false;
				// (Out of the weather, behind the shed's fourth wall or under its lean-to, bare steel rusts
				// slower: Upgrades/, Docs/Upgrades.md "dry".)
				const float Dry = UDIUpgradeSubsystem::Boost(this, TEXT("dry"), GetOwner()->GetActorLocation());
				for (auto& KV : HostFinish)
				{
					const FDIPartFinish Was = FDIPartFinish::FromSim(KV.Key, KV.Value);
					DeadIronWorkshop::Weather(KV.Value, WeatherWait / Dry);
					if (!Was.SameLook(FDIPartFinish::FromSim(KV.Key, KV.Value)))
					{
						bChanged = true;
						Maps.HostClearDone(KV.Key);   // (rusting again: a blast over it finishes it again)
					}
				}
				WeatherWait = 0;
				if (bChanged) HostPublish(true);
			}
		}
	}
	else
	{
		if (!bShownOnce) ShowAll();
		FindStands();
	}
	if (bWorkWaiting) OnRep_Work();
	// (Looked over once a second as well: a part's model that came late, a change that came in between.
	// Nothing is redrawn that hasn't changed.)
	HeadsWait -= DeltaTime;
	if (HeadsWait <= 0.f)
	{
		HeadsWait = 1.f;
		bHeadsDirty = true;
	}
	if (bHeadsDirty)
	{
		bHeadsDirty = false;
		ShowBolts();
		ShowNuts();
	}
	// (A look still waiting for its mesh or wear map to load, on every machine: only the looks, never the
	// parts' shown or hidden state, which ShowAll would put back mid-change: bay:part-boxes, 8 Dec 2026.)
	if (bLooksPending) ShowLooks();
	ShowWork(DeltaTime);
	ShowHinges(DeltaTime);
	ShowJacks();
}

// ---- drawing, every machine ----

void UDITeardownComponent::OnRep_Gone()
{
	MirrorRules();
	ShowAll();
}
void UDITeardownComponent::OnRep_Opened()
{
	MirrorRules();
	ShowBolts();
	ShowNuts();
}
void UDITeardownComponent::OnRep_Jacks()
{
	MirrorRules();
	ShowJacks();
}
void UDITeardownComponent::OnRep_Finishes() { ShowAll(); }

void UDITeardownComponent::ShowLooks()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_ShowLooks);
	ADITruck* T = Truck();
	if (!T) return;
	bLooksPending = false;
	for (const FDIPartFinish& F : Finishes)
	{
		UStaticMeshComponent* C = T->PartMesh(F.Part);
		if (!C) continue;
		const FDIPartFinish* Was = LookShown.Find(F.Part);
		if (Was && Was->SameLook(F)) continue;
		// (Not yet when its mesh or wear map is still loading: the tick tries again until every look is on.)
		if (!DIWorkshopLook::Apply(C, Kind(), F.Part, F, Maps.Draw(F.Part)))
		{
			bLooksPending = true;
			continue;
		}
		LookShown.Add(F.Part, F);
	}
}

void UDITeardownComponent::ShowAll()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_ShowAll);
	ADITruck* T = Truck();
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	if (!T || !R) return;
	if (GetOwnerRole() != ROLE_Authority) MirrorRules();
	bool bAnyMesh = false;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		const FName N = Un(P.Id);
		if (!T->PartMesh(N)) continue;
		bAnyMesh = true;
		const bool bGone = IsGone(N);
		T->ShowPart(N, !bGone && (P.HiddenBy.empty() || !AnyShown(P.HiddenBy)));
		// (A panel taken off swung open goes back on shut.)
		if (bGone && P.bHinged && HingeShown.Remove(N))
		{
			if (const FVector* Base = HingeBase.Find(N)) T->PartMesh(N)->SetRelativeLocation(*Base);
			T->PartMesh(N)->SetRelativeRotation(HalfRound);
		}
	}
	ShowLooks();
	// (Her model is built when her kind arrives: until then there is nothing to show on.)
	bShownOnce = bAnyMesh;
	ShowBolts();
	ShowNuts();
}

namespace DITeardownNuts
{
UStaticMesh* NutMesh()
{
	static TWeakObjectPtr<UStaticMesh> Cached;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		// Tools/workshop/make_wheel_nut.py, imported by Tools/ue_build_workshop.py.
		Cached = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/Workshop/SM_WheelNut.SM_WheelNut"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return Cached.Get();
}

// The nut's own axis and which way along it its top is (it stands from its seat at the origin; the
// glTF importer's frame is found from the mesh, not assumed): its shortest side.
FVector NutUp(const UStaticMesh* M)
{
	const FBox B = M->GetBoundingBox();
	const FVector E = B.GetExtent(), C = B.GetCenter();
	const int32 Ax = E.X <= E.Y && E.X <= E.Z ? 0 : (E.Y <= E.Z ? 1 : 2);
	FVector Up = FVector::ZeroVector;
	Up[Ax] = C[Ax] >= 0.0 ? 1.0 : -1.0;
	return Up;
}

// The nut model's scale for a wheel: the model is 27 mm across the flats (Tools/workshop/make_wheel_nut.py),
// drawn at the real size of her wheels' nuts (a light 4x4's 21 mm, a heavy truck's 32 mm). Sized so, it
// covers the stud Dead Iron's wheel model has at each bolt (Tools/workshop/wheel_nuts.py --check): drawn
// smaller (scaled to the stud circle until 1 Dec 2026) it hid inside it, and her wheels showed no nuts.
float NutScale(const DeadIronWorkshop::Place& P) { return float(DeadIronWorkshop::WheelNutOf(P).AcrossFlats / 0.027); }

// A wheel's studs: the axle's axis in her glTF frame (the coordinate every stud shares), which way is
// out (its sign), and the studs' circle's radius (m).
bool WheelStuds(const DeadIronWorkshop::Place& P, int32& OutAxis, double& OutSign, double& OutRadius)
{
	if (P.Bolts.size() < 3) return false;
	double Spread[3] = {0, 0, 0};
	for (int32 A = 0; A < 3; ++A)
	{
		double Lo = 1e9, Hi = -1e9;
		for (const DeadIronSim::V3& B : P.Bolts)
		{
			const double V = A == 0 ? B.x : (A == 1 ? B.y : B.z);
			Lo = FMath::Min(Lo, V);
			Hi = FMath::Max(Hi, V);
		}
		Spread[A] = Hi - Lo;
	}
	OutAxis = Spread[0] <= Spread[1] && Spread[0] <= Spread[2] ? 0 : (Spread[1] <= Spread[2] ? 1 : 2);
	const DeadIronSim::V3& B0 = P.Bolts[0];
	const double Along = OutAxis == 0 ? B0.x : (OutAxis == 1 ? B0.y : B0.z);
	OutSign = Along >= 0.0 ? 1.0 : -1.0;
	double R = 0;
	for (const DeadIronSim::V3& B : P.Bolts)
		R += FMath::Sqrt((OutAxis == 0 ? 0 : B.x * B.x) + (OutAxis == 1 ? 0 : B.y * B.y) + (OutAxis == 2 ? 0 : B.z * B.z));
	OutRadius = R / double(P.Bolts.size());
	return OutRadius > 0.01;
}
} // namespace DITeardownNuts

void UDITeardownComponent::ShowNuts()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_ShowNuts);
	ADITruck* T = Truck();
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	UStaticMesh* Nut = DITeardownNuts::NutMesh();
	if (!T || !R || !Nut || GetNetMode() == NM_DedicatedServer) return;
	const FVector NutUp = DITeardownNuts::NutUp(Nut);
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Drawn != DeadIronWorkshop::EDrawn::Wheel) continue;
		const FName N = Un(P.Id);
		UStaticMeshComponent* Wheel = T->PartMesh(N);
		int32 Axis = 0;
		double Sign = 1.0, Radius = 0.0;
		if (!Wheel || !DITeardownNuts::WheelStuds(P, Axis, Sign, Radius)) continue;
		// Done up: every stud whose bolt isn't out, while the wheel is on her.
		const int32 Count = FMath::Min(int32(P.Bolts.size()), 31);
		const int32 All = (1 << Count) - 1;
		const int32* Turned = Turning.Find(N);
		const int32 Want = IsGone(N) ? 0 : (All & ~BoltsOut(N) & ~(Turned ? *Turned : 0));
		const int32* Had = NutShown.Find(N);
		if (Had && *Had == Want) continue;
		NutShown.Add(N, Want);
		TObjectPtr<UInstancedStaticMeshComponent>& C = Nuts.FindOrAdd(N);
		if (!C)
		{
			C = NewObject<UInstancedStaticMeshComponent>(T, *FString::Printf(TEXT("Nuts_%s"), *N.ToString()));
			C->SetStaticMesh(Nut);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			C->SetupAttachment(Wheel);
			C->RegisterComponent();
		}
		C->ClearInstances();
		// Out along the axle, turned from the nut's own up; its real size for her wheels (Sim WheelNutOf).
		DeadIronSim::V3 OutG(0, 0, 0);
		(Axis == 0 ? OutG.x : (Axis == 1 ? OutG.y : OutG.z)) = Sign;
		const FVector Out = DIPartShapes::DirToMesh(Kind(), OutG);
		const FQuat Turn = FQuat::FindBetweenNormals(NutUp, Out);
		const float Scale = DITeardownNuts::NutScale(P);
		for (int32 I = 0; I < Count; ++I)
			if (Want & (1 << I))
				C->AddInstance(FTransform(Turn, DIPartShapes::ToMesh(Kind(), P.Bolts[size_t(I)]), FVector(Scale)), false);
	}
}

int32 UDITeardownComponent::NutsDrawn(FName Wheel) const
{
	int32 N = 0;
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& KV : Nuts)
		if (KV.Value && (Wheel.IsNone() || KV.Key == Wheel)) N += KV.Value->GetInstanceCount();
	return N;
}

// ---- bolts and screws you can see ----

namespace DITeardownBolts
{
// Where each fixing of a part sits on it, in its mesh's own frame (cm): the point on the part's face over
// the bolt and the way out of the hole there. Found once a kind and part, from the part's shape: as Dead
// Iron's faceOf, the part's thinnest side (up for a flat-lying part) is the way out, on the side away from
// her middle (Mid, in the mesh's frame: a side panel's bolts face out to the side, a front panel's
// forward); and a line along it onto the shape finds the face itself and its slope, so the head sits on
// the metal, not in it or above it.
struct FSeat
{
	FVector At = FVector::ZeroVector;
	FVector Out = FVector::UpVector;
};

const TArray<FSeat>* SeatsOf(FName Kind, const DeadIronWorkshop::Place& P, const UStaticMeshComponent* C, const FVector& Mid)
{
	// (Each kept where it is made: the map growing never moves one a caller holds.)
	static TMap<FString, TUniquePtr<TArray<FSeat>>> Cache;
	if (!C || !C->GetStaticMesh()) return nullptr;
	// (By mesh too: a rebuilt truck and Dead Iron's own draw the same part differently.)
	const FString Key = Kind.ToString() + TEXT("|") + UTF8_TO_TCHAR(P.Id.c_str()) + TEXT("|") + C->GetStaticMesh()->GetPathName();
	if (const TUniquePtr<TArray<FSeat>>* Found = Cache.Find(Key)) return Found->Get();
	const FDIPartShape* Shape = DIPartShapes::ShapeOf(Kind, FName(UTF8_TO_TCHAR(P.Id.c_str())), C->GetStaticMesh());
	TArray<FSeat>& Seats = *Cache.Add(Key, MakeUnique<TArray<FSeat>>());
	// The way out: the shape's thinnest side (mesh frame); up if that side is up.
	int32 Ax = 2;
	if (Shape && Shape->bValid)
	{
		const FVector E = Shape->Box.GetExtent();
		Ax = E.X <= E.Y && E.X <= E.Z ? 0 : (E.Y <= E.Z ? 1 : 2);
	}
	const FTransform& T = C->GetComponentTransform();
	const bool bRebuilt = DIPartShapes::IsRebuilt(C->GetStaticMesh());
	for (const DeadIronSim::V3& B : P.Bolts)
	{
		FSeat S;
		S.At = DIPartShapes::ToMesh(Kind, B);
		// (Away from her middle along that side.)
		FVector Face = FVector::ZeroVector;
		Face[Ax] = Ax == 2 ? 1.0 : (S.At[Ax] - Mid[Ax] < 0.0 ? -1.0 : 1.0);
		// (Unless the data says which way they face: a mirror's foot plates, out from the cab's side.)
		if (P.bBoltOut) Face = DIPartShapes::DirToMesh(Kind, P.BoltOut);
		S.Out = Face;
		if (Shape && Shape->bValid)
		{
			// Onto the face from Reach off it, each way: the nearest metal along the line through the bolt's own
			// point. (The rebuilt trucks keep Dead Iron's bolt points but not always its panels: the Scout's roof
			// is a thin pressing where Dead Iron's was a 15 cm slab, its wings reshaped, so their heads hung in
			// the air, 3 Dec playtest. They look further for their metal.)
			const double Reach = bRebuilt ? 18.0 : 2.5;
			const FVector Bolt = S.At;
			double Best = Reach + 0.001;
			for (const double Sign : {1.0, -1.0})
			{
				const FVector Off = Bolt + Face * ((Reach + 3.5) * Sign);
				const FVector Start = T.TransformPosition(Off);
				const FVector Dir = T.TransformVectorNoScale(-Face * Sign).GetSafeNormal();
				double D = 0;
				FVector N;
				if (!DIPartShapes::Trace(*Shape, C, Start, Dir, 2.0 * Reach + 6.0, D, &N)) continue;
				const FVector Hit = T.InverseTransformPosition(Start + Dir * D);
				const double Away = FVector::Dist(Hit, Bolt);
				if (Away >= Best) continue;
				Best = Away;
				S.At = Hit;
				S.Out = T.InverseTransformVectorNoScale(N).GetSafeNormal();
			}
			// (Off the edge of a rebuilt panel: the nearest point of its metal, facing the way it was to face.)
			if (bRebuilt && Best > Reach)
			{
				for (int32 I = 0; I + 2 < Shape->Tris.Num(); I += 3)
				{
					const FVector& A = Shape->Pos[Shape->Tris[I]];
					const FVector& B2 = Shape->Pos[Shape->Tris[I + 1]];
					const FVector& C2 = Shape->Pos[Shape->Tris[I + 2]];
					const FVector Q = FMath::ClosestPointOnTriangleToPoint(Bolt, A, B2, C2);
					const double Away = FVector::Dist(Q, Bolt);
					if (Away >= Best) continue;
					FVector N = FVector::CrossProduct(B2 - A, C2 - A).GetSafeNormal();
					if (N.IsNearlyZero()) continue;
					if (FVector::DotProduct(N, Face) < 0.0) N = -N;
					Best = Away;
					S.At = Q;
					S.Out = N;
				}
			}
		}
		Seats.Add(S);
	}
	return &Seats;
}

// How far a head is sunk into the metal under it (cm): no face of it lies in the part's (no z-fighting).
constexpr double Sink = 0.12;

// The heads are drawn a little larger on a big lump (an engine's, an axle's), smaller on trim.
float HeadScale(const DeadIronWorkshop::Place& P) { return P.Mass >= 40.0 ? 1.15f : (P.Mass < 3.0 ? 0.85f : 1.f); }
} // namespace DITeardownBolts

FVector UDITeardownComponent::MidInMesh(const UStaticMeshComponent* C) const
{
	// Her middle: her body's bounds' centre, in the part mesh's own frame.
	const ADITruck* T = Truck();
	if (!C || !T) return FVector::ZeroVector;
	FVector Mid, Half;
	T->GetActorBounds(true, Mid, Half);
	return C->GetComponentTransform().InverseTransformPosition(Mid);
}

FVector UDITeardownComponent::BoltAt(FName Part, int32 Bolt) const
{
	const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind(), Part);
	const UStaticMeshComponent* C = MeshOf(Part);
	if (!P || !C || Bolt < 0 || Bolt >= int32(P->Bolts.size())) return FVector::ZeroVector;
	// (Wheel nuts sit on their own points; a part with no fixings to turn has no heads.)
	if (P->Drawn == DeadIronWorkshop::EDrawn::Wheel || P->Fixing == DeadIronWorkshop::EFixing::Hand || !C->GetStaticMesh())
		return DIPartShapes::BoltWorld(Kind(), *P, Bolt, C);
	FSeatsSeen* Seen = SeatsSeen.Find(Part);
	if (!Seen || Seen->Mesh != C->GetStaticMesh())
	{
		Seen = &SeatsSeen.Add(Part);
		Seen->Mesh = C->GetStaticMesh();
		if (const TArray<DITeardownBolts::FSeat>* Seats = DITeardownBolts::SeatsOf(Kind(), *P, C, MidInMesh(C)))
			for (const DITeardownBolts::FSeat& S : *Seats)
			{
				Seen->At.Add(S.At);
				Seen->Out.Add(S.Out);
			}
	}
	if (!Seen->At.IsValidIndex(Bolt)) return DIPartShapes::BoltWorld(Kind(), *P, Bolt, C);
	const FTransform& T = C->GetComponentTransform();
	// (Just out of its hole: the head's top, as BoltSeat draws it.)
	return T.TransformPosition(Seen->At[Bolt]) + T.TransformVectorNoScale(Seen->Out[Bolt]).GetSafeNormal() * (0.6 - DITeardownBolts::Sink);
}

bool UDITeardownComponent::BoltSeat(FName Part, int32 Bolt, FTransform& OutSeat, uint8& OutHeadModel, uint8& OutLooseModel) const
{
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	const DeadIronWorkshop::Place* P = R ? R->Find(Std(Part)) : nullptr;
	const UStaticMeshComponent* C = MeshOf(Part);
	if (!P || !C || Bolt < 0 || Bolt >= int32(P->Bolts.size())) return false;
	const FTransform& T = C->GetComponentTransform();
	if (P->Drawn == DeadIronWorkshop::EDrawn::Wheel)
	{
		int32 Axis = 0;
		double Sign = 1.0, Radius = 0.0;
		if (!DITeardownNuts::WheelStuds(*P, Axis, Sign, Radius)) return false;
		DeadIronSim::V3 OutG(0, 0, 0);
		(Axis == 0 ? OutG.x : (Axis == 1 ? OutG.y : OutG.z)) = Sign;
		const FVector Out = T.TransformVectorNoScale(DIPartShapes::DirToMesh(Kind(), OutG)).GetSafeNormal();
		const FVector At = T.TransformPosition(DIPartShapes::ToMesh(Kind(), P->Bolts[size_t(Bolt)]));
		const float Scale = DITeardownNuts::NutScale(*P);
		OutSeat = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Out), At, FVector(Scale));
		OutHeadModel = OutLooseModel = uint8(DIBoltLook::EModel::WheelNut);
		return true;
	}
	if (P->Fixing == DeadIronWorkshop::EFixing::Hand) return false;
	const TArray<DITeardownBolts::FSeat>* Seats = DITeardownBolts::SeatsOf(Kind(), *P, C, MidInMesh(C));
	if (!Seats || !Seats->IsValidIndex(Bolt)) return false;
	const DITeardownBolts::FSeat& S = (*Seats)[Bolt];
	const FVector Out = T.TransformVectorNoScale(S.Out).GetSafeNormal();
	OutSeat = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Out), T.TransformPosition(S.At) - Out * DITeardownBolts::Sink,
		FVector(DITeardownBolts::HeadScale(*P)));
	const bool bScrew = P->Fixing == DeadIronWorkshop::EFixing::Screws;
	OutHeadModel = uint8(bScrew ? DIBoltLook::EModel::ScrewHead : DIBoltLook::EModel::BoltHead);
	OutLooseModel = uint8(bScrew ? DIBoltLook::EModel::Screw : DIBoltLook::EModel::Bolt);
	return true;
}

void UDITeardownComponent::SetTurning(FName Part, int32 Bolt, bool bTurningNow)
{
	if (Bolt < 0 || Bolt > 30) return;
	int32& M = Turning.FindOrAdd(Part);
	const int32 Was = M;
	M = bTurningNow ? (M | (1 << Bolt)) : (M & ~(1 << Bolt));
	if (M != Was) bHeadsDirty = true;
	if (M == 0) Turning.Remove(Part);
}

ADIFallenBolt* UDITeardownComponent::FallenFrom(FName Part, int32 Bolt) const
{
	for (const FFallen& F : Fallen)
		if (F.Part == Part && F.Bolt == Bolt && F.Bolt3D.IsValid()) return F.Bolt3D.Get();
	return nullptr;
}

void UDITeardownComponent::NoteFalls(const DeadIronWorkshop::Place& P, FName N)
{
	const int32 Count = FMath::Min(int32(P.Bolts.size()), 31);
	if (Count <= 0 || P.Fixing == DeadIronWorkshop::EFixing::Hand) return;
	if (IsGone(N) || !MeshOf(N))
	{
		// (Off her: what fell from it lies where it is; put back on, its bolts are all out, and each goes
		// back up out of what lies about as it is done up.)
		InSeen.Remove(N);
		return;
	}
	const int32 InNow = ((1 << Count) - 1) & ~BoltsOut(N);
	const int32* Was = InSeen.Find(N);
	const UWorld* W = GetWorld();
	// (As she arrives, and on a guest joining late: noted, nothing drops.)
	const bool bLive = W && BornAt >= 0.0 && W->GetTimeSeconds() - BornAt > 3.0 && Was;
	if (bLive)
	{
		const int32 CameOut = *Was & ~InNow;
		const int32 WentIn = InNow & ~*Was;
		for (int32 I = 0; I < Count; ++I)
		{
			if (CameOut & (1 << I))
			{
				FTransform Seat;
				uint8 Head = 0, Loose = 0;
				if (BoltSeat(N, I, Seat, Head, Loose))
				{
					const float Scale = float(Seat.GetScale3D().X);
					Seat.SetScale3D(FVector::OneVector);
					if (ADIFallenBolt* B = ADIFallenBolt::Drop(GetWorld(), DIBoltLook::EModel(Loose), Seat, Scale))
					{
						FFallen F;
						F.Part = N;
						F.Bolt = I;
						F.Bolt3D = B;
						Fallen.Add(F);
					}
				}
			}
			if (WentIn & (1 << I))
			{
				// Done back up: the one that fell from that hole is the one that went back in.
				for (int32 K = Fallen.Num() - 1; K >= 0; --K)
					if (Fallen[K].Part == N && Fallen[K].Bolt == I)
					{
						if (ADIFallenBolt* B = Fallen[K].Bolt3D.Get()) B->Destroy();
						Fallen.RemoveAt(K);
						break;
					}
			}
		}
	}
	Fallen.RemoveAll([](const FFallen& F) { return !F.Bolt3D.IsValid(); });
	InSeen.Add(N, InNow);
}

void UDITeardownComponent::ShowBolts()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Teardown_ShowBolts);
	ADITruck* T = Truck();
	const DeadIronWorkshop::Register* R = Rules.Reg ? Rules.Reg : Reg();
	if (!T || !R || GetNetMode() == NM_DedicatedServer) return;
	UStaticMesh* BoltHead = DIBoltLook::Model(DIBoltLook::EModel::BoltHead);
	UStaticMesh* ScrewHead = DIBoltLook::Model(DIBoltLook::EModel::ScrewHead);
	bBoltsWaiting = false;
	BoltsMade = DIPartShapes::Made();
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Bolts.empty() || P.Fixing == DeadIronWorkshop::EFixing::Hand) continue;
		const FName N = Un(P.Id);
		NoteFalls(P, N);
		// (A road wheel's are its nuts: ShowNuts.)
		if (P.Drawn == DeadIronWorkshop::EDrawn::Wheel) continue;
		UStaticMesh* Head = P.Fixing == DeadIronWorkshop::EFixing::Screws ? ScrewHead : BoltHead;
		UStaticMeshComponent* PM = T->PartMesh(N);
		if (!Head || !PM) continue;
		// (Its shape read ahead off the game thread first: its seats are found on it.)
		if (!DIPartShapes::Ready(Kind(), N, PM->GetStaticMesh()))
		{
			bBoltsWaiting = true;
			continue;
		}
		const int32 Count = FMath::Min(int32(P.Bolts.size()), 31);
		const int32* Turned = Turning.Find(N);
		const int32 Want = IsGone(N) ? 0 : (((1 << Count) - 1) & ~BoltsOut(N) & ~(Turned ? *Turned : 0));
		const int32* Had = HeadShown.Find(N);
		if (Had && *Had == Want) continue;
		const TArray<DITeardownBolts::FSeat>* Seats = DITeardownBolts::SeatsOf(Kind(), P, PM, MidInMesh(PM));
		if (!Seats) continue;
		HeadShown.Add(N, Want);
		TObjectPtr<UInstancedStaticMeshComponent>& C = Heads.FindOrAdd(N);
		if (!C)
		{
			C = NewObject<UInstancedStaticMeshComponent>(T, *FString::Printf(TEXT("Bolts_%s"), *N.ToString()));
			C->SetStaticMesh(Head);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			// (Too small to matter further off than this: not drawn beyond 30 m.)
			C->SetCullDistances(0, 3000);
			C->SetupAttachment(PM);
			C->RegisterComponent();
		}
		C->ClearInstances();
		const FVector Up = DIBoltLook::UpOf(Head);
		const float Scale = DITeardownBolts::HeadScale(P);
		for (int32 I = 0; I < Count && I < Seats->Num(); ++I)
		{
			if (!(Want & (1 << I))) continue;
			const DITeardownBolts::FSeat& S = (*Seats)[I];
			C->AddInstance(FTransform(FQuat::FindBetweenNormals(Up, S.Out), S.At - S.Out * DITeardownBolts::Sink, FVector(Scale)), false);
		}
	}
}

int32 UDITeardownComponent::BoltHeadsDrawn(FName Part) const
{
	int32 N = 0;
	for (const TPair<FName, TObjectPtr<UInstancedStaticMeshComponent>>& KV : Heads)
		if (KV.Value && (Part.IsNone() || KV.Key == Part)) N += KV.Value->GetInstanceCount();
	return N;
}

FTransform UDITeardownComponent::CabTilt() const
{
	const DeadIronWorkshop::Register* R = Rules.Reg;
	ADITruck* T = Truck();
	if (!R || !R->bTiltCab || CabShown <= 0.f || !T || !T->Sim()) return FTransform::Identity;
	// (vehicle.json's glTF frame, x left and z forward, to her design frame (DITruck.cpp DesignOfGltf), to
	// Unreal's about her centre of mass, as her parts are placed.)
	auto Design = [](const V3& G) { return V3(-G.x, G.y, -G.z); };
	const V3 Com = T->Sim()->Kit().Com;
	const FVector H = DITruckFrame::ToUnreal(Design(R->TiltAt) - Com);
	// The turn carried across by two directions square to the axis, whatever handedness the frames have.
	const V3 A = R->TiltAxis.Normalized();
	V3 U = std::fabs(A.y) < 0.9 ? V3(0, 1, 0) : V3(1, 0, 0);
	U = (U - A * (U.x * A.x + U.y * A.y + U.z * A.z)).Normalized();
	const float E = FMath::InterpEaseInOut(0.f, 1.f, CabShown, 2.f);
	const V3 U2 = Rotate(U, A, FMath::DegreesToRadians(R->TiltDeg * E));
	const FVector Axis = DITruckFrame::DirToUnreal(Design(A)).GetSafeNormal();
	const FVector From = DITruckFrame::DirToUnreal(Design(U)), To = DITruckFrame::DirToUnreal(Design(U2));
	const double Ang = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), Axis), FVector::DotProduct(From, To));
	const FQuat Q(Axis, Ang);
	return FTransform(Q, H - Q.RotateVector(H));
}

FTransform UDITeardownComponent::BedTilt(float Open) const
{
	ADITruck* T = Truck();
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	const DeadIronSim::HaulSpec* K = T && T->Sim() && Haul ? Haul->KindHaul(T->Kind) : nullptr;
	if (!K || !K->Deck.HasTiltPivot || Open <= 0.f) return FTransform::Identity;
	const DeadIronSim::DeckSpec& D = K->Deck;
	// Turned about the pivot under the bed's top (the deck's frame is her design frame), about her x, its tail
	// (+z on the deck) going down by the deck's own tilt at this Open: the bed's top stays the deck's rail.
	const V3 Com = T->Sim()->Kit().Com;
	const FVector H = DITruckFrame::ToUnreal(V3(0.0, D.CrestH, D.TiltPivotZ) - Com);
	const double Th = FMath::DegreesToRadians(D.TiltDeg(double(Open)));
	const FVector Axis = DITruckFrame::DirToUnreal(V3(1, 0, 0)).GetSafeNormal();
	const FVector From = DITruckFrame::DirToUnreal(V3(0, 0, 1)), To = DITruckFrame::DirToUnreal(V3(0, -FMath::Sin(Th), FMath::Cos(Th)));
	const double Ang = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), Axis), FVector::DotProduct(From, To));
	const FQuat Q(Axis, Ang);
	return FTransform(Q, H - Q.RotateVector(H));
}

void UDITeardownComponent::ShowBed()
{
	const DeadIronWorkshop::Register* R = Rules.Reg;
	ADITruck* T = Truck();
	const UDITruckRamps* Ramps = UDITruckRamps::Of(T);
	if (!R || !T || !Ramps) return;
	const float Want = FMath::Clamp(Ramps->Open(), 0.f, 1.f);
	if (Want == BedShown) return;
	// (Where each bed part sits level, kept before its first turn: the bed's parts are never welded into her
	// body, DITruck IsBodyPart, so moving them moves no Chaos shape. Its solid top is her ramps' bed box.)
	if (BedShown == 0.f)
		for (const DeadIronWorkshop::Place& Q : R->Places)
			if (Q.bBed && !Q.bHinged)
				if (UStaticMeshComponent* QC = T->PartMesh(Un(Q.Id)); QC && !BedBase.Contains(Un(Q.Id))) BedBase.Add(Un(Q.Id), QC->GetRelativeTransform());
	BedShown = Want;
	const FTransform Tilt = BedTilt(BedShown);
	for (const DeadIronWorkshop::Place& Q : R->Places)
	{
		if (!Q.bBed || Q.bHinged) continue;
		const FName QN = Un(Q.Id);
		UStaticMeshComponent* QC = IsGone(QN) ? nullptr : T->PartMesh(QN);
		const FTransform* QB = BedBase.Find(QN);
		if (QC && QB) QC->SetRelativeTransform(*QB * Tilt);
	}
}

bool UDITeardownComponent::AnyShown(const std::vector<std::string>& Parts) const
{
	ADITruck* T = Truck();
	for (const std::string& Id : Parts)
		if (const UStaticMeshComponent* C = T ? T->PartMesh(Un(Id)) : nullptr; C && ADITruck::PartShown(C)) return true;
	return false;
}

void UDITeardownComponent::ShowHiddenBy()
{
	const DeadIronWorkshop::Register* R = Rules.Reg;
	ADITruck* T = Truck();
	if (!R || !T) return;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.HiddenBy.empty()) continue;
		const FName N = Un(P.Id);
		if (!T->PartMesh(N) || IsGone(N)) continue;
		// (ShowPart does nothing when it is already so.)
		T->ShowPart(N, !AnyShown(P.HiddenBy));
	}
}

void UDITeardownComponent::ShowHinges(float Dt)
{
	const DeadIronWorkshop::Register* R = Rules.Reg;
	ADITruck* T = Truck();
	if (!R || !T) return;
	ShowBed();
	ShowHiddenBy();
	// The tilt cab (the person, 2026-12-07: climbing on top of a big truck to reach its engine "is a bit
	// challenging, and daft"): pumped over on its hinge while her cab is tipped (HostSetCabUp), and back.
	bool bCabMoving = false;
	if (R->bTiltCab)
	{
		const float Want = CabUp() ? 1.f : 0.f;
		if (CabShown != Want)
		{
			// (Where everything riding on it sits down, kept before the first turn.)
			if (CabShown == 0.f)
			{
				for (const DeadIronWorkshop::Place& Q : R->Places)
					if (Q.bCab && !Q.bHinged)
						if (UStaticMeshComponent* QC = T->PartMesh(Un(Q.Id)); QC && !CabBase.Contains(Un(Q.Id))) CabBase.Add(Un(Q.Id), QC->GetRelativeTransform());
				static const FName CabPiece(TEXT("cab"));
				if (UStaticMeshComponent* CC = T->PartMesh(CabPiece); CC && !CabBase.Contains(CabPiece)) CabBase.Add(CabPiece, CC->GetRelativeTransform());
			}
			CabShown = FMath::FInterpConstantTo(CabShown, Want, Dt, CabTiltRate);
			bCabMoving = true;
		}
	}
	const FTransform Tilt = CabTilt();
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (!P.bHinged) continue;
		const FName N = Un(P.Id);
		if (IsGone(N)) continue;
		UStaticMeshComponent* C = T->PartMesh(N);
		if (!C) continue;
		const float Want = IsOpen(N) ? 1.f : 0.f;
		// (A door on the tilt cab goes over with it, swung or shut.)
		const bool bRide = P.bCab && bCabMoving;
		float* Shown = HingeShown.Find(N);
		if (!Shown)
		{
			if (Want == 0.f && !bRide) continue;
			Shown = &HingeShown.Add(N, 0.f);
		}
		if (*Shown == Want && !bRide) continue;
		const float WasShown = *Shown;
		*Shown = FMath::FInterpConstantTo(*Shown, Want, Dt, HingeRate);
		// Shut: its slam, as it gets there (not when it was clicked).
		if (DeadIronWorkshop::DoorSlams(WasShown, *Shown)) PlayDoorSound(N, true);
		// Eased, as a panel on its hinges swings.
		const float E = FMath::InterpEaseInOut(0.f, 1.f, *Shown, 2.f);
		const FQuat Turn = HalfRound * SwingInMesh(Kind(), P, P.OpenDeg * E);
		const FVector* Base = HingeBase.Find(N);
		if (!Base) Base = &HingeBase.Add(N, C->GetRelativeLocation());   // (first swung from shut: where it is placed)
		FTransform Own(Turn, *Base);
		if (!(P.HingeAt.x == 0.0 && P.HingeAt.y == 0.0 && P.HingeAt.z == 0.0))
		{
			// Hinged away from its pivot (Docs/CabDoors.md): turned about its hinge line, which stays put.
			const FVector H = DIPartShapes::ToMesh(Kind(), P.HingeAt);
			Own.SetLocation(*Base + HalfRound.RotateVector(H) - Turn.RotateVector(H));
		}
		if (P.bCab) Own = Own * Tilt;
		C->SetRelativeLocationAndRotation(Own.GetLocation(), Own.GetRotation());
		// What hangs on it swings with it (the Scout's spare wheel on its back door): only what hangs on it
		// alone. A part that also sits on fixed parts stays put (the Wayfarer's roof sits on its tail window
		// and its sides; the person, 0.18.0: "The top section of the tailgate for the kintail pivots the whole
		// roof").
		const FTransform Shut(HalfRound, *Base);
		const FTransform Now = C->GetRelativeTransform();
		for (const DeadIronWorkshop::Place& Q : R->Places)
		{
			if (Q.bHinged || std::find(Q.On.begin(), Q.On.end(), P.Id) == Q.On.end()) continue;
			if (std::any_of(Q.On.begin(), Q.On.end(), [&P](const std::string& O) { return O != P.Id; })) continue;
			const FName QN = Un(Q.Id);
			UStaticMeshComponent* QC = IsGone(QN) ? nullptr : T->PartMesh(QN);
			if (!QC) continue;
			const FTransform* QB = RiderBase.Find(QN);
			if (!QB) QB = &RiderBase.Add(QN, QC->GetRelativeTransform());
			QC->SetRelativeTransform(*QB * Shut.Inverse() * Now);
		}
	}
	if (!bCabMoving) return;
	// Everything else on the tilt cab (not hinged, not hung on a hinged part: that went with its panel above),
	// her cab piece itself (cab floor, seats, dash) and the cab's drawn bits (ADITruck::CabFrame).
	auto Rides = [R](const DeadIronWorkshop::Place& Q) {
		for (const std::string& On : Q.On)
			if (const DeadIronWorkshop::Place* O = R->Find(On); O && O->bHinged) return false;
		return true;
	};
	for (const DeadIronWorkshop::Place& Q : R->Places)
	{
		if (!Q.bCab || Q.bHinged || !Rides(Q)) continue;
		const FName QN = Un(Q.Id);
		UStaticMeshComponent* QC = IsGone(QN) ? nullptr : T->PartMesh(QN);
		const FTransform* QB = CabBase.Find(QN);
		if (QC && QB) QC->SetRelativeTransform(*QB * Tilt);
	}
	static const FName CabPiece(TEXT("cab"));
	if (UStaticMeshComponent* CC = T->PartMesh(CabPiece))
		if (const FTransform* CB = CabBase.Find(CabPiece)) CC->SetRelativeTransform(*CB * Tilt);
	if (USceneComponent* F = T->CabFrame()) F->SetRelativeTransform(Tilt);
}

void UDITeardownComponent::ShowJacks()
{
	ADITruck* T = Truck();
	if (!T || !T->Sim()) return;
	UWorld* W = GetWorld();
	// The trolley jack's own model (Tools/tools, the one in the hand); a ram for the height it lifts, its cup saddle
	// on top (Tools/fittings: the ram 20 cm as modelled, stretched; the saddle 3 cm tall, its top where she sits).
	UStaticMesh* Model = ADIKitItem::ModelOf(TEXT("jack"));
	UStaticMesh* RamM = DIFittings::Mesh(TEXT("JackRam"));
	UStaticMesh* CupM = DIFittings::Mesh(TEXT("JackSaddle"));
	constexpr float RamModelCm = 20.f, CupCm = 3.f;
	if (!Model && Jacks.Num() > 0 && !bToldNoJack)
	{
		bToldNoJack = true;
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] teardown: the trolley jack's model isn't imported, no jack drawn under her (run Tools/tools/ue_import_tools.py)"));
	}
	const auto& Spec = T->Sim()->Spec();
	const auto& K = T->Sim()->Kit();
	auto Make = [T](UStaticMesh* M) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetupAttachment(T->GetRootComponent());
		C->RegisterComponent();
		return C;
	};
	while (JackMeshes.Num() < Jacks.Num()) JackMeshes.Add(Make(Model));
	while (RamMeshes.Num() < Jacks.Num()) RamMeshes.Add(Make(RamM));
	while (RamSaddles.Num() < Jacks.Num()) RamSaddles.Add(Make(CupM));
	// The model in its Grip socket's frame (X its working end, Z up): its front, its bottom and its middle.
	FTransform Grip = FTransform::Identity;
	FBox InGrip(ForceInit);
	if (Model)
	{
		if (const UStaticMeshSocket* So = Model->FindSocket(TEXT("Grip"))) Grip = FTransform(So->RelativeRotation, So->RelativeLocation, So->RelativeScale);
		const FBox B = Model->GetBoundingBox();
		for (int32 c = 0; c < 8; c++)
			InGrip += Grip.InverseTransformPosition(FVector(c & 1 ? B.Max.X : B.Min.X, c & 2 ? B.Max.Y : B.Min.Y, c & 4 ? B.Max.Z : B.Min.Z));
	}
	// (Its saddle: 5 cm in from its front, 15 cm over the floor, as the model is made.)
	const FVector Saddle = InGrip.IsValid ? FVector(InGrip.Max.X - 5.f, InGrip.GetCenter().Y, InGrip.Min.Z + 15.f) : FVector::ZeroVector;
	for (int32 i = 0; i < JackMeshes.Num(); i++)
	{
		UStaticMeshComponent* C = JackMeshes[i];
		UStaticMeshComponent* R = RamMeshes[i];
		UStaticMeshComponent* Cup = RamSaddles[i];
		FVector At, Along;
		const bool bUsed = i < Jacks.Num() && JackPlaceAt(Jacks[i].Wheel, At, Along);
		C->SetVisibility(bUsed && Model);
		R->SetVisibility(false);
		Cup->SetVisibility(false);
		if (!bUsed || !Model) continue;
		// The floor under her there.
		float Floor = float(At.Z) - 60.f;
		FHitResult Hit;
		// (The floor itself: not an axle stand, a creeper or a drain tub under her there. 0.11.0 stood the jack on a
		// stand's head, up in the air at her sill: the person, 2026-12-03, "the jack should place on the floor".)
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJackFloor), false, T);
		if (const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this))
			for (AActor* G : Gear->All())
				if (G) Q.AddIgnoredActor(G);
		if (W)
			for (TActorIterator<ADIKitItem> It(W); It; ++It) Q.AddIgnoredActor(*It);
		if (W && W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 20), At - FVector(0, 0, 300), ECC_Visibility, Q)) Floor = float(Hit.ImpactPoint.Z);
		// The ram's top: under an axle end, where the sim's prop stands (the axle's underside at full droop,
		// from the floor, and the lift); under her frame, the point itself (it is set just touching).
		float Top = float(At.Z);
		const int32 Place = Jacks[i].Wheel;
		if (Place < int32(K.Mounts.size()))
		{
			const auto& M = K.Mounts[size_t(Place)];
			Top = FMath::Min(Top, Floor + float((M.P.y + K.Com.y - Spec.Suspension.HangLength() - Spec.Running.Jack.Foot + Jacks[i].Lift) * 100.0));
		}
		// Its saddle under the point, on the floor, lying along Along (its working end toward her).
		const FRotator Face = Along.Rotation();
		const FVector SaddleAt(At.X, At.Y, Floor + (Saddle.Z - InGrip.Min.Z));
		const FTransform Socket(Face, SaddleAt - Face.RotateVector(Saddle));
		C->SetWorldTransform(Grip.Inverse() * Socket);
		// The ram up from the saddle to her, its cup's top under her (the ram only where there is room for it).
		const float Rise = Top - float(SaddleAt.Z);
		if (Rise > 1.f)
		{
			const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Face.Yaw));
			Cup->SetVisibility(true);
			Cup->SetWorldTransform(DIFittings::Put(CupM, FTransform(Turn, FVector(At.X, At.Y, SaddleAt.Z + Rise))));
			const float Ram = Rise - CupCm;
			if (Ram > 0.5f)
			{
				R->SetVisibility(true);
				R->SetWorldTransform(DIFittings::Put(RamM, FTransform(Turn, FVector(At.X, At.Y, SaddleAt.Z)), FVector(1.0, 1.0, Ram / RamModelCm)));
			}
		}
	}
}
