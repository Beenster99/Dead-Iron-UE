#include "Weld/DIWeldHands.h"
#include "Vehicle/DIPartIds.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DICarryPlace.h"
#include "Gear/DIGearSubsystem.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Sim/Weld/Drape.h"
#include "Sim/Weld/Plate.h"
#include "Sim/Workshop/Finish.h"
#include "UI/DIPrompts.h"
#include "Weld/DIWeldSubsystem.h"
#include "Weld/DIWelder.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include "Workshop/DIWorkshopTypes.h"

#include <string>

const FName UDIWeldHands::Claim(TEXT("weld"));

namespace DIWeldHandsDetail
{
using DeadIronSim::V3;
FVector ToF(const V3& V) { return FVector(V.x, V.y, V.z); }
std::string Std(FName N) { return DIPartIds::Std(N); }
FName PlateKind() { return FName(TEXT("plate")); }
} // namespace DIWeldHandsDetail
using namespace DIWeldHandsDetail;

// ---- a panel looked at ----

UStaticMeshComponent* FDIWeldPanel::Mesh() const
{
	if (ADILoosePart* L = Loose.Get()) return L->MeshComponent();
	if (UDITeardownComponent* T = Truck.Get()) return T->MeshOf(Part);
	return nullptr;
}

bool FDIWeldPanel::IsValid() const { return !Part.IsNone() && (Truck.IsValid() || Loose.IsValid()); }

const FDIPartFinish* FDIWeldPanel::Finish() const
{
	if (ADILoosePart* L = Loose.Get()) return &L->Finish();
	if (UDITeardownComponent* T = Truck.Get()) return T->FinishOf(Part);
	return nullptr;
}

UDIWeldHands::UDIWeldHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the kit's own tick, which clears its prompt line; before the carry hands', which put down what's
	// held with whatever is left of the click.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UDIWeldHands::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Ghost) Ghost->DestroyComponent();
	Ghost = nullptr;
	Super::EndPlay(Reason);
}

APlayerController* UDIWeldHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

ADIWelder* UDIWeldHands::TorchInHand() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIWelder> It(W); It; ++It)
		if (It->TorchHolder() == Me) return *It;
	return nullptr;
}

ADIWelder* UDIWeldHands::PlugInHand() const
{
	const AActor* Me = GetOwner();
	UWorld* W = GetWorld();
	if (!Me || !W) return nullptr;
	for (TActorIterator<ADIWelder> It(W); It; ++It)
		if (It->PlugHolder() == Me && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return *It;
	return nullptr;
}

void UDIWeldHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Host: key 1 with the torch or the plug in hand lets go of it (the kit's busy hands).
	if (GetOwner() && GetOwner()->HasAuthority() && !bBound)
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner()))
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIWelder::TorchBusyName) ServerHangTorch_Implementation();
				if (By == ADIWelder::PlugBusyName)
					if (ADIWelder* W = PlugInHand()) W->HostCoil();
			});
		}
	if (LocalPC()) Local(DeltaTime);
	else HideGhost();
}

// ---- frames ----

DeadIronSim::V3 UDIWeldHands::ToPart(FName Kind, const UStaticMeshComponent* C, const FVector& World)
{
	return DIPartShapes::FromMesh(Kind, C->GetComponentTransform().InverseTransformPosition(World));
}

DeadIronSim::V3 UDIWeldHands::DirToPart(FName Kind, const UStaticMeshComponent* C, const FVector& World)
{
	return DIPartShapes::DirFromMesh(Kind, C->GetComponentTransform().InverseTransformVectorNoScale(World));
}

FDIWeldPanel UDIWeldHands::PanelAt(const FVector& Eye, const FVector& Dir, float MaxDist) const
{
	FDIWeldPanel Out;
	Out.Dir = Dir;
	double Best = MaxDist;
	// Her panels, picked against their own triangles (the truck's part meshes have no collision).
	TArray<const AActor*> Trucks;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner()) continue;
			Trucks.Add(T->GetOwner());
			if (FVector::DistSquared(T->GetOwner()->GetActorLocation(), Eye) > FMath::Square(1500.0)) continue;
			double D = 0;
			FVector Nrm = -Dir;
			const FName P = T->PartAt(Eye, Dir, Best, D, &Nrm);
			if (!P.IsNone() && D < Best)
			{
				Best = D;
				Out.Normal = Nrm;
				Out.Truck = T;
				Out.Loose = nullptr;
				Out.Part = P;
				Out.Kind = T->Kind();
			}
		}
	// A panel lifted off: the world's own collision, then its own triangles for where exactly.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWeldLook), false);
	Q.AddIgnoredActor(GetOwner());
	Q.AddIgnoredActors(Trucks);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Best, ECC_Visibility, Q))
	{
		ADILoosePart* L = Cast<ADILoosePart>(Hit.GetActor());
		double D = Hit.Distance;
		if (L && L->MeshComponent())
			if (const FDIPartShape* S = DIPartShapes::ShapeOf(L->Kind(), L->Part(), L->MeshComponent()->GetStaticMesh()))
			{
				double TD = 0;
				FVector Nrm = Hit.ImpactNormal;
				if (DIPartShapes::Trace(*S, L->MeshComponent(), Eye, Dir, MaxDist, TD, &Nrm)) D = TD;
				Out.Normal = Nrm;
			}
		if (L)
		{
			Out.Truck = nullptr;
			Out.Loose = L;
			Out.Part = L->Part();
			Out.Kind = L->Kind();
			Best = D;
		}
		else if (Hit.Distance < Best)
			return FDIWeldPanel();   // (a wall, or something else, in front of her)
	}
	if (!Out.IsValid()) return FDIWeldPanel();
	Out.Dist = float(Best);
	Out.Hit = Eye + Dir * Best;
	return Out;
}

