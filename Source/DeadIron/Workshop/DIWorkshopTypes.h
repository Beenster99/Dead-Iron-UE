// What the workshop sends over the wire: a part's paint and rust (Sim/Workshop/Finish's PartFinish), a
// part's bolts out, and the tools in a player's hands. See Docs/Workshop.md.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Workshop/Finish.h"
#include "DIWorkshopTypes.generated.h"

// The workshop's tools on foot. Which is in hand comes from the player's kit (Kit/UDIKitComponent: the hot bar).
UENUM()
enum class EDIWorkTool : uint8
{
	Hands,        // 1: take parts off, carry them, put them on, open panels
	Spanner,      // 2: bolts
	Screwdriver,  // 3: screws
	Jack,         // 4: under a wheel's axle end (hold to pump up, the other button to let down)
	Blaster,      // 5: sandblaster, back to bare metal
	Primer,       // 6: primer gun
	SprayGun,     // 7: colour (comma and full stop the colour, B the finish), or a coat (N: clear, satin, black or silver enamel)
	Filler,       // body filler: hold at a panel rusted through, it fills the holes then sands them smooth
	Impact,       // the air impact wrench (a shed upgrade): bolts out fast and run in, on the compressor's hose
	Other,        // something not the workshop's in hand (a multimeter, a jerry can): the workshop's hands do nothing
	Count UMETA(Hidden)
};

class UDITeardownComponent;

// A bolt (screw, wheel nut) someone is turning, as the others see it (UDIWorkshopHands::Turn): which, and
// which way, so every machine draws it turning out of its hole or into it (the person, 30 Nov 2026: "actually
// animated as real bolts (like Dead Iron original)").
UENUM()
enum class EDIBoltTurnWay : uint8
{
	None,
	Out,      // being undone: turns out, rising from its hole
	In,       // being done up: turns in, sinking home
	PullUp,   // in but slack, pulled up with the torque wrench: turns a little, in place
};

USTRUCT()
struct FDIBoltTurn
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UDITeardownComponent> Truck;
	UPROPERTY() FName Part;
	UPROPERTY() int8 Bolt = -1;
	UPROPERTY() EDIBoltTurnWay Way = EDIBoltTurnWay::None;

	bool IsOn() const { return Way != EDIBoltTurnWay::None && Bolt >= 0 && Truck != nullptr; }
	bool Same(const FDIBoltTurn& O) const { return Truck == O.Truck && Part == O.Part && Bolt == O.Bolt && Way == O.Way; }
};

// A fault a loose part carries off the truck it came from (Sim TruckState::TakePart: a fouled spark plug,
// a seized starter), back into whichever truck it goes on. Docs/SparkPlugs.md.
USTRUCT()
struct FDIPartFault
{
	GENERATED_BODY()
	UPROPERTY()
	FName Name;
	UPROPERTY()
	float Amount = 0.f;
};

// A dent in a part as replicated (Sim/Condition/PartDent.h: its own frame, glTF axes, m).
USTRUCT()
struct FDIPartDent
{
	GENERATED_BODY()

	UPROPERTY() FVector3f At = FVector3f::ZeroVector;
	UPROPERTY() FVector3f Into = FVector3f::ZeroVector;
	UPROPERTY() float R = 0.f;
	UPROPERTY() float Depth = 0.f;
	UPROPERTY() int32 Seed = 0;
	UPROPERTY() float Chip = 0.f;
	UPROPERTY() float Since = 0.f;

	DeadIronCondition::PartDent ToSim() const
	{
		DeadIronCondition::PartDent D;
		D.At = DeadIronSim::V3(At.X, At.Y, At.Z);
		D.Into = DeadIronSim::V3(Into.X, Into.Y, Into.Z);
		D.R = R, D.Depth = Depth, D.Seed = Seed, D.Chip = Chip, D.Since = Since;
		return D;
	}
	static FDIPartDent FromSim(const DeadIronCondition::PartDent& D)
	{
		FDIPartDent O;
		O.At = FVector3f(float(D.At.x), float(D.At.y), float(D.At.z));
		O.Into = FVector3f(float(D.Into.x), float(D.Into.y), float(D.Into.z));
		O.R = float(D.R), O.Depth = float(D.Depth), O.Seed = D.Seed, O.Chip = float(D.Chip), O.Since = float(D.Since);
		return O;
	}
	// The same as drawn: its shape, and its chips' rust to a twentieth.
	bool SameLook(const FDIPartDent& O) const
	{
		const auto Rusty = [](const FDIPartDent& D) { return FMath::RoundToInt(20.0 * DeadIronCondition::ChipRust(D.ToSim())); };
		return At == O.At && Into == O.Into && R == O.R && Depth == O.Depth && Seed == O.Seed && Chip == O.Chip && Rusty(*this) == Rusty(O);
	}
};

