#include "Workshop/DITeardownComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkshopLook.h"
#include "Workshop/DIWorkshopSubsystem.h"

namespace DITeardownDetail
{
using DeadIronSim::V3;
using DeadIronWorkshop::ERefusal;

std::string Std(FName N) { return std::string(TCHAR_TO_UTF8(*N.ToString())); }
FName Un(const std::string& S) { return FName(UTF8_TO_TCHAR(S.c_str())); }

// The model's own turn into her frame (ADITruck::BuildModel: every part mesh yawed half round).
const FQuat HalfRound(FVector::UpVector, UE_PI);

// How fast a hinged panel swings (share of its way a second).
constexpr float HingeRate = 1.6f;
// How often the host lets the weather at her finishes (s).
constexpr double WeatherEvery = 10.0;

FString Why(ERefusal R, const std::vector<std::string>& Blocking, FName Kind)
{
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
	if (UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this)) W->Register(this);
}

void UDITeardownComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this)) W->Unregister(this);
	Super::EndPlay(Reason);
}

// ---- every machine ----

int32 UDITeardownComponent::BoltsOut(FName Part) const
{
	for (const FDIBoltsOut& B : Bolts)
		if (B.Part == Part) return B.Mask;
	return 0;
}

float UDITeardownComponent::JackLift(int32 Wheel) const
{
	for (const FDIJackAt& J : Jacks)
		if (J.Wheel == Wheel) return J.Lift;
	return -1.f;
}

bool UDITeardownComponent::HasJack(int32 Wheel) const { return JackLift(Wheel) >= 0.f; }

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
	for (const FDIBoltsOut& B : Bolts) Rules.Unbolted[Std(B.Part)] = uint32(B.Mask);
	Rules.Opened.clear();
	for (FName O : Opened) Rules.Opened.insert(Std(O));
	Rules.bCabUp = bCabUp;
	Rules.Jacked.clear();
	for (const FDIJackAt& J : Jacks) Rules.Jacked.insert(J.Wheel);
	Rules.WheelLoad.assign(32, 1e9);
	for (int32 i = 0; i < 32; i++)
		if (FreeWheels & (1 << i)) Rules.WheelLoad[size_t(i)] = 0;
}

FString UDITeardownComponent::TakeOffRefusal(FName Part, bool bCrane) const
{
	if (!Rules.Reg) return TEXT("No parts register for her");
	std::vector<std::string> Blocking;
	const ERefusal R = Rules.CanTakeOff(Std(Part), bCrane, &Blocking);
	return R == ERefusal::None ? FString() : Why(R, Blocking, Kind());
}

FString UDITeardownComponent::FitRefusal(FName FromKind, FName Part) const
{
	if (!Rules.Reg) return TEXT("No parts register for her");
	std::vector<std::string> Blocking;
	const ERefusal R = Rules.CanFit(Std(FromKind), Std(Part), &Blocking);
	return R == ERefusal::None ? FString() : Why(R, Blocking, Kind());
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
		if (!C || !C->IsVisible()) return;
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
	for (const DeadIronWorkshop::Fixed& F : R->Shells) Try(F.Id);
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
		const FVector At = DIPartShapes::BoltWorld(Kind(), *P, i, C);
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
	HostPublish(true);
	HostToSim();
}