bool UDIWeldHands::PlateFor(const FDIWeldPanel& P, DeadIronWeld::PartPlate& Out, FString& Why)
{
	const FDIPartFinish* F = P.Finish();
	const UStaticMeshComponent* C = P.Mesh();
	if (!F || !C) return false;
	const DeadIronWorkshop::PartFinish S = F->ToSim();
	const DeadIronWeld::WeldTuning& T = UDIWeldSubsystem::Tune();
	const std::string No = DeadIronWeld::StickCheck(Std(P.Part), S, T);
	if (!No.empty())
	{
		Why = UTF8_TO_TCHAR(No.c_str());
		return false;
	}
	const std::vector<DeadIronWeld::Spot>& Open = UDIWeldSubsystem::SpotsOf(P.Kind, P.Part, S, C->GetStaticMesh());
	std::string FitWhy;
	if (!DeadIronWeld::Fit(Open, S.Plates, ToPart(P.Kind, C, P.Hit), DirToPart(P.Kind, C, -P.Dir), T, Out, &FitWhy, &UDIWeldSubsystem::UnderOf(Open, S.Plates)))
	{
		Why = UTF8_TO_TCHAR(FitWhy.c_str());
		return false;
	}
	return true;
}

bool UDIWeldHands::PlateAt(const FDIWeldPanel& P, float Turn, float HalfU, float HalfV, DeadIronWeld::PartPlate& Out, FString& Why)
{
	const FDIPartFinish* F = P.Finish();
	const UStaticMeshComponent* C = P.Mesh();
	if (!F || !C) return false;
	const DeadIronWorkshop::PartFinish S = F->ToSim();
	const DeadIronWeld::WeldTuning& T = UDIWeldSubsystem::Tune();
	const std::string No = DeadIronWeld::StickCheck(Std(P.Part), S, T);
	if (!No.empty())
	{
		Why = UTF8_TO_TCHAR(No.c_str());
		return false;
	}
	const std::vector<DeadIronWeld::Spot>& Open = UDIWeldSubsystem::SpotsOf(P.Kind, P.Part, S, C->GetStaticMesh());
	DeadIronSim::V3 At = ToPart(P.Kind, C, P.Hit);
	DeadIronSim::V3 Toward = DirToPart(P.Kind, C, P.Normal);
	if (Toward.Dot(DirToPart(P.Kind, C, -P.Dir)) < 0) Toward = -Toward;
	double Tn = Turn, Hu = HalfU, Hv = HalfV;
	std::string W;
	if (HalfU <= 0.f)
	{
		// (Not shaped yet: cut to the hole nearest the look, as it always was, and laid there.)
		DeadIronWeld::PartPlate Cut;
		if (!DeadIronWeld::Fit(Open, S.Plates, At, DirToPart(P.Kind, C, -P.Dir), T, Cut, &W, &UDIWeldSubsystem::UnderOf(Open, S.Plates)))
		{
			Why = UTF8_TO_TCHAR(W.c_str());
			return false;
		}
		At = Cut.C - Cut.N * (T.ThickMm / 2000.0 + 0.0008);
		Toward = Cut.N;
		Tn = DeadIronWeld::TurnOf(Cut.N, Cut.U);
		Hu = Cut.HalfU;
		Hv = Cut.HalfV;
	}
	if (!UDIWeldSubsystem::PlaceOn(P.Kind, P.Part, C->GetStaticMesh(), Open, S.Plates, At, Toward, Tn, Hu, Hv, Out, &W, HalfU <= 0.f))
	{
		Why = UTF8_TO_TCHAR(W.c_str());
		return false;
	}
	return true;
}

