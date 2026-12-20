#include "Recovery/DIRecoveryState.h"
#include "Game/DISoundBank.h"

#include "Physics/DIRope.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "Recovery/DIRecoverySound.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Recovery/HookShape.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruck.h"

namespace DIRecoveryStateDetail
{
const TCHAR* CubeMesh = TEXT("/Engine/BasicShapes/Cube.Cube");
const TCHAR* CylinderMesh = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
// Steel wire, a nylon rope's orange, a yellow tree strap, a black block.
const FLinearColor Wire(0.06f, 0.06f, 0.065f);
// (The kinetic rope is Data/Physics/ropes.json kineticRope's colour now.)
const FLinearColor StrapColour(0.85f, 0.7f, 0.05f);
const FLinearColor BlockColour(0.12f, 0.12f, 0.12f);
const FLinearColor HookColour(0.75f, 0.12f, 0.04f);   // (a red forged hook: seen on her bumper)
const FLinearColor LatchColour(0.62f, 0.63f, 0.64f);  // (its spring latch: bright steel)
} // namespace DIRecoveryStateDetail
using namespace DIRecoveryStateDetail;

ADIRecoveryState::ADIRecoveryState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(20.f);
	PrimaryActorTick.bCanEverTick = true;
	// (After the trucks have been drawn this frame, so the cable leaves her fairlead where she is shown.)
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ADIRecoveryState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRecoveryState, Winches);
	DOREPLIFETIME(ADIRecoveryState, Ropes);
	DOREPLIFETIME(ADIRecoveryState, Straps);
	DOREPLIFETIME(ADIRecoveryState, Stowed);
	DOREPLIFETIME(ADIRecoveryState, Jobs);
	DOREPLIFETIME(ADIRecoveryState, Pullers);
	DOREPLIFETIME(ADIRecoveryState, Wild);
}

void ADIRecoveryState::OnRep_Wild()
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	for (int32 I = 0; I < Wild.Num(); I++)
		if (Wild[I].IsSet()) R->PlaceWild(I, Wild[I]);
}

void ADIRecoveryState::EndPlay(const EEndPlayReason::Type Reason)
{
	for (FWinchDraw& D : WinchDraws)
		if (D.Whine) D.Whine->Stop();
	Super::EndPlay(Reason);
}

const FDIWinchSnap* ADIRecoveryState::WinchOf(const ADITruck* T, int32 Which) const
{
	for (const FDIWinchSnap& W : Winches)
		if (W.Truck == T && int32(W.Which) == Which) return &W;
	return nullptr;
}

int32 ADIRecoveryState::StowedOn(const ADITruck* T, int32 Kind) const
{
	for (const FDIStowSnap& S : Stowed)
		if (S.Truck == T) return S.Count.IsValidIndex(Kind) ? int32(S.Count[Kind]) : 0;
	return 0;
}

const FDIStrapSnap* ADIRecoveryState::StrapOn(int32 Anchor) const
{
	for (const FDIStrapSnap& S : Straps)
		if (S.Anchor == Anchor) return &S;
	return nullptr;
}

const FDIPullerSnap* ADIRecoveryState::PullerOf(const APawn* Who) const
{
	for (const FDIPullerSnap& W : Pullers)
		if (Who && W.Owner == Who) return &W;
	return nullptr;
}

const FDIPullerSnap* ADIRecoveryState::PullerOn(int32 Anchor) const
{
	for (const FDIPullerSnap& W : Pullers)
		if (Anchor >= 0 && W.Anchor == Anchor && W.Place != uint8(DeadIronSim::EKitPlace::Laid)) return &W;
	return nullptr;
}