void UDITeardownComponent::HostPublish(bool bFinishes)
{
	Gone.Reset();
	for (const std::string& G : Rules.Gone) Gone.Add(Un(G));
	Bolts.Reset();
	for (const auto& KV : Rules.Unbolted)
		if (KV.second)
		{
			FDIBoltsOut B;
			B.Part = Un(KV.first);
			B.Mask = int32(KV.second);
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
	// Her places gone from her (the sim's other slots, if it keeps any, left as they are).
	std::vector<std::string> Kept;
	for (const std::string& G : S->Gone)
		if (!Rules.Reg->Find(G)) Kept.push_back(G);
	for (const std::string& G : Rules.Gone) Kept.push_back(G);
	S->Gone = Kept;
	S->MassOff = Rules.MassOff();
}

FString UDITeardownComponent::HostTurnBolt(FName Part, int32 Bolt, bool bOut, DeadIronWorkshop::ETool Tool)
{
	if (!bStarted) return TEXT("Not ready");
	const ERefusal R = Rules.TurnBolt(Std(Part), Bolt, bOut, Tool);
	if (R != ERefusal::None) return Why(R, {}, Kind());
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
	if (Can != ERefusal::None) return Why(Can, Blocking, Kind());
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
	if (!bCrane) L->HostDrop();
	OutLoose = L;
	HostPublish(true);
	HostToSim();
	return FString();
}

FString UDITeardownComponent::HostFit(ADILoosePart* Loose)
{
	if (!bStarted || !Loose) return TEXT("Not ready");
	const FName Part = Loose->Part();
	std::vector<std::string> Blocking;
	const ERefusal Can = Rules.CanFit(Std(Loose->Kind()), Std(Part), &Blocking);
	if (Can != ERefusal::None) return Why(Can, Blocking, Kind());
	Rules.Fit(Std(Loose->Kind()), Std(Part));
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	if (P && P->Paintable()) HostFinish.Add(Part, Loose->Finish().ToSim());
	Loose->Destroy();
	HostPublish(true);
	HostToSim();
	return FString();
}

FString UDITeardownComponent::HostSetOpen(FName Part, bool bOpen)
{
	if (!bStarted) return TEXT("Not ready");
	const DeadIronWorkshop::Place* P = Rules.Reg->Find(Std(Part));
	if (!P || !P->bHinged) return TEXT("That doesn't open");
	if (Rules.IsGone(P->Id)) return TEXT("It's off her");
	if (P->bCab && Rules.bCabUp) return Why(ERefusal::CabTipped, {}, Kind());
	Rules.SetOpen(Std(Part), bOpen);
	HostPublish(false);
	return FString();
}

FString UDITeardownComponent::HostSetCabUp(bool bUp)
{
	if (!bStarted) return TEXT("Not ready");
	// (Only a kind with no bonnet tips her cab to get at the engine.)
	bool bHasBonnet = false;
	for (const DeadIronWorkshop::Place& P : Rules.Reg->Places)
		if (P.Drawn == DeadIronWorkshop::EDrawn::Bonnet || P.Drawn == DeadIronWorkshop::EDrawn::Lid) bHasBonnet = true;
	if (bHasBonnet) return TEXT("Her cab doesn't tip");
	Rules.bCabUp = bUp;
	HostPublish(false);
	return FString();
}

FString UDITeardownComponent::HostJack(int32 Wheel, bool bOn)
{
	ADITruck* T = Truck();
	if (!bStarted || !T || !T->SimState()) return TEXT("Not ready");
	if (Wheel < 0 || Wheel >= int32(T->SimState()->Wheels.size())) return TEXT("No wheel there");
	if (bOn)
	{
		if (HasJack(Wheel)) return TEXT("There's a jack under it already");
		FDIJackAt J;
		J.Wheel = int8(Wheel);
		J.Lift = 0.f;
		Jacks.Add(J);
		Rules.Jacked.insert(Wheel);
	}
	else
	{
		const float Lift = JackLift(Wheel);
		if (Lift < 0.f) return TEXT("No jack there");
		if (Lift > 0.01f) return TEXT("Let it down first");
		Jacks.RemoveAll([Wheel](const FDIJackAt& J) { return J.Wheel == Wheel; });
		Rules.Jacked.erase(Wheel);
		T->SimState()->Wheels[size_t(Wheel)].Jack = -1;
	}
	ShowJacks();
	return FString();
}

void UDITeardownComponent::HostPumpJack(int32 Wheel, float Rate, float Dt)
{
	ADITruck* T = Truck();
	if (!T || !T->Sim()) return;
	const auto& J = T->Sim()->Spec().Running.Jack;
	for (FDIJackAt& A : Jacks)
		if (A.Wheel == Wheel)
		{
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
	return true;
}

void UDITeardownComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ADITruck* T = Truck();
	if (!T) return;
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
			if (Free != FreeWheels) FreeWheels = Free;
			// Old paint and fresh blasted steel in the weather.
			WeatherWait += DeltaTime;
			if (WeatherWait >= WeatherEvery)
			{
				bool bChanged = false;
				for (auto& KV : HostFinish)
				{
					const FDIPartFinish Was = FDIPartFinish::FromSim(KV.Key, KV.Value);
					DeadIronWorkshop::Weather(KV.Value, WeatherWait);
					if (!Was.SameLook(FDIPartFinish::FromSim(KV.Key, KV.Value))) bChanged = true;
				}
				WeatherWait = 0;
				if (bChanged) HostPublish(true);
			}
		}
	}
	else if (!bShownOnce) ShowAll();
	ShowHinges(DeltaTime);
	ShowJacks();
}