FVector UDIWeldHands::RunWorld(FName Kind, FName Part, const UStaticMeshComponent* C, const DeadIronWeld::PartPlate& P, int32 Seg)
{
	const DeadIronWeld::Drape& D = UDIWeldSubsystem::DrapeOf(Kind, Part, P, C ? C->GetStaticMesh() : nullptr);
	const DeadIronSim::V3 At = DeadIronWeld::RunOn(D, P, Seg, UDIWeldSubsystem::ThickM());
	return C ? C->GetComponentTransform().TransformPosition(DIPartShapes::ToMesh(Kind, At)) : FVector::ZeroVector;
}

// ---- the owner's machine ----

void UDIWeldHands::ShowGhost(const FDIWeldPanel& P, const DeadIronWeld::PartPlate& Plate)
{
	UStaticMeshComponent* C = P.Mesh();
	if (!C) return;
	if (!Ghost)
	{
		Ghost = NewObject<UProceduralMeshComponent>(GetOwner(), TEXT("WeldPlateGhost"));
		Ghost->SetUsingAbsoluteLocation(true);
		Ghost->SetUsingAbsoluteRotation(true);
		Ghost->SetUsingAbsoluteScale(true);
		Ghost->SetMobility(EComponentMobility::Movable);
		Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ghost->SetCastShadow(false);
		Ghost->bUseAsyncCooking = true;
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			GhostLook = UMaterialInstanceDynamic::Create(Base, this);
			// (The orange of the put-down square: where it will go.)
			GhostLook->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.42f, 0.04f));
		}
		Ghost->RegisterComponent();
	}
	// Laid over the panel's own shape, as it will lie once stuck: drawn in the part's frame, placed with it.
	if (GhostOn.Get() != C || GhostPlate != Plate)
	{
		GhostOn = C;
		GhostPlate = Plate;
		const DeadIronWeld::Drape& D = UDIWeldSubsystem::DrapeOf(P.Kind, P.Part, Plate, C->GetStaticMesh());
		DeadIronWeld::WeldMesh M;
		DeadIronWeld::PlateOf(D, Plate, UDIWeldSubsystem::ThickM(), M);
		TArray<FVector> Pos, Nrm;
		TArray<int32> Tri;
		TArray<FVector2D> Uv;
		Pos.Reserve(int32(M.Pos.size()));
		for (size_t I = 0; I < M.Pos.size(); ++I)
		{
			Pos.Add(DIPartShapes::ToMesh(P.Kind, M.Pos[I]));
			Nrm.Add(DIPartShapes::DirToMesh(P.Kind, M.Nrm[I]));
			Uv.Add(FVector2D(M.Uv[I * 2], M.Uv[I * 2 + 1]));
		}
		for (size_t I = 0; I + 2 < M.Idx.size(); I += 3)
		{
			int32 A = int32(M.Idx[I]), B = int32(M.Idx[I + 1]), E = int32(M.Idx[I + 2]);
			// (Unreal's front face, as DIConditionLook's twins: turned to match the corners' way.)
			const FVector F = FVector::CrossProduct(Pos[E] - Pos[A], Pos[B] - Pos[A]);
			if (FVector::DotProduct(F, Nrm[A] + Nrm[B] + Nrm[E]) < 0) Swap(B, E);
			Tri.Append({A, B, E});
		}
		Ghost->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (GhostLook) Ghost->SetMaterial(0, GhostLook);
	}
	Ghost->SetWorldTransform(C->GetComponentTransform());
	if (!Ghost->IsVisible()) Ghost->SetVisibility(true);
}

void UDIWeldHands::HideGhost()
{
	if (Ghost && Ghost->IsVisible()) Ghost->SetVisibility(false);
}

void UDIWeldHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!PC || PC->bShowMouseCursor || (K && K->PanelOpen()))
	{
		HideGhost();
		return;
	}
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bWorkDown = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	const bool bLetGoJust = FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop);
	if (ADIWelder* W = PlugInHand())
	{
		HideGhost();
		HoldingPlug(W, PC, bWorkJust, bLetGoJust);
		return;
	}
	if (ADIWelder* W = TorchInHand())
	{
		Torching(W, PC, bWorkJust, bWorkDown, bLetGoJust, Dt);
		return;
	}
	HeldFor = 0.0;
	ADIKitItem* Item = K ? K->Carrying() : nullptr;
	if (Item && Item->Kind() == PlateKind())
	{
		PlateInHand(Item, PC, bWorkJust);
		return;
	}
	HideGhost();
	if (K && K->HandsEmpty()) AtWelder(PC, bWorkJust);
}