bool ADIRecoveryState::PullerDrawnAt(const FDIPullerSnap& W, FVector& Body, FVector& Hook) const
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return false;
	const DeadIronSim::EKitPlace Place = DeadIronSim::EKitPlace(W.Place);
	if (Place == DeadIronSim::EKitPlace::Laid)
	{
		Body = Hook = W.LaidAt;
		return true;
	}
	if (!R->Anchors().IsValidIndex(W.Anchor)) return false;
	Body = R->Anchors()[W.Anchor].At;
	if (Place == DeadIronSim::EKitPlace::Rigged && IsValid(W.OnTruck) && R->TowPoint(W.OnTruck, W.OnPoint, Hook)) return true;
	Hook = W.Owner ? UDIRecoverySubsystem::HandOf(W.Owner) : Body + FVector(100, 0, 0);
	return true;
}

bool ADIRecoveryState::HookDrawnAt(const FDIWinchSnap& W, FVector& Out) const
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return false;
	switch (DeadIronSim::EHook(W.Hook))
	{
	case DeadIronSim::EHook::Home:
		return false;
	case DeadIronSim::EHook::Held:
		if (W.Holder)
		{
			Out = UDIRecoverySubsystem::HandOf(W.Holder);
			return true;
		}
		Out = W.HookPos;
		return true;
	case DeadIronSim::EHook::Anchored:
	{
		FDIHookTarget T;
		T.Anchor = W.OnAnchor;
		T.Truck = W.OnTruck;
		T.Point = W.OnPoint;
		if (R->TargetAt(T, Out)) return true;
		Out = W.HookPos;
		return true;
	}
	default:
		Out = W.HookPos;
		return true;
	}
}

// ---- drawing ----

UMaterialInstanceDynamic* ADIRecoveryState::Look(const FLinearColor& Colour)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Base) return nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
	M->SetVectorParameterValue(TEXT("Color"), Colour);
	Made.Add(M);
	return M;
}

UDIRopeComponent* ADIRecoveryState::NewRope(FName Kind, float MaxCm)
{
	// A real rope (Physics/DIRope, Docs/Physics.md; quality plan Q5, 2026-12-08): Chaos beads that sag, lie on
	// the ground, drape over a log or her bumper and run straight when pulled, drawn as its twisted wire or
	// braided rope. Until 2026-12-08 the Cable component's own sim, with no collision: a slack line went
	// through the ground and through her (Q1 audit). What it pulls is still the recovery sim's.
	UDIRopeComponent* C = UDIRopeComponent::Make(this, Kind, MaxCm);
	if (C) Made.Add(C);
	return C;
}

UStaticMeshComponent* ADIRecoveryState::NewShape(const TCHAR* MeshPath, const FVector& SizeCm, const FLinearColor& Colour)
{
	UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetUsingAbsoluteLocation(true);
	S->SetUsingAbsoluteRotation(true);
	S->SetUsingAbsoluteScale(true);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPath)) S->SetStaticMesh(M);
	S->SetWorldScale3D(SizeCm / 100.f);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetCastShadow(true);
	if (UMaterialInstanceDynamic* M = Look(Colour)) S->SetMaterial(0, M);
	S->RegisterComponent();
	S->SetVisibility(false);
	Made.Add(S);
	return S;
}