// A steel plate welded over a rust hole, as replicated (Sim/Weld/PartPlate.h: its own frame, glTF axes, m).
USTRUCT()
struct FDIPartPlate
{
	GENERATED_BODY()

	UPROPERTY() FVector3f C = FVector3f::ZeroVector;
	UPROPERTY() FVector3f N = FVector3f::ZeroVector;
	UPROPERTY() FVector3f U = FVector3f::ZeroVector;
	UPROPERTY() FVector3f Seed = FVector3f::ZeroVector;
	UPROPERTY() float HalfU = 0.f;
	UPROPERTY() float HalfV = 0.f;
	UPROPERTY() uint32 Welded = 0;
	UPROPERTY() int32 Sig = 0;

	DeadIronWeld::PartPlate ToSim() const
	{
		DeadIronWeld::PartPlate P;
		P.C = DeadIronSim::V3(C.X, C.Y, C.Z);
		P.N = DeadIronSim::V3(N.X, N.Y, N.Z);
		P.U = DeadIronSim::V3(U.X, U.Y, U.Z);
		P.Seed = DeadIronSim::V3(Seed.X, Seed.Y, Seed.Z);
		P.HalfU = HalfU, P.HalfV = HalfV, P.Welded = Welded, P.Sig = Sig;
		return P;
	}
	static FDIPartPlate FromSim(const DeadIronWeld::PartPlate& P)
	{
		FDIPartPlate O;
		O.C = FVector3f(float(P.C.x), float(P.C.y), float(P.C.z));
		O.N = FVector3f(float(P.N.x), float(P.N.y), float(P.N.z));
		O.U = FVector3f(float(P.U.x), float(P.U.y), float(P.U.z));
		O.Seed = FVector3f(float(P.Seed.x), float(P.Seed.y), float(P.Seed.z));
		O.HalfU = float(P.HalfU), O.HalfV = float(P.HalfV), O.Welded = P.Welded, O.Sig = P.Sig;
		return O;
	}
	bool operator==(const FDIPartPlate& O) const
	{
		return C == O.C && N == O.N && U == O.U && Seed == O.Seed && HalfU == O.HalfU && HalfV == O.HalfV && Welded == O.Welded && Sig == O.Sig;
	}
};

// PartFinish as replicated.
USTRUCT()
struct FDIPartFinish
{
	GENERATED_BODY()

	UPROPERTY() FName Part;   // her place's id, "shell", or NAME_None on a loose part (its own)
	UPROPERTY() float Rust = 0.f;
	UPROPERTY() float Grime = 0.f;
	UPROPERTY() bool bBlasted = false;
	UPROPERTY() float BlastQ = 0.f;
	UPROPERTY() float Bare = 0.f;
	UPROPERTY() int8 Colour = -1;
	UPROPERTY() FName Finish;
	UPROPERTY() float PaintQ = -1.f;
	UPROPERTY() float Primer = 0.f;
	UPROPERTY() bool bPrimerTop = false;
	UPROPERTY() FName Coat;
	UPROPERTY() float CoatQ = 0.f;
	// Its condition (Sim/Condition): rusted through (0..1), and its dents.
	UPROPERTY() float Holes = 0.f;
	UPROPERTY() TArray<FDIPartDent> Dents;
	// Its holes filled with body filler and sanded (0..1 each; Sim/Condition/Filler.h).
	UPROPERTY() float Filled = 0.f;
	UPROPERTY() float Sanded = 0.f;
	// How bent it is (0 straight .. 1; Sim/Repair): straightened by the winch, jack, press or ram.
	UPROPERTY() float Bend = 0.f;
	// Steel plates stuck over its holes and welded round (Sim/Weld/Plate.h).
	UPROPERTY() TArray<FDIPartPlate> Plates;