void UDIWeldHands::PlateInHand(ADIKitItem* Item, APlayerController* PC, bool bWorkJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FDIWeldPanel P = PanelAt(Eye, Look.Vector(), Reach);
	const DeadIronWeld::WeldTuning& Tn = UDIWeldSubsystem::Tune();
	// (A new plate in hand: cut to the hole looked at again, until the player shapes it.)
	if (ShapedFor.Get() != Item)
	{
		ShapedFor = Item;
		bShaped = false;
	}
	// (The sheet in hand as bought; cut to its size while it's over a panel.)
	UStaticMeshComponent* M = Item->MeshComponent();
	const bool bCube = M && M->GetStaticMesh() && M->GetStaticMesh()->GetName() == TEXT("Cube");
	const double Bought = Tn.PlateCm, Thick = Tn.ThickMm / 10.0;
	if (!P.IsValid())
	{
		HideGhost();
		if (bCube) M->SetWorldScale3D(FVector(Bought, Bought, Thick) / 100.0);
		return;   // (the carry hands put it down as anything held)
	}
	if (K) K->ClaimAim(P.Dist, Claim);
	if (K && K->ClaimedBy() != Claim)
	{
		HideGhost();
		return;
	}
	const FString What = DIPartShapes::Label(P.Kind, P.Part);
	// Shaping it: the wheel sizes it, right mouse + wheel turns it, Shift + wheel makes it longer and narrower.
	const int32 Wheel = FDICarryPlace::Wheel(PC);
	if (Wheel != 0)
	{
		if (!bShaped)
		{
			// (From the cut it showed: its size and turn on the face looked at.)
			DeadIronWeld::PartPlate Was;
			FString Ignore;
			if (PlateAt(P, 0.f, 0.f, 0.f, Was, Ignore))
			{
				HandTurn = float(DeadIronWeld::TurnOf(Was.N, Was.U));
				HandHalfU = float(Was.HalfU);
				HandHalfV = float(Was.HalfV);
			}
			else
			{
				HandTurn = 0.f;
				HandHalfU = HandHalfV = float(Tn.PlateCm / 400.0);
			}
			bShaped = true;
		}
		const double Step = Tn.SizeStepCm / 200.0;
		const bool bTurn = FDIKeys::Down(PC, EDIKey::AltWork) || FDIKeys::PadDown(PC, EDIKey::AltWork);
		const bool bStretch = FDIKeys::Down(PC, EDIKey::Run) || FDIKeys::PadDown(PC, EDIKey::Run);
		double Hu = HandHalfU, Hv = HandHalfV;
		if (bTurn) HandTurn = float(FMath::UnwindRadians(HandTurn + Wheel * FMath::DegreesToRadians(Tn.TurnStepDeg)));
		else if (bStretch)
		{
			Hu += Wheel * Step;
			Hv -= Wheel * Step;
		}
		else
		{
			const double Grow = 1.0 + Wheel * Step / FMath::Max(Hu, Hv);
			Hu *= Grow;
			Hv *= Grow;
		}
		DeadIronWeld::ClampSize(Hu, Hv, Tn);
		HandHalfU = float(Hu);
		HandHalfV = float(Hv);
	}
	DeadIronWeld::PartPlate Cut;
	FString Why;
	if (!PlateAt(P, HandTurn, bShaped ? HandHalfU : 0.f, bShaped ? HandHalfV : 0.f, Cut, Why))
	{
		HideGhost();
		if (bCube) M->SetWorldScale3D(FVector(Bought, Bought, Thick) / 100.0);
		if (K)
			K->SetPrompt(FString::Printf(TEXT("Steel plate: the %s: %s%s"), *What, *Why,
				bShaped ? TEXT("   Wheel: bigger / smaller   {AltWork} + Wheel: turn it   {Run} + Wheel: longer / narrower") : TEXT("")));
		if (bWorkJust && !(K && K->WorkPressTaken()))
		{
			if (K) K->TakeWorkPress(Claim);
			if (K) K->Say(Why);
		}
		return;
	}
	ShowGhost(P, Cut);
	const FVector Size(Cut.HalfU * 200.0, Cut.HalfV * 200.0, Thick);
	if (bCube) M->SetWorldScale3D(Size / 100.0);
	if (K)
		K->SetPrompt(FString::Printf(TEXT("Steel plate on the %s (%.0f x %.0f cm, laid on the panel)   %s: stick it there   Wheel: bigger / smaller   {AltWork} + Wheel: turn it   {Run} + Wheel: longer / narrower   {Drop}: put it down"),
			*What, Size.X, Size.Y, *FDIPrompts::Key(EDIKey::Work)));
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		ServerStick(P.Truck.Get(), P.Part, P.Loose.Get(), Eye, Look.Vector(), HandTurn, bShaped ? HandHalfU : 0.f, bShaped ? HandHalfV : 0.f);
	}
}

