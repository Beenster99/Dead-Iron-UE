#include "Workshop/DIEngineCrane.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Workshop/DILoosePart.h"

DEFINE_LOG_CATEGORY_STATIC(LogDICrane, Log, All);

const TCHAR* const ADIEngineCrane::PartNames[8] = {TEXT("Frame"), TEXT("Boom"), TEXT("RamBody"), TEXT("RamRod"), TEXT("Pump"), TEXT("Tackle"), TEXT("Castor"), TEXT("Wheel")};

namespace DIEngineCraneDetail
{
const TCHAR* const Folder = TEXT("/Game/Workshop/Crane/");

UStaticMesh* PartMesh(const TCHAR* Part)
{
	const FString Name = FString(TEXT("SM_Crane")) + Part;
	const FString Path = FString(Folder) + Name + TEXT(".") + Name;
	return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// Swivel castors turn to trail behind the way they roll, this fast (degrees a second).
constexpr float CastorTurnRate = 540.f;
// Pushing a laden crane is heavier going: how quickly it follows the pusher.
constexpr float Follow = 8.f;
} // namespace DIEngineCraneDetail
using namespace DIEngineCraneDetail;

ADIEngineCrane::ADIEngineCrane()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	auto Part = [&](const TCHAR* Name) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		return C;
	};
	Frame = Part(TEXT("Frame"));
	// The frame (base, legs, mast) is what bumps into things and what a player's aim finds.
	Frame->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Boom = Part(TEXT("Boom"));
	RamBody = Part(TEXT("RamBody"));
	RamRod = Part(TEXT("RamRod"));
	Pump = Part(TEXT("Pump"));
	Tackle = Part(TEXT("Tackle"));
	// The boom and the ram are seen by the hands' aim too (Visibility only).
	for (UStaticMeshComponent* C : {Boom.Get(), RamBody.Get(), Pump.Get()})
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	for (int32 I = 0; I < 4; ++I)
	{
		Castors.Add(Part(*FString::Printf(TEXT("Castor%d"), I)));
		Wheels.Add(Part(*FString::Printf(TEXT("Wheel%d"), I)));
	}
	Hook = CreateDefaultSubobject<USceneComponent>(TEXT("Hook"));
	Hook->SetupAttachment(Root);
	RamCm = static_cast<float>(Linkage.Ram() * 100.0);
	Pose();
}

void ADIEngineCrane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIEngineCrane, RamCm);
	DOREPLIFETIME(ADIEngineCrane, bPumping);
	DOREPLIFETIME(ADIEngineCrane, bReleasing);
	DOREPLIFETIME(ADIEngineCrane, PushedBy);
	DOREPLIFETIME(ADIEngineCrane, Hung);
}

void ADIEngineCrane::BeginPlay()
{
	Super::BeginPlay();
	LoadModel();
	if (HasAuthority()) RamCm = static_cast<float>(Linkage.Ram() * 100.0);
	LastAt = GetActorLocation();
	bHaveLast = true;
	Pose();
}

void ADIEngineCrane::LoadModel()
{
	UStaticMesh* M[8];
	bModel = true;
	for (int32 I = 0; I < 8; ++I)
	{
		M[I] = PartMesh(PartNames[I]);
		if (!M[I]) bModel = false;
	}
	if (!bModel)
	{
		UE_LOG(LogDICrane, Warning, TEXT("[DeadIron] crane: no model in %s (run Tools/crane/ue_import_crane.py); drawn with engine shapes"), Folder);
		Placeholder();
		return;
	}
	Frame->SetStaticMesh(M[0]);
	Boom->SetStaticMesh(M[1]);
	RamBody->SetStaticMesh(M[2]);
	RamRod->SetStaticMesh(M[3]);
	Pump->SetStaticMesh(M[4]);
	Tackle->SetStaticMesh(M[5]);
	for (int32 I = 0; I < 4; ++I)
	{
		Castors[I]->SetStaticMesh(M[6]);
		Wheels[I]->SetStaticMesh(M[7]);
	}
	ReadFrame();
	UE_LOG(LogDICrane, Log, TEXT("[DeadIron] crane: model loaded, frame x->%s y->%s z->%s (%s)"), *AxisX.ToString(), *AxisY.ToString(), *AxisZ.ToString(),
		Hand > 0 ? TEXT("same hand") : TEXT("mirrored"));
}