UProceduralMeshComponent* ADIRecoveryState::NewHook()
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
	M->SetupAttachment(Root);
	M->SetUsingAbsoluteLocation(true);
	M->SetUsingAbsoluteRotation(true);
	M->SetUsingAbsoluteScale(true);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCastShadow(true);
	// A real forged hook, not a box (the person, 0.5.0: "Make the hooks on the trucks into actual hooks"):
	// its swivel eye, shank, bight and point, and the latch (Sim/Recovery/HookShape, hook_shape_test).
	// The cable's own spliced loop, linked through the swivel eye (the person, 2026-11-30: "make the eyes
	// actually link"): the mesh's origin is the loop's top, where the line ends, so the cable runs into the
	// loop and the hook hangs from it.
	const DeadIronSim::HookParts H = DeadIronSim::WinchHook();
	const FVector Top = FVector(H.LineAt.x, H.LineAt.y, H.LineAt.z) * 100.0;
	HookSeat = FVector(H.Seat.x, H.Seat.y, H.Seat.z) * 100.0 - Top;
	const DeadIronSim::HookMesh* Sections[3] = {&H.Body, &H.Latch, &H.Loop};
	const FLinearColor Colours[3] = {HookColour, LatchColour, Wire};
	for (int32 s = 0; s < 3; s++)
	{
		const DeadIronSim::HookMesh& Src = *Sections[s];
		TArray<FVector> Pos, Nrm;
		TArray<int32> Tri;
		for (size_t i = 0; i < Src.Pos.size(); i++)
		{
			Pos.Add(FVector(Src.Pos[i].x, Src.Pos[i].y, Src.Pos[i].z) * 100.0 - Top);
			Nrm.Add(FVector(Src.Nrm[i].x, Src.Nrm[i].y, Src.Nrm[i].z));
		}
		for (size_t t = 0; t + 2 < Src.Tri.size(); t += 3)
		{
			int32 A = Src.Tri[t], B = Src.Tri[t + 1], C = Src.Tri[t + 2];
			// (Unreal draws the face whose points go round the other way: keep every face turned out.)
			const FVector F = FVector::CrossProduct(Pos[C] - Pos[A], Pos[B] - Pos[A]);
			if (FVector::DotProduct(F, Nrm[A] + Nrm[B] + Nrm[C]) < 0) Swap(B, C);
			Tri.Append({A, B, C});
		}
		M->CreateMeshSection_LinearColor(s, Pos, Tri, Nrm, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInstanceDynamic* L = Look(Colours[s])) M->SetMaterial(s, L);
	}
	M->RegisterComponent();
	M->SetVisibility(false);
	Made.Add(M);
	return M;
}

void ADIRecoveryState::Lay(UDIRopeComponent* C, const FVector& From, const FVector& To, double LengthCm)
{
	if (C) C->Lay(From, To, float(FMath::Max(LengthCm, FVector::Dist(From, To))));
}

bool ADIRecoveryState::WinchLineDrawn(const ADITruck* T, TArray<FVector>& Out) const
{
	Out.Reset();
	const FWinchDraw* D = WinchDraws.FindByPredicate([T](const FWinchDraw& X) { return X.Truck.Get() == T && X.Which == 0; });
	if (!D || !D->Cable || !D->Cable->IsShown()) return false;
	D->Cable->GetPoints(Out);
	if (D->Second && D->Second->IsShown())
	{
		TArray<FVector> More;
		D->Second->GetPoints(More);
		Out.Append(More);
	}
	return Out.Num() > 0;
}

void ADIRecoveryState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_DedicatedServer) return;
	DrawWinches(DeltaSeconds);
	DrawRopes();
	DrawStraps();
	DrawPullers(DeltaSeconds);
}