void UDIWeldHands::Torching(ADIWelder* W, APlayerController* PC, bool bWorkJust, bool bWorkDown, bool bLetGoJust, float Dt)
{
	HideGhost();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (K) K->ClaimAim(0.f, Claim);
	if (bWorkJust && K) K->TakeWorkPress(Claim);
	if (bLetGoJust)
	{
		ServerHangTorch();
		return;
	}
	const FString Hang = TEXT("{Drop}: hang the torch back on the welder");
	if (!W->HasPower())
	{
		HeldFor = 0.0;
		if (K)
			K->SetPrompt(FString::Printf(TEXT("Welding torch: the welder has no power. Plug it into a wall socket, or the field generator out of the shed (the small one trips)   %s"), *Hang));
		return;
	}
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FDIWeldPanel P = PanelAt(Eye, Look.Vector(), Reach);
	const FDIPartFinish* F = P.IsValid() ? P.Finish() : nullptr;
	const UStaticMeshComponent* C = P.IsValid() ? P.Mesh() : nullptr;
	int32 PlateIx = -1, Seg = -1;
	int32 Runs = 0;
	bool bOnPlate = false;
	if (F && C)
	{
		const DeadIronSim::V3 At = ToPart(P.Kind, C, P.Hit);
		const double Near = UDIWeldSubsystem::Tune().EdgeNearCm / 100.0;
		double BestD = 1e9;
		for (int32 I = 0; I < F->Plates.Num(); ++I)
		{
			const DeadIronWeld::PartPlate S = F->Plates[I].ToSim();
			if (DeadIronWeld::Covers(S, At, 0.06)) bOnPlate = true;
			if (S.IsWelded()) continue;
			const int32 G = DeadIronWeld::SegmentNear(S, At, Near);
			if (G < 0) continue;
			const double D = (DeadIronWeld::SegmentMid(S, G) - At).Length();
			if (D < BestD)
			{
				BestD = D;
				PlateIx = I;
				Seg = G;
				Runs = DeadIronWeld::RunsWelded(S);
			}
		}
	}
	if (K)
	{
		const FString Key = FDIPrompts::Key(EDIKey::Work);
		K->SetPrompt(PlateIx >= 0 ? FString::Printf(TEXT("Welding torch: hold %s along the plate's edge (%d of %d runs welded)   %s"), *Key, Runs, 4 * DeadIronWeld::EdgeSegs, *Hang)
			: bOnPlate ? FString::Printf(TEXT("Welding torch: aim at the plate's edge to weld it   %s"), *Hang)
			: FString::Printf(TEXT("Welding torch: look at the edge of a steel plate stuck over a hole   %s"), *Hang));
	}
	if (!bWorkDown || PlateIx < 0)
	{
		HeldFor = 0.0;
		return;
	}
	HeldFor += Dt;
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now - LastSent >= SendEvery)
	{
		ServerWeld(P.Truck.Get(), P.Part, P.Loose.Get(), PlateIx, Seg, float(FMath::Min(HeldFor, 0.5)));
		HeldFor = 0.0;
		LastSent = Now;
	}
}

AActor* UDIWeldHands::GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!W || !Pw) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWeldGenLook), false, GetOwner());
	FHitResult Hit;
	AActor* Best = nullptr;
	float BestD = Reach;
	const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
	for (AActor* G : Pw->Generators())
	{
		if (Gear && Gear->HolderOf(G)) continue;
		FVector Mid, Half;
		G->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD + Half.Size() * 0.5f || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.9f) continue;
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != G) continue;
		BestD = D;
		Best = G;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIWeldHands::HoldingPlug(ADIWelder* W, APlayerController* PC, bool bWorkJust, bool bLetGoJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	float SD = Reach, GD = Reach;
	const int32 S = Pw ? Pw->SocketLookedAt(Eye, Look.Vector(), Reach, SD) : -1;
	AActor* Gen = GeneratorLookedAt(Eye, Look.Vector(), GD);
	const bool bGen = Gen && (S < 0 || GD < SD);
	const float Out = float(FVector::Dist(W->LeadOut(), GetOwner()->GetActorLocation())) / 100.f;
	const float Lead = float(ADIWorkPower::Rules().CableCm) / 100.f;
	if (K)
	{
		K->ClaimAim(0.f, Claim);
		const FString Key = FDIPrompts::Key(EDIKey::Work);
		const FString What = bGen ? FString::Printf(TEXT("%s: plug it into the %s"), *Key, *ADIWorkPower::NameOf(Gen))
			: S >= 0 ? FString::Printf(TEXT("%s: plug it into the socket"), *Key)
			: TEXT("Look at a wall socket or a generator to plug it in");
		K->SetPrompt(FString::Printf(TEXT("The welder's plug in your hand (%.0f of its %.0f m lead out)   %s   Left mouse anywhere else: let it go"), Out, Lead, *What));
	}
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bGen) ServerPlug(W, -1, Gen);
		else if (S >= 0) ServerPlug(W, S, nullptr);
		else ServerCoil(W);
	}
	else if (bLetGoJust) ServerCoil(W);
}