void ADIEngineCrane::ReadFrame()
{
	// The importer measures how glTF's axes land (Data/Crane/axis_probe.glb) and leaves an
	// AxisX/AxisY/AxisZ socket on the frame's mesh, 1 cm along where each Blender axis went.
	const UStaticMesh* M = Frame->GetStaticMesh();
	auto Read = [&](const TCHAR* Name, FVector& Out) {
		if (const UStaticMeshSocket* S = M ? M->FindSocket(FName(Name)) : nullptr)
			if (!S->RelativeLocation.IsNearlyZero()) Out = S->RelativeLocation.GetSafeNormal();
	};
	Read(TEXT("AxisX"), AxisX);
	Read(TEXT("AxisY"), AxisY);
	Read(TEXT("AxisZ"), AxisZ);
	Hand = FVector::DotProduct(FVector::CrossProduct(AxisX, AxisY), AxisZ) >= 0.f ? 1.f : -1.f;
}

FQuat ADIEngineCrane::TurnAbout(const FVector& Axis, double Deg) const
{
	// A turn about the crane frame's axis a is, in Unreal's numbers, a turn about where a went, the
	// other way round if the importer mirrored the frame.
	return FQuat(Axis.GetSafeNormal(), FMath::DegreesToRadians(Deg) * Hand);
}

void ADIEngineCrane::Placeholder()
{
	static const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	static const TCHAR* CylPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, CylPath);
	if (!Cube || !Cyl) return;
	// The engine shapes are 1 m about their middles; each piece hangs on its part's pivot.
	auto Piece = [&](UStaticMeshComponent* On, UStaticMesh* Mesh, const FVector& At, const FVector& Scale, bool bCollide) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(On);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(At);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionProfileName(bCollide ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
		C->RegisterComponent();
	};
	const DeadIronWorkshop::CraneGeometry& G = Linkage.Geometry();
	Piece(Frame, Cube, ToUE(0.75, 0, 0.1), FVector(1.6f, 0.9f, 0.1f), true);
	Piece(Frame, Cube, ToUE(0.05, 0, 0.78), FVector(0.1f, 0.1f, 1.25f), true);
	Piece(Boom, Cube, ToUE(0.85, 0, 0), FVector(1.8f, 0.09f, 0.09f), false);
	Piece(RamBody, Cyl, FVector(0, 0, 35), FVector(0.08f, 0.08f, 0.7f), false);
	Piece(Tackle, Cyl, FVector(0, 0, -G.HookBelowTip * 50.0), FVector(0.03f, 0.03f, G.HookBelowTip), false);
}

void ADIEngineCrane::OnRep_Ram()
{
	if (!HasAuthority()) Linkage.SetRam(RamCm / 100.0);
	Pose();
}

float ADIEngineCrane::LoadKg() const
{
	return Hung ? Hung->Mass() : 0.f;
}

void ADIEngineCrane::Pose()
{
	using namespace DeadIronWorkshop;
	const CraneGeometry& G = Linkage.Geometry();
	const FQuat BoomQ = TurnAbout(AxisY, -Linkage.Boom());
	Boom->SetRelativeLocationAndRotation(ToUE(G.BoomPivot), BoomQ);
	const FQuat RamQ = TurnAbout(AxisY, -Linkage.RamTurnDeg());
	const FVector Base = ToUE(G.RamBase);
	RamBody->SetRelativeLocationAndRotation(Base, RamQ);
	RamRod->SetRelativeLocationAndRotation(ToUE(Linkage.RamTopAt(Linkage.Boom())), RamQ);
	// The pump handle rides on the ram's body and rocks down about its own pin.
	const FVector PumpRest = ToUE(G.PumpPivot[0], G.PumpPivot[1], G.PumpPivot[2]);
	Pump->SetRelativeLocationAndRotation(Base + RamQ.RotateVector(PumpRest - Base), RamQ * TurnAbout(AxisX, -Linkage.PumpDeg()));
	// The tackle hangs straight down from the tip; the hook point is where a part's eye is held.
	Tackle->SetRelativeLocationAndRotation(ToUE(Linkage.Tip()), FQuat::Identity);
	Hook->SetRelativeLocation(ToUE(Linkage.Hook()));
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector At = ToUE(G.Castors[I][0], G.Castors[I][1], G.CastorTop);
		const FQuat Swivel = TurnAbout(AxisZ, CastorYaw[I]);
		Castors[I]->SetRelativeLocationAndRotation(At, Swivel);
		Wheels[I]->SetRelativeLocationAndRotation(At + Swivel.RotateVector(ToUE(-G.CastorTrail, 0, G.WheelRadius - G.CastorTop)),
			Swivel * TurnAbout(AxisY, WheelTurn[I]));
	}
}