// ---- drawing, every machine ----

void UDITeardownComponent::OnRep_Gone()
{
	MirrorRules();
	ShowAll();
}
void UDITeardownComponent::OnRep_Opened() { MirrorRules(); }
void UDITeardownComponent::OnRep_Jacks()
{
	MirrorRules();
	ShowJacks();
}
void UDITeardownComponent::OnRep_Finishes() { ShowAll(); }

void UDITeardownComponent::ShowAll()
{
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
		T->ShowPart(N, !bGone);
		// (A panel taken off swung open goes back on shut.)
		if (bGone && P.bHinged && HingeShown.Remove(N)) T->PartMesh(N)->SetRelativeRotation(HalfRound);
	}
	for (const FDIPartFinish& F : Finishes)
	{
		UStaticMeshComponent* C = T->PartMesh(F.Part);
		if (!C) continue;
		const FDIPartFinish* Was = LookShown.Find(F.Part);
		if (Was && Was->SameLook(F)) continue;
		DIWorkshopLook::Apply(C, Kind(), F.Part, F);
		LookShown.Add(F.Part, F);
	}
	// (Her model is built when her kind arrives: until then there is nothing to show on.)
	bShownOnce = bAnyMesh;
}

void UDITeardownComponent::ShowHinges(float Dt)
{
	const DeadIronWorkshop::Register* R = Rules.Reg;
	ADITruck* T = Truck();
	if (!R || !T) return;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (!P.bHinged) continue;
		const FName N = Un(P.Id);
		if (IsGone(N)) continue;
		UStaticMeshComponent* C = T->PartMesh(N);
		if (!C) continue;
		const float Want = IsOpen(N) ? 1.f : 0.f;
		float* Shown = HingeShown.Find(N);
		if (!Shown)
		{
			if (Want == 0.f) continue;
			Shown = &HingeShown.Add(N, 0.f);
		}
		if (*Shown == Want) continue;
		*Shown = FMath::FInterpConstantTo(*Shown, Want, Dt, HingeRate);
		// Eased, as a panel on its hinges swings.
		const float E = FMath::InterpEaseInOut(0.f, 1.f, *Shown, 2.f);
		C->SetRelativeRotation(HalfRound * SwingInMesh(Kind(), P, P.OpenDeg * E));
	}
}

void UDITeardownComponent::ShowJacks()
{
	ADITruck* T = Truck();
	if (!T || !T->Sim()) return;
	static UStaticMesh* Cube = nullptr;
	if (!Cube) Cube = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	const DeadIronSim::TruckSim& Sim = *T->Sim();
	const auto& K = Sim.Kit();
	const auto& Spec = Sim.Spec();
	// One prop per jack, drawn from the floor to her axle end's underside.
	while (JackMeshes.Num() < Jacks.Num())
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T);
		C->SetStaticMesh(Cube);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(T->GetRootComponent());
		C->RegisterComponent();
		JackMeshes.Add(C);
	}
	for (int32 i = 0; i < JackMeshes.Num(); i++)
	{
		UStaticMeshComponent* C = JackMeshes[i];
		const bool bUsed = i < Jacks.Num() && Jacks[i].Wheel >= 0 && Jacks[i].Wheel < int32(K.Mounts.size());
		C->SetVisibility(bUsed);
		if (!bUsed) continue;
		const auto& M = K.Mounts[size_t(Jacks[i].Wheel)];
		const double Head = M.P.y - Spec.Suspension.MaxLength - Spec.Running.Jack.Foot;   // about her centre of mass
		const double Tall = FMath::Max(0.05, M.P.y + K.Com.y - Spec.Suspension.MaxLength - Spec.Running.Jack.Foot + Jacks[i].Lift);
		const FVector Top = DITruckFrame::ToUnreal(V3(M.P.x, Head, M.P.z));
		C->SetRelativeLocationAndRotation(Top - FVector(0, 0, Tall * 50.0), FQuat::Identity);
		C->SetRelativeScale3D(FVector(0.16, 0.16, Tall));
	}
}