bool UDIWeldHands::AtWelder(APlayerController* PC, bool bWorkJust)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	UWorld* W = GetWorld();
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	// The welder's plug or its torch, whichever the look passes nearest to first (each a hand's breadth round).
	ADIWelder* Best = nullptr;
	bool bTorch = false;
	float BestD = Reach;
	for (TActorIterator<ADIWelder> It(W); It; ++It)
	{
		if (!It->IsInUse()) continue;
		FVector PlugAt;
		FRotator Rot;
		It->PlugPlace(PlugAt, Rot);
		const FVector TorchMid = (It->TorchTip() + It->TorchHook()) * 0.5;
		const TPair<FVector, float> Things[2] = {{PlugAt, PlugGrab}, {TorchMid, TorchGrab}};
		for (int32 I = 0; I < 2; ++I)
		{
			if (I == 0 && It->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) continue;
			if (I == 1 && It->TorchHolder()) continue;
			const float Along = float(FVector::DotProduct(Things[I].Key - Eye, Dir));
			if (Along <= 0.f || Along > Reach) continue;
			if (FVector::Dist(Eye + Dir * Along, Things[I].Key) > Things[I].Value) continue;
			const float D = float(FVector::Dist(Eye, Things[I].Key));
			if (D >= BestD) continue;
			BestD = D;
			Best = *It;
			bTorch = I == 1;
		}
	}
	if (!Best) return false;
	if (K)
	{
		K->ClaimAim(BestD - 5.f, Claim);
		if (K->ClaimedBy() != Claim) return false;
		const FString Key = FDIPrompts::Key(EDIKey::Work);
		if (bTorch)
			K->SetPrompt(FString::Printf(TEXT("The welder's torch%s   %s: take it, to weld a plate over a hole"), Best->HasPower() ? TEXT(" (it has power)") : TEXT(" (no power: plug the welder in)"), *Key));
		else
			K->SetPrompt(Best->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)
					? FString::Printf(TEXT("The welder's plug%s   %s: pull it out"), Best->HasPower() ? TEXT(" (it has power)") : TEXT(""), *Key)
					: FString::Printf(TEXT("The welder's plug   %s: take it, to plug it into a wall socket or the field generator"), *Key));
	}
	if (bWorkJust && !(K && K->WorkPressTaken()))
	{
		if (K) K->TakeWorkPress(Claim);
		if (bTorch) ServerTakeTorch(Best);
		else ServerTakePlug(Best);
	}
	return true;
}

// ---- the host ----

bool UDIWeldHands::HostNearTo(const FVector& At) const
{
	const AActor* O = GetOwner();
	return O && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear);
}

void UDIWeldHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}

void UDIWeldHands::ServerTakePlug_Implementation(ADIWelder* W)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !W || !W->IsInUse()) return;
	FVector At;
	FRotator Rot;
	W->PlugPlace(At, Rot);
	if (!HostNearTo(At) || W->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return;
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the plug"));
		return;
	}
	W->HostTakePlug(Who);
}

void UDIWeldHands::ServerPlug_Implementation(ADIWelder* W, int32 Socket, AActor* Gen)
{
	APawn* Who = Cast<APawn>(GetOwner());
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!Who || !W || !Pw || W->PlugHolder() != Who) return;
	FVector At;
	FRotator Rot;
	if (Gen ? !Pw->GenOutlet(Gen, 0, At, Rot) : !Pw->SocketOutlet(Socket, 0, At, Rot)) return;
	if (!HostNearTo(At)) return;
	int32 Outlet = 0;
	FString Why;
	if (!Pw->CanPlugThing(W, Socket, Gen, Outlet, Why))
	{
		ClientSay(Why);
		return;
	}
	if (Gen)
	{
		W->HostPlugGenerator(Gen, Outlet);
		const FDIGenerator* G = Pw->StateOf(Gen);
		const FString Name = ADIWorkPower::NameOf(Gen);
		const double Rated = ADIWorkPower::Rules().Kind(ADIWorkPower::KindOf(Gen)).RatedW;
		FString Say = G && G->bRunning ? FString::Printf(TEXT("The welder is plugged into the %s: it has power"), *Name)
										: FString::Printf(TEXT("The welder is plugged into the %s: start it (%s) for power"), *Name, *FDIPrompts::Key(EDIKey::Interact));
		if (Rated < UDIWeldSubsystem::Tune().ArcW) Say += FString::Printf(TEXT(". Its %.0f kW won't hold the arc: it will trip"), Rated / 1000.0);
		ClientSay(Say);
	}
	else
	{
		W->HostPlugWall(Socket, Outlet);
		ClientSay(TEXT("The welder is plugged into the wall: it has power"));
	}
}