void ADIRecoveryState::DrawWinches(float Dt)
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	for (FWinchDraw& D : WinchDraws) D.bUsed = false;
	for (const FDIWinchSnap& W : Winches)
	{
		ADITruck* T = W.Truck;
		if (!IsValid(T)) continue;
		FWinchDraw* D = WinchDraws.FindByPredicate([T, &W](const FWinchDraw& X) { return X.Truck.Get() == T && X.Which == W.Which; });
		if (!D)
		{
			FWinchDraw N;
			N.Truck = T;
			N.Which = W.Which;
			// (Made for her whole drum: the beads spread out as it pays out.)
			const DeadIronSim::RecoverySpec* Spec = R->SpecFor(T);
			const double Drum = Spec ? (W.Which && Spec->HasRear ? Spec->RearWinch.MaxCable : Spec->Winch.MaxCable) : 45.0;
			N.Cable = NewRope(TEXT("winchWire"), float(Drum * 100.0) + 100.f);
			N.Second = NewRope(TEXT("winchWire"), float(Drum * 100.0) + 100.f);
			N.Hook = NewHook();
			N.Voice = UDIRecoverySound::NewWinch(this, true);
			Made.Add(N.Voice);
			N.Whine = UGameplayStatics::SpawnSoundAttached(N.Voice, T->GetRootComponent(), NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, false);
			if (N.Whine) Made.Add(N.Whine);
			D = &WinchDraws.Add_GetRef(N);
		}
		D->bUsed = true;
		FVector From = FVector::ZeroVector;
		const bool bFair = R->Fairlead(T, From, W.Which);
		FVector Hook = FVector::ZeroVector;
		const bool bOut = bFair && HookDrawnAt(W, Hook);
		// The hook lying or dragged eases to where the host says it is; in a hand or on a point it is there.
		if (bOut && DeadIronSim::EHook(W.Hook) == DeadIronSim::EHook::Ground && D->bHaveShown)
			Hook = FMath::VInterpTo(D->Shown, Hook, Dt, 12.f);
		D->Shown = Hook;
		D->bHaveShown = bOut;
		FVector Rest;
		if (!bOut && bFair && DeadIronSim::EHook(W.Hook) == DeadIronSim::EHook::Home && R->HookRest(T, Rest, W.Which))
		{
			// Home: on its rest at her bumper, the cable's last few centimetres out of the fairlead to it, so
			// there is a winch to see and a hook to take (0.4.0, the person: "neither has a winch on the front").
			// (The cable into its loop, linked through the hook's eye; the hook hangs from the rest, its point
			// toward her nose.)
			const FVector Hang = Rest;
			// (Wound on her drum: a stub drawn from fairlead to rest, not the drum's whole cable of beads packed
			// into her bumper, which shoved her along, 9 Dec: UDIRopeComponent::SetStowed.)
			if (D->Cable) D->Cable->SetStowed(true);
			Lay(D->Cable, From, Hang, FVector::Dist(From, Hang));
			D->Second->SetShown(false);
			const FVector Up = T->GetActorUpVector();
			// (It points on from the fairlead past its rest: out at her nose for a front winch, away from her tail
			// for a rear one, along her deck for the Carrier's deck winch.)
			FVector Nose = FVector::VectorPlaneProject(Rest - From, Up).GetSafeNormal();
			if (Nose.IsNearlyZero()) Nose = FVector::VectorPlaneProject(T->DesignFrame().GetUnitAxis(EAxis::Y) * (W.Which ? 1.0 : -1.0), Up).GetSafeNormal();
			D->Hook->SetWorldLocationAndRotation(Rest, FRotationMatrix::MakeFromXZ(Nose.IsNearlyZero() ? T->GetActorForwardVector() : Nose, Up).ToQuat());
			D->Hook->SetVisibility(true);
		}
		else if (!bOut)
		{
			D->Cable->SetShown(false);
			D->Second->SetShown(false);
			D->Hook->SetVisibility(false);
		}
		else
		{
			const bool bTaut = W.Tension > 50.f;
			// Taut, a wire rope runs dead straight from fairlead to hook: drawn so, its beads out of Chaos (9 Dec,
			// bay:tow: under the winch's 80 kN the drum's beads, laid through her bumper and the Scout's, tore apart
			// and were laid out again every frame). Slack, it is Chaos's again, sagging and lying on what it meets.
			// (Taut past 500 N, slack again under 100 N: not flicking between the two at the edge.)
			D->bTautDrawn = D->bTautDrawn ? W.Tension > 100.f : W.Tension > 500.f;
			if (D->Cable) D->Cable->SetStowed(D->bTautDrawn);
			if (D->Second) D->Second->SetStowed(D->bTautDrawn);
			const double Out = double(W.Cable) * 100.0;
			FVector Block;
			const bool bVia = W.Via >= 0 && R->Anchors().IsValidIndex(W.Via);
			if (bVia) Block = R->Anchors()[W.Via].At;
			// The hook hangs from the line's end, turned along it. On a post, tree or tow point that point sits
			// in its bight, and the line runs to its eye.
			const FVector Along = (Hook - (bVia ? Block : From)).GetSafeNormal();
			const FQuat Q = FRotationMatrix::MakeFromZ(-Along).ToQuat();
			const bool bOn = W.OnAnchor >= 0 || IsValid(W.OnTruck);
			const FVector Eye = bOn ? Hook - Q.RotateVector(HookSeat) : Hook;
			if (bVia)
			{
				const double A = FVector::Dist(From, Block), B = FVector::Dist(Block, Eye);
				// (The slack shared between the two lines by their lengths.)
				const double Slack = bTaut ? 0.0 : FMath::Clamp(Out - A - B, 0.0, 0.15 * (A + B) + 50.0);
				Lay(D->Cable, From, Block, A + Slack * A / FMath::Max(A + B, 1.0));
				Lay(D->Second, Block, Eye, B + Slack * B / FMath::Max(A + B, 1.0));
			}
			else
			{
				const double A = FVector::Dist(From, Eye);
				Lay(D->Cable, From, Eye, bTaut ? A : FMath::Min(FMath::Max(Out, A), A * 1.15 + 50.0));
				D->Second->SetShown(false);
			}
			D->Hook->SetWorldLocationAndRotation(Eye, Q);
			D->Hook->SetVisibility(true);
		}
		// Her winch's whine: only while it works.
		const bool bWorking = W.bRunning && W.Lever != 0 && DeadIronSim::EHook(W.Hook) != DeadIronSim::EHook::Home;
		const float Strain = FMath::Clamp(W.Tension / FMath::Max(W.Pull, 1.f), 0.f, 1.5f);
		if (D->Voice) D->Voice->SetWinch(70.f + W.Rpm * 0.07f - 25.f * Strain, bWorking ? 0.05f + 0.06f * Strain : 0.f);
		if (D->Whine)
		{
			if (bFair) D->Whine->SetWorldLocation(From);
			if (!D->Whine->IsPlaying()) D->Whine->Play();
		}
	}
	for (int32 i = WinchDraws.Num() - 1; i >= 0; i--)
	{
		FWinchDraw& D = WinchDraws[i];
		if (D.bUsed) continue;
		if (D.Cable) D.Cable->DestroyComponent();
		if (D.Second) D.Second->DestroyComponent();
		if (D.Hook) D.Hook->DestroyComponent();
		if (D.Whine) D.Whine->DestroyComponent();
		WinchDraws.RemoveAt(i);
	}
}

