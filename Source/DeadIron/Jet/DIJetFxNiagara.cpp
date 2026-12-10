// The blaster's, the guns' and the oil can's jets as hand-authored Niagara systems (Docs/WorkshopFx.md).
// The parameters set here are the contract in Fx/DIAuthoredFx.cpp (JetParams); -DIWorkFxCheck checks the
// authored systems keep to it.
#include "Jet/DIJetFx.h"

#include "DeadIron.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Fx/DIAuthoredFx.h"
#include "NiagaraComponent.h"

const TCHAR* ADIJetFx::NiagaraSystemFor(DeadIronJet::EJet K)
{
	switch (K)
	{
	case DeadIronJet::EJet::Grit: return TEXT("NS_DIBlast");
	case DeadIronJet::EJet::Paint: return TEXT("NS_DIPaintSpray");
	case DeadIronJet::EJet::Oil: return TEXT("NS_DIOilSpray");
	default: return nullptr;   // (the washer's water: the rain and snow thread's own jet)
	}
}

bool ADIJetFx::Busy() const
{
	if (Sim && !Sim->Idle()) return true;
	// The authored system: on for its linger after the trigger, then a few seconds more for what is in the
	// air to settle before the jet (and its component) may go.
	return Niagara && NiagaraQuiet < NiagaraLinger() + 6.0;
}

double ADIJetFx::NiagaraLinger() const { return Kind == DeadIronJet::EJet::Grit ? 10.0 : 5.0; }

bool ADIJetFx::FeedNiagara(const FDIJetAim& A, float Dt)
{
	const TCHAR* System = NiagaraSystemFor(Kind);
	if (!System)
	{
		if (Niagara) Niagara->Deactivate();
		return false;
	}
	// Another kind in hand: the old one's system lets what's in the air finish, the new one is made.
	if (!Niagara || NiagaraKind != Kind)
	{
		if (Niagara)
		{
			Niagara->Deactivate();
			Niagara->SetAutoDestroy(true);
			Niagara = nullptr;
		}
		NiagaraKind = Kind;
		Trigger = 0.f;
		Niagara = DIAuthoredFx::Make(this, System, FName(*FString::Printf(TEXT("Jet_%s"), System)));
	}
	// (Missing: the error is in the log once, and nothing older stands in for it: Docs/Authoring.md rule 3.)
	if (!Niagara) return true;

	// The trigger eased (a squeeze and a let-go, not a switch).
	Trigger = FMath::FInterpConstantTo(Trigger, A.bFiring ? 1.f : 0.f, Dt, A.bFiring ? 8.f : 5.f);
	const DeadIronJet::JetTuning& T = Sim->T;
	UNiagaraComponent* C = Niagara;
	C->SetVariablePosition(TEXT("User.Nozzle"), A.Nozzle);
	C->SetVariableVec3(TEXT("User.Aim"), A.Dir.GetSafeNormal());
	C->SetVariableFloat(TEXT("User.Firing"), Trigger);
	C->SetVariableFloat(TEXT("User.Rate"), float(T.Rate));
	C->SetVariableFloat(TEXT("User.Speed"), float(T.Speed));
	C->SetVariableFloat(TEXT("User.Cone"), float(T.Cone));
	C->SetVariableFloat(TEXT("User.Reach"), float(T.Reach));
	C->SetVariableFloat(TEXT("User.Hit"), A.bHit ? 1.f : 0.f);
	C->SetVariablePosition(TEXT("User.HitAt"), A.bHit ? A.At : A.Nozzle + A.Dir.GetSafeNormal() * T.Reach);
	C->SetVariableVec3(TEXT("User.HitNormal"), A.Normal.GetSafeNormal());
	C->SetVariableFloat(TEXT("User.FloorZ"), float(Sim->FloorZ));
	if (A.bFiring) Colour = A.Colour;
	C->SetVariableLinearColor(TEXT("User.Colour"), FLinearColor(Colour));
	// The bounds: the nozzle, where it lands, how far it can fly, and down to the floor.
	FBox Box(EForceInit::ForceInit);
	Box += A.Nozzle;
	Box += (A.bHit ? A.At : A.Nozzle + A.Dir.GetSafeNormal() * T.Reach);
	Box = Box.ExpandBy(FMath::Max(150.0, 0.5 * double(T.Reach)));
	Box.Min.Z = FMath::Min(Box.Min.Z, double(Sim->FloorZ) - 20.0);
	DIAuthoredFx::Cover(C, Box);
	// On while firing and for a while after (the dust cloud hangs ~6 s in the clip).
	DIAuthoredFx::Wake(C, A.bFiring || Trigger > 0.f, NiagaraQuiet, Dt, NiagaraLinger());
	// (Nothing older drawn for these kinds.)
	if (Streaks->IsVisible()) Streaks->SetVisibility(false);
	if (Puffs->IsVisible()) Puffs->SetVisibility(false);
	if (Stream->IsVisible()) Stream->SetVisibility(false);
	return true;
}