void UDIWeldHands::ServerCoil_Implementation(ADIWelder* W)
{
	if (W && W->PlugHolder() == GetOwner()) W->HostCoil();
}

void UDIWeldHands::ServerTakeTorch_Implementation(ADIWelder* W)
{
	APawn* Who = Cast<APawn>(GetOwner());
	if (!Who || !W || !W->IsInUse() || !HostNearTo(W->TorchHook())) return;
	if (W->TorchHolder() && W->TorchHolder() != Who)
	{
		ClientSay(TEXT("Someone else has the torch"));
		return;
	}
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the torch"));
		return;
	}
	if (ADIWelder* Had = TorchInHand()) Had->HostHangTorch();
	W->HostTakeTorch(Who);
	if (!W->HasPower()) ClientSay(TEXT("The welder has no power: plug it into a wall socket or the field generator"));
}

void UDIWeldHands::ServerHangTorch_Implementation()
{
	if (ADIWelder* W = TorchInHand()) W->HostHangTorch();
}

DeadIronWorkshop::PartFinish* UDIWeldHands::HostFinish(UDITeardownComponent* T, FName& Part, ADILoosePart* L, DeadIronWorkshop::PartFinish& LooseCopy) const
{
	if (L)
	{
		if (!HostNearTo(L->GetActorLocation())) return nullptr;
		LooseCopy = L->Finish().ToSim();
		Part = L->Part();
		return &LooseCopy;
	}
	if (!T || Part.IsNone()) return nullptr;
	const UStaticMeshComponent* M = T->MeshOf(Part);
	if (!M || !(HostNearTo(M->Bounds.Origin) || HostNearTo(M->GetComponentLocation()))) return nullptr;
	return T->HostFinishFor(Part);
}

void UDIWeldHands::HostPublish(UDITeardownComponent* T, FName Part, ADILoosePart* L, const DeadIronWorkshop::PartFinish& F) const
{
	if (L) L->HostSetFinish(FDIPartFinish::FromSim(Part, F));
	else if (T) T->HostFinishChanged();
}

void UDIWeldHands::ServerStick_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, FVector Eye, FVector Dir, float Turn, float HalfU, float HalfV)
{
	APawn* Who = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	ADIKitItem* Item = K ? K->Carrying() : nullptr;
	// (Each refusal is logged: the hands-off check reads why a plate wouldn't stick.)
	if (!Who || !Item || Item->Kind() != PlateKind() || !HostNearTo(Eye))
	{
		LastRefusal = FString::Printf(TEXT("%s"), !Item || Item->Kind() != PlateKind() ? TEXT("no plate in hand") : TEXT("too far from where they look from"));
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
		return;
	}
	DeadIronWorkshop::PartFinish LooseCopy;
	DeadIronWorkshop::PartFinish* F = HostFinish(T, Part, L, LooseCopy);
	if (!F)
	{
		LastRefusal = FString::Printf(TEXT("the panel %s isn't near enough"), *Part.ToString());
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
		return;
	}
	// Where the look meets that panel, found again here.
	FDIWeldPanel P;
	P.Truck = L ? nullptr : T;
	P.Loose = L;
	P.Part = Part;
	P.Kind = L ? L->Kind() : T->Kind();
	P.Dir = Dir.GetSafeNormal();
	const UStaticMeshComponent* C = P.Mesh();
	if (!C)
	{
		LastRefusal = FString::Printf(TEXT("no drawn mesh for the panel %s"), *Part.ToString());
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
		return;
	}
	double D = 0;
	FVector Nrm = -P.Dir;
	if (T && !L)
	{
		const FName Met = T->PartAt(Eye, P.Dir, Reach * 1.5, D, &Nrm);
		if (Met != Part)
		{
			LastRefusal = FString::Printf(TEXT("the look meets %s, not %s"), Met.IsNone() ? TEXT("nothing of hers") : *Met.ToString(), *Part.ToString());
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
			return;
		}
	}
	else
	{
		const FDIPartShape* S = DIPartShapes::ShapeOf(P.Kind, Part, C->GetStaticMesh());
		if (!S || !DIPartShapes::Trace(*S, C, Eye, P.Dir, Reach * 1.5, D, &Nrm))
		{
			LastRefusal = FString::Printf(TEXT("the look misses the loose %s"), *Part.ToString());
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
			return;
		}
	}
	P.Hit = Eye + P.Dir * D;
	P.Normal = Nrm;
	const DeadIronWeld::WeldTuning& Tn = UDIWeldSubsystem::Tune();
	const std::string No = DeadIronWeld::StickCheck(Std(Part), *F, Tn);
	if (!No.empty())
	{
		LastRefusal = FString::Printf(TEXT("%hs"), No.c_str());
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
		ClientSay(UTF8_TO_TCHAR(No.c_str()));
		return;
	}
	// (Placed as the hands showed it: where the look meets the panel, turned and sized as shaped, laid on it.)
	DeadIronWeld::PartPlate Cut;
	FString Why;
	if (!PlateAt(P, Turn, FMath::Max(0.f, HalfU), FMath::Max(0.f, HalfV), Cut, Why))
	{
		LastRefusal = Why;
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: stick refused: %s"), *LastRefusal);
		ClientSay(Why);
		return;
	}
	LastRefusal.Reset();
	Cut.Sig = DeadIronWeld::CoatSig(*F);
	F->Plates.push_back(Cut);
	HostPublish(T, Part, L, *F);
	// The plate is on the panel: out of the hands.
	K->HostReleaseCarried();
	Item->Destroy();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] weld: %s stuck a %.0f x %.0f cm plate on %s"), *Who->GetName(), Cut.HalfU * 200.0, Cut.HalfV * 200.0, *Part.ToString());
	ClientSay(FString::Printf(TEXT("The plate is stuck over the hole in the %s. Weld it all round its edges with the welder's torch"), *DIPartShapes::Label(P.Kind, Part)));
}