void ADIRecoveryState::DrawRopes()
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	const double Length = R->KitTuning().Rope.Length * 100.0;
	for (FRopeDraw& D : RopeDraws) D.bUsed = false;
	for (const FDIRopeSnap& S : Ropes)
	{
		FRopeDraw* D = RopeDraws.FindByPredicate([&S](const FRopeDraw& X) { return X.Piece == S.Piece; });
		if (!D)
		{
			FRopeDraw N;
			N.Piece = S.Piece;
			N.Cable = NewRope(TEXT("kineticRope"), float(R->KitTuning().Rope.Length * 100.0) + 50.f);
			D = &RopeDraws.Add_GetRef(N);
		}
		D->bUsed = true;
		FVector A, B;
		bool bOk = IsValid(S.TruckA) && R->TowPoint(S.TruckA, S.PointA, A);
		if (bOk && IsValid(S.TruckB)) bOk = R->TowPoint(S.TruckB, S.PointB, B);
		else if (bOk && S.Holder) B = UDIRecoverySubsystem::HandOf(S.Holder);
		else bOk = false;
		if (!bOk)
		{
			D->Cable->SetShown(false);
			continue;
		}
		// Slack it lies in a curve on the ground; stretched it runs straight.
		Lay(D->Cable, A, B, Length);
	}
	for (int32 i = RopeDraws.Num() - 1; i >= 0; i--)
		if (!RopeDraws[i].bUsed)
		{
			if (RopeDraws[i].Cable) RopeDraws[i].Cable->DestroyComponent();
			RopeDraws.RemoveAt(i);
		}
}