	DeadIronWorkshop::PartFinish ToSim() const
	{
		DeadIronWorkshop::PartFinish F;
		F.Rust = Rust;
		F.Grime = Grime;
		F.bBlasted = bBlasted;
		F.BlastQ = BlastQ;
		F.Bare = Bare;
		F.Colour = Colour;
		F.Finish = Finish.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Finish.ToString()));
		F.PaintQ = PaintQ;
		F.Primer = Primer;
		F.bPrimerTop = bPrimerTop;
		F.Coat = Coat.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Coat.ToString()));
		F.CoatQ = CoatQ;
		F.Holes = Holes;
		for (const FDIPartDent& D : Dents) F.Dents.push_back(D.ToSim());
		F.Filled = Filled;
		F.Sanded = Sanded;
		F.Bend = Bend;
		for (const FDIPartPlate& P : Plates) F.Plates.push_back(P.ToSim());
		return F;
	}
	static FDIPartFinish FromSim(FName InPart, const DeadIronWorkshop::PartFinish& F)
	{
		FDIPartFinish R;
		R.Part = InPart;
		R.Rust = float(F.Rust);
		R.Grime = float(F.Grime);
		R.bBlasted = F.bBlasted;
		R.BlastQ = float(F.BlastQ);
		R.Bare = float(F.Bare);
		R.Colour = int8(F.Colour);
		R.Finish = F.Finish.empty() ? NAME_None : FName(UTF8_TO_TCHAR(F.Finish.c_str()));
		R.PaintQ = float(F.PaintQ);
		R.Primer = float(F.Primer);
		R.bPrimerTop = F.bPrimerTop;
		R.Coat = F.Coat.empty() ? NAME_None : FName(UTF8_TO_TCHAR(F.Coat.c_str()));
		R.CoatQ = float(F.CoatQ);
		R.Holes = float(F.Holes);
		for (const DeadIronCondition::PartDent& D : F.Dents) R.Dents.Add(FDIPartDent::FromSim(D));
		R.Filled = float(F.Filled);
		R.Sanded = float(F.Sanded);
		R.Bend = float(F.Bend);
		for (const DeadIronWeld::PartPlate& P : F.Plates) R.Plates.Add(FDIPartPlate::FromSim(P));
		return R;
	}
	bool SameLook(const FDIPartFinish& O) const
	{
		return Part == O.Part && FMath::IsNearlyEqual(Rust, O.Rust, 0.002f) && Grime == O.Grime && bBlasted == O.bBlasted && BlastQ == O.BlastQ &&
			   Colour == O.Colour && Finish == O.Finish && PaintQ == O.PaintQ && Primer == O.Primer && bPrimerTop == O.bPrimerTop && Coat == O.Coat && Holes == O.Holes && Filled == O.Filled && Sanded == O.Sanded && Bend == O.Bend && SameDents(O) && Plates == O.Plates;
	}
	bool SameDents(const FDIPartFinish& O) const
	{
		if (Dents.Num() != O.Dents.Num()) return false;
		for (int32 I = 0; I < Dents.Num(); ++I)
			if (!Dents[I].SameLook(O.Dents[I])) return false;
		return true;
	}
};

// Which bolts of one of her places are out (bit i: bolt i), and which are in but slack: done up short
// of their torque with the torque wrench (Sim/Workshop/PartsRegister.h SpecTorque).
USTRUCT()
struct FDIBoltsOut
{
	GENERATED_BODY()

	UPROPERTY() FName Part;
	UPROPERTY() int32 Mask = 0;
	UPROPERTY() int32 Slack = 0;
};

// A jack under one of her wheels and how far it's pumped up (m).
USTRUCT()
struct FDIJackAt
{
	GENERATED_BODY()

	UPROPERTY() int8 Wheel = -1;
	UPROPERTY() float Lift = 0.f;
};

// One piece of a part's work map (Sim/Workshop/WorkMap: where it was blasted, primed and painted):
// WorkMap::ChunkPoints points from Chunk * ChunkPoints, three bytes each (bare, primer, paint). Only
// pieces with something done on them are sent.
USTRUCT()
struct FDIWorkChunk
{
	GENERATED_BODY()

	UPROPERTY() FName Part;   // her place's id or "shell" (a loose part: its own id)
	UPROPERTY() int16 Chunk = 0;
	UPROPERTY() TArray<uint8> Bytes;
};

// The colour and finish of the painted areas on a part's work map (the one sprayed last).
USTRUCT()
struct FDIWorkPaint
{
	GENERATED_BODY()

	UPROPERTY() FName Part;
	UPROPERTY() int8 Colour = -1;
	UPROPERTY() FName Finish;
};