void UDIWeldHands::ServerWeld_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, int32 Plate, int32 Seg, float Held)
{
	ADIWelder* W = TorchInHand();
	if (!W || Seg < 0 || Seg >= 4 * DeadIronWeld::EdgeSegs) return;
	// (Fed by a generator that has just tripped: no power, though the next power step hasn't said so yet.)
	bool bPower = W->HasPower();
	if (AActor* Gen = W->FedBy())
		if (const ADIWorkPower* Pw = ADIWorkPower::Find(this))
			if (const FDIGenerator* G = Pw->StateOf(Gen)) bPower = bPower && G->bRunning;
	if (!bPower)
	{
		ClientSay(TEXT("The welder has no power"));
		return;
	}
	DeadIronWorkshop::PartFinish LooseCopy;
	DeadIronWorkshop::PartFinish* F = HostFinish(T, Part, L, LooseCopy);
	if (!F || Plate < 0 || Plate >= int32(F->Plates.size())) return;
	DeadIronWeld::PartPlate& P = F->Plates[size_t(Plate)];
	if (P.IsWelded() || (P.Welded >> Seg) & 1u) return;
	const FName Kind = L ? L->Kind() : T->Kind();
	const UStaticMeshComponent* C = L ? L->MeshComponent() : T->MeshOf(Part);
	if (!C) return;
	// (Where the run lies on the panel: its edge laid over the panel's shape.)
	const FVector Mid = RunWorld(Kind, Part, C, P, Seg);
	// The torch's lead reaches the run, from the cart.
	if (FVector::Dist(Mid, W->TorchHook()) > UDIWeldSubsystem::Tune().TorchLeadCm + 80.0) return;
	// The first send strikes the arc; the run is laid once it holds (a generator too small for it has tripped by then).
	const bool bWasArcing = W->IsArcing();
	W->HostArc(Mid);
	if (!bWasArcing) return;
	const FString Key = FString::Printf(TEXT("%s/%s/%s/%d/%d"), T ? *T->GetName() : TEXT(""), L ? *L->GetName() : TEXT(""), *Part.ToString(), Plate, Seg);
	float& Sum = RunHeld.FindOrAdd(Key);
	Sum += FMath::Clamp(Held, 0.f, 0.5f);
	if (Sum < float(UDIWeldSubsystem::Tune().SegmentSeconds)) return;
	RunHeld.Remove(Key);
	DeadIronWeld::WeldRun(P, Seg);
	// (Nine runs in ten laid: the rest finish themselves, as blasting and painting do at 90%.)
	const bool bAuto = DeadIronWeld::AutoFinish(P, UDIWeldSubsystem::Tune());
	const bool bPlateDone = P.IsWelded();
	bool bSound = false;
	if (bPlateDone)
		bSound = DeadIronWeld::Settle(*F, UDIWeldSubsystem::SpotsOf(Kind, Part, *F, C->GetStaticMesh()), UDIWeldSubsystem::Tune());
	HostPublish(T, Part, L, *F);
	if (bPlateDone)
	{
		const FString What = DIPartShapes::Label(Kind, Part);
		const FString Last = bAuto ? TEXT("The last of the weld runs itself in: ") : TEXT("");
		ClientSay(bSound ? FString::Printf(TEXT("%sthe plate is welded all round: the %s is sound, no holes left. Prime it."), *Last, *What)
						 : FString::Printf(TEXT("%sthe plate is welded all round: that hole is closed. The %s has more to plate."), *Last, *What));
	}
}