void ADIRecoveryState::DrawStraps()
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	for (FStrapDraw& D : StrapDraws) D.bUsed = false;
	for (const FDIStrapSnap& S : Straps)
	{
		if (!R->Anchors().IsValidIndex(S.Anchor)) continue;
		const FDIAnchor& A = R->Anchors()[S.Anchor];
		FStrapDraw* D = StrapDraws.FindByPredicate([&S](const FStrapDraw& X) { return X.Piece == S.Piece; });
		if (!D)
		{
			FStrapDraw N;
			N.Piece = S.Piece;
			// A band round the trunk (a little wider than it, so it never shares the bark's face) and its block.
			const float Round = A.bTree ? 56.f : 30.f;
			N.Band = NewShape(CylinderMesh, FVector(Round, Round, 7.f), StrapColour);
			N.Block = NewShape(CubeMesh, FVector(9.f, 6.f, 16.f), BlockColour);
			D = &StrapDraws.Add_GetRef(N);
		}
		D->bUsed = true;
		D->Band->SetWorldLocationAndRotation(A.At, FQuat::Identity);
		D->Band->SetVisibility(true);
		// The block hangs off the band on the side its winch line comes from (or the trunk's front).
		FVector Side(1, 0, 0);
		for (const FDIWinchSnap& W : Winches)
			if (W.Via == S.Anchor && IsValid(W.Truck))
			{
				FVector F;
				if (R->Fairlead(W.Truck, F, W.Which)) Side = FVector(F.X - A.At.X, F.Y - A.At.Y, 0.0).GetSafeNormal();
			}
		const float Out = A.bTree ? 36.f : 22.f;
		D->Block->SetWorldLocationAndRotation(A.At + Side * Out, FRotationMatrix::MakeFromX(Side).ToQuat());
		D->Block->SetVisibility(true);
	}
	for (int32 i = StrapDraws.Num() - 1; i >= 0; i--)
		if (!StrapDraws[i].bUsed)
		{
			if (StrapDraws[i].Band) StrapDraws[i].Band->DestroyComponent();
			if (StrapDraws[i].Block) StrapDraws[i].Block->DestroyComponent();
			StrapDraws.RemoveAt(i);
		}
}

UStaticMeshComponent* ADIRecoveryState::NewToolMesh(const TCHAR* Id, const FVector& StandInCm, const FLinearColor& Colour)
{
	// The Blender model (Tools/tools/blender_hand_tools.py, imported to /Game/Tools by ue_import_tools.py); a plain box
	// stands in only until it is imported (Data/Quality/standins.json).
	const FString Path = FString::Printf(TEXT("/Game/Tools/SM_%s.SM_%s"), Id, Id);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (!Mesh) return NewShape(CubeMesh, StandInCm, Colour);
	UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this);
	S->SetupAttachment(Root);
	S->SetUsingAbsoluteLocation(true);
	S->SetUsingAbsoluteRotation(true);
	S->SetUsingAbsoluteScale(true);
	S->SetStaticMesh(Mesh);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetCastShadow(true);
	S->RegisterComponent();
	S->SetVisibility(false);
	Made.Add(S);
	return S;
}