void ADIEngineCrane::RollCastors(float Dt)
{
	const FVector Now = GetActorLocation();
	if (!bHaveLast)
	{
		LastAt = Now;
		bHaveLast = true;
		return;
	}
	const FVector Moved = Now - LastAt;
	LastAt = Now;
	if (Moved.SizeSquared2D() < 0.0025f || Dt <= 0.f) return;   // under half a mm: standing
	const DeadIronWorkshop::CraneGeometry& G = Linkage.Geometry();
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Moved);
	// The way it rolled, in the crane frame's own numbers (the axes are unit and square to each other).
	const double Bx = FVector::DotProduct(Local, AxisX), By = FVector::DotProduct(Local, AxisY);
	for (int32 I = 0; I < 4; ++I)
	{
		// Each castor turns to point the way it rolls, its wheel trailing behind its swivel.
		const double Want = FMath::RadiansToDegrees(FMath::Atan2(By, Bx));
		const float Delta = FMath::FindDeltaAngleDegrees(CastorYaw[I], static_cast<float>(Want));
		const float Step = CastorTurnRate * Dt;
		CastorYaw[I] = static_cast<float>(FRotator::NormalizeAxis(CastorYaw[I] + FMath::Clamp(Delta, -Step, Step)));
		// Rolling (only along the way it points now; the rest scrubs while it turns).
		const double Yaw = FMath::DegreesToRadians(CastorYaw[I]);
		const double Along = Bx * FMath::Cos(Yaw) + By * FMath::Sin(Yaw);
		const float Turned = static_cast<float>(FMath::RadiansToDegrees(Along / (G.WheelRadius * 100.0)));
		WheelTurn[I] = static_cast<float>(FRotator::NormalizeAxis(WheelTurn[I] + Turned));
		WheelTurnTotal[I] += Turned;
	}
}

void ADIEngineCrane::HostPush(APawn* Who)
{
	if (!HasAuthority() || !Who || PushedBy) return;
	PushedBy = Who;
}

void ADIEngineCrane::HostLetGo()
{
	if (!HasAuthority()) return;
	PushedBy = nullptr;
	bPumping = false;
	bReleasing = false;
}

void ADIEngineCrane::HostControls(bool bPump, bool bRelease)
{
	if (!HasAuthority()) return;
	bPumping = bPump && !bRelease;
	bReleasing = bRelease;
}

void ADIEngineCrane::HostSetBoom(float Deg)
{
	if (!HasAuthority()) return;
	Linkage.SetBoom(Deg);
	RamCm = static_cast<float>(Linkage.Ram() * 100.0);
	Pose();
}

void ADIEngineCrane::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		if (Linkage.Step(DeltaSeconds, bPumping, bReleasing, LoadKg()))
			{ UE_LOG(LogDICrane, Verbose, TEXT("[DeadIron] crane: stroke %d, boom %.1f deg, hook %.0f cm"), Linkage.Strokes(), Linkage.Boom(), HookHeight()); }
		RamCm = static_cast<float>(Linkage.Ram() * 100.0);
		if (PushedBy)
		{
			// Pushed by its handle: it rolls to keep its push handle in front of whoever has it,
			// turned their way, on the floor. Heavier going with an engine on it.
			const DeadIronWorkshop::CraneGeometry& G = Linkage.Geometry();
			const FRotator Yaw(0.f, PushedBy->GetActorRotation().Yaw, 0.f);
			const FVector Grip = ToUE(G.PushGrip[0], 0.0, 0.0);
			const FVector Behind(Grip.X - StandBehindGrip, 0.f, -90.f);
			const FVector Want = PushedBy->GetActorLocation() - Yaw.RotateVector(Behind);
			const FVector Now = GetActorLocation();
			const float K = FMath::Clamp(DeltaSeconds * Follow / (1.f + LoadKg() / 300.f), 0.f, 1.f);
			SetActorLocationAndRotation(FMath::Lerp(Now, Want, K), FMath::RInterpTo(GetActorRotation(), Yaw, DeltaSeconds, 6.f / (1.f + LoadKg() / 300.f)), true);
		}
	}
	else
	{
		// The handle rocks as it's pumped (the ram's length itself comes from the host).
		if (bPumping || Linkage.Phase() > 0.0)
		{
			double P = Linkage.Phase() + DeltaSeconds / Linkage.Tuning().StrokeSeconds;
			if (P >= 1.0) P = bPumping ? P - 1.0 : 0.0;
			Linkage.SetPhase(P);
		}
	}
	RollCastors(DeltaSeconds);
	Pose();
}