void ADIRecoveryState::DrawPullers(float Dt)
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!R) return;
	const DeadIronSim::KitTuning& Kt = R->KitTuning();
	for (FPullerDraw& D : PullerDraws) D.bUsed = false;
	for (const FDIPullerSnap& W : Pullers)
	{
		FPullerDraw* D = PullerDraws.FindByPredicate([&W](const FPullerDraw& X) { return X.Piece == W.Piece; });
		if (!D)
		{
			FPullerDraw N;
			N.Piece = W.Piece;
			N.Body = NewToolMesh(TEXT("handWinchBody"), FVector(60.f, 9.f, 17.f), FLinearColor(0.12f, 0.22f, 0.1f));
			N.Lever = NewToolMesh(TEXT("handWinchLever"), FVector(3.5f, 3.5f, 80.f), FLinearColor(0.12f, 0.22f, 0.1f));
			// (Its own short sling round the trunk, a little wider than it so it never shares the bark's face.)
			N.Sling = NewShape(CylinderMesh, FVector(56.f, 56.f, 5.f), FLinearColor(0.1f, 0.1f, 0.1f));
			N.Wire = NewRope(TEXT("winchWire"), float(Kt.Puller.Cable * 100.0) + 100.f);
			N.Hook = NewHook();
			N.Strokes = W.Strokes;
			D = &PullerDraws.Add_GetRef(N);
		}
		D->bUsed = true;
		FVector At, Hook;
		if (!PullerDrawnAt(W, At, Hook))
		{
			D->Body->SetVisibility(false);
			D->Lever->SetVisibility(false);
			D->Sling->SetVisibility(false);
			D->Wire->SetShown(false);
			D->Hook->SetVisibility(false);
			continue;
		}
		const bool bLaid = DeadIronSim::EKitPlace(W.Place) == DeadIronSim::EKitPlace::Laid;
		// The lever swings to and fro a stroke at a time; let out, it is in the reverse socket.
		if (W.Strokes != D->Strokes)
		{
			D->bOnRev = W.Strokes < D->Strokes;
			D->Strokes = W.Strokes;
		}
		const float Want = (W.Strokes & 1) ? 0.6f : -0.6f;
		D->Swing = FMath::FInterpTo(D->Swing, bLaid ? -1.2f : Want, Dt, 10.f);
		if (bLaid)
		{
			// Broken: lying on its side where it fell, the lever beside it, the wire slack in a heap.
			const FQuat Q = FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(W.LaidYaw), -FMath::Sin(W.LaidYaw))), 90.0).Quaternion();
			D->Body->SetWorldLocationAndRotation(At + FVector(0, 0, 5), Q);
			D->Body->SetVisibility(true);
			D->Lever->SetWorldLocationAndRotation(At + Q.RotateVector(FVector(20, 0, 15)), Q * FRotator(-80, 0, 0).Quaternion());
			D->Lever->SetVisibility(true);
			D->Sling->SetVisibility(false);
			D->Wire->SetShown(false);
			D->Hook->SetVisibility(false);
			continue;
		}
		const bool bTree = R->Anchors().IsValidIndex(W.Anchor) && R->Anchors()[W.Anchor].bTree;
		const float Trunk = bTree ? 28.f : 15.f;
		D->Sling->SetWorldScale3D(FVector(Trunk * 2.f + 4.f, Trunk * 2.f + 4.f, 5.f) / 100.f);
		D->Sling->SetWorldLocationAndRotation(At, FQuat::Identity);
		D->Sling->SetVisibility(true);
		// The casing hangs off the trunk on its sling, pulled straight along the wire toward the hook.
		const FVector Flat = FVector(Hook.X - At.X, Hook.Y - At.Y, 0.0).GetSafeNormal();
		const FVector Out = Flat.IsNearlyZero() ? FVector(1, 0, 0) : Flat;
		const FVector Origin = At + Out * (Trunk + 8.f);
		FVector Along = (Hook - Origin).GetSafeNormal();
		if (Along.IsNearlyZero()) Along = Out;
		const FQuat Q = FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).ToQuat();
		D->Body->SetWorldLocationAndRotation(Origin, Q);
		D->Body->SetVisibility(true);
		const FName Sock = D->bOnRev ? FName(TEXT("Rev")) : FName(TEXT("Fwd"));
		const FTransform Pivot = D->Body->DoesSocketExist(Sock) ? D->Body->GetSocketTransform(Sock) : FTransform(Q, Origin + Q.RotateVector(FVector(D->bOnRev ? 10.f : 35.f, 0, 15.f)));
		D->Lever->SetWorldLocationAndRotation(Pivot.GetLocation(), Q * FQuat(FVector::RightVector, D->Swing));
		D->Lever->SetVisibility(true);
		FVector From = D->Body->DoesSocketExist(TEXT("Wire")) ? D->Body->GetSocketLocation(TEXT("Wire")) : Origin + Along * 60.f;
		// The hook on its tow point (the point in its bight), or in the owner's hand.
		const bool bOn = DeadIronSim::EKitPlace(W.Place) == DeadIronSim::EKitPlace::Rigged;
		const FVector Line = (Hook - From).GetSafeNormal();
		const FQuat HQ = FRotationMatrix::MakeFromZ(-Line).ToQuat();
		const FVector Eye = bOn ? Hook - HQ.RotateVector(HookSeat) : Hook;
		D->Hook->SetWorldLocationAndRotation(Eye, HQ);
		D->Hook->SetVisibility(true);
		// Taut, the wire runs dead straight (out of Chaos); slack, it sags and lies on what it meets.
		D->bTaut = D->bTaut ? W.Load > 100.f : W.Load > 500.f;
		D->Wire->SetStowed(D->bTaut);
		const double A = FVector::Dist(From, Eye);
		const double OutCm = bOn ? double(W.Cable) * 100.0 : A * 1.1 + 20.0;
		Lay(D->Wire, From, Eye, D->bTaut ? A : FMath::Min(FMath::Max(OutCm, A), A * 1.15 + 50.0));
	}
	for (int32 i = PullerDraws.Num() - 1; i >= 0; i--)
	{
		FPullerDraw& D = PullerDraws[i];
		if (D.bUsed) continue;
		for (UPrimitiveComponent* C : {static_cast<UPrimitiveComponent*>(D.Body), static_cast<UPrimitiveComponent*>(D.Lever), static_cast<UPrimitiveComponent*>(D.Sling), static_cast<UPrimitiveComponent*>(D.Hook)})
			if (C) C->DestroyComponent();
		if (D.Wire) D.Wire->DestroyComponent();
		PullerDraws.RemoveAt(i);
	}
}

void ADIRecoveryState::MulticastEvents_Implementation(const TArray<FDIRecoveryNetEvent>& Events)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	for (const FDIRecoveryNetEvent& E : Events)
	{
		// The soundscape's recordings (Game/DISoundBank): a hook on or off, a line or plank breaking, a spade, the
		// winch's clutch slipping. Computed thumps where they aren't there.
		static const TCHAR* const Recorded[] = {TEXT("hook"), TEXT("hook"), TEXT("crack"), TEXT("dig"), TEXT("winch_slip"),
			TEXT("handwinch_in"), TEXT("handwinch_out"), TEXT("shear_pin")};
		if (E.Kind < UE_ARRAY_COUNT(Recorded) && DISoundBank::Play(this, Recorded[E.Kind], E.At, E.Kind <= 1 ? FMath::Clamp(E.Strength, 0.4f, 1.5f) : 1.f)) continue;
		const TArray<UDIRecoverySound::FThump> T = UDIRecoverySound::ThumpsFor(E.Kind, E.Strength);
		float Seconds = 0.f;
		UDIRecoverySound* S = UDIRecoverySound::NewBurst(this, T, Seconds);
		if (UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(this, S, E.At, FRotator::ZeroRotator, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, true))
		{
			// (A computed sound has no end of its own: stopped when its thumps have died away.)
			TWeakObjectPtr<UAudioComponent> Weak(C);
			FTimerHandle H;
			GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [Weak]() {
				if (Weak.IsValid()) Weak->Stop();
			}), Seconds + 0.1f, false);
		}
	}
}
